#include "inet.h"
#include <proc.h>
#include <cpu.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>

#define ETH_IP  0x0800
#define ETH_ARP 0x0806
#define ARPN    32
#define LOQ     128

struct eth { uint8_t dst[6], src[6]; uint16_t type; };
struct arp { uint16_t htype, ptype; uint8_t hlen, plen; uint16_t op; uint8_t sha[6]; uint8_t spa[4]; uint8_t tha[6]; uint8_t tpa[4]; };
struct ip4 { uint8_t vihl, tos; uint16_t len, id, frag; uint8_t ttl, proto; uint16_t csum; uint32_t src, dst; };
struct udph { uint16_t sport, dport, len, csum; };
struct icmph { uint8_t type, code; uint16_t csum, id, seq; };

_Static_assert(sizeof(struct eth) == 14, "eth size");
_Static_assert(sizeof(struct arp) == 28, "arp size");
_Static_assert(sizeof(struct ip4) == 20, "ip4 size");
_Static_assert(sizeof(struct udph) == 8, "udph size");
_Static_assert(sizeof(struct icmph) == 8, "icmph size");

static uint32_t ld32(const uint8_t *p)
{
    uint32_t v;

    memcpy(&v, p, 4);
    return v;
}

static void st32(uint8_t *p, uint32_t v)
{
    memcpy(p, &v, 4);
}

struct sock socks[NSOCK];
static uint8_t mymac[6];
static uint32_t my_ip, my_mask, my_gw, my_dns;
static int nic, configured;
static uint16_t ip_id, next_port;
static struct { uint32_t ip; uint8_t mac[6]; int ok; } arpc[ARPN];
static int arp_next;
static struct { uint8_t *p; size_t len; } loq[LOQ];
static int lo_h, lo_n;
static uint64_t renew_at;

static struct { int active; uint32_t xid, ip, server, mask, gw, dns; int got_offer, got_ack; uint32_t lease; } dh;

static inline uint16_t htons(uint16_t x) { return bswap16(x); }
static inline uint32_t htonl(uint32_t x) { return bswap32(x); }

static uint32_t csum_add(uint32_t s, const void *d, size_t n)
{
    const uint8_t *p = d;

    for (; n > 1; n -= 2, p += 2)
        s += (uint32_t)(p[0] << 8 | p[1]);
    if (n)
        s += (uint32_t)(p[0] << 8);
    return s;
}

static uint16_t csum_fin(uint32_t s)
{
    while (s >> 16)
        s = (s & 0xFFFF) + (s >> 16);
    return htons((uint16_t)(~s & 0xFFFF));
}

static uint32_t pseudo(uint32_t src, uint32_t dst, uint8_t proto, uint16_t len)
{
    return (src >> 16) + (src & 0xFFFF) + (dst >> 16) + (dst & 0xFFFF) + proto + len;
}

static void eth_send(const uint8_t *dst, uint16_t type, const void *pl, size_t len)
{
    static uint8_t frame[1600];
    struct eth *e = (struct eth *)frame;

    if (len > sizeof(frame) - sizeof(*e))
        return;
    memcpy(e->dst, dst, 6);
    memcpy(e->src, mymac, 6);
    e->type = htons(type);
    memcpy(frame + sizeof(*e), pl, len);
    if (len + sizeof(*e) < 60) {
        memset(frame + sizeof(*e) + len, 0, 60 - sizeof(*e) - len);
        len = 60 - sizeof(*e);
    }
    if (nic == 2)
        e1000_send(frame, len + sizeof(*e));
    else if (nic == 3)
        pcnet_send(frame, len + sizeof(*e));
    else if (nic == 4)
        tulip_send(frame, len + sizeof(*e));
    else
        vnet_send(frame, len + sizeof(*e));
}

static const uint8_t bcast[6] = { 255, 255, 255, 255, 255, 255 };

static void arp_put(uint32_t ip, const uint8_t *mac)
{
    int i;

    for (i = 0; i < ARPN; i++)
        if (arpc[i].ok && arpc[i].ip == ip) {
            memcpy(arpc[i].mac, mac, 6);
            return;
        }
    i = arp_next++ % ARPN;
    arpc[i].ip = ip;
    arpc[i].ok = 1;
    memcpy(arpc[i].mac, mac, 6);
}

static int arp_get(uint32_t ip, uint8_t *mac)
{
    int i;

    for (i = 0; i < ARPN; i++)
        if (arpc[i].ok && arpc[i].ip == ip) {
            memcpy(mac, arpc[i].mac, 6);
            return 1;
        }
    return 0;
}

static void arp_send(uint16_t op, const uint8_t *tha, uint32_t tpa)
{
    struct arp a;

    a.htype = htons(1);
    a.ptype = htons(ETH_IP);
    a.hlen = 6;
    a.plen = 4;
    a.op = htons(op);
    memcpy(a.sha, mymac, 6);
    st32(a.spa, htonl(my_ip));
    memcpy(a.tha, op == 1 ? (const uint8_t *)"\0\0\0\0\0" : tha, 6);
    st32(a.tpa, htonl(tpa));
    eth_send(op == 1 ? bcast : tha, ETH_ARP, &a, sizeof(a));
}

static int arp_resolve(uint32_t ip, uint8_t *mac)
{
    int t, r;

    for (t = 0; t < 4; t++) {
        if (arp_get(ip, mac))
            return 0;
        arp_send(1, bcast, ip);
        WAIT(arp_get(ip, mac), 30, r);
        if (r == 0)
            return 0;
        if (r == -EINTR)
            return r;
    }
    return -ENETUNREACH;
}

uint32_t net_csum(uint32_t src, uint32_t dst, uint8_t proto, const void *d, size_t n)
{
    return csum_fin(csum_add(pseudo(src, dst, proto, (uint16_t)n), d, n));
}

static int is_local(uint32_t ip)
{
    return (ip >> 24) == 127 || (my_ip && ip == my_ip);
}

uint32_t ip_source(uint32_t dst)
{
    return (dst >> 24) == 127 ? dst : my_ip;
}

static uint32_t next_hop(uint32_t dst)
{
    return (dst & my_mask) == (my_ip & my_mask) ? dst : my_gw;
}

int ip_resolve(uint32_t dst)
{
    uint8_t mac[6];

    if (is_local(dst) || dst == 0xFFFFFFFFu)
        return 0;
    if (!nic || !next_hop(dst))
        return -ENETUNREACH;
    return arp_resolve(next_hop(dst), mac);
}

int ip_output(uint8_t proto, uint32_t src, uint32_t dst, const void *pl, size_t len, int block)
{
    uint8_t pkt[1500];
    struct ip4 *h = (struct ip4 *)pkt;
    uint8_t mac[6];
    uint32_t hop;

    if (len > sizeof(pkt) - sizeof(*h))
        return -EINVAL;
    memset(h, 0, sizeof(*h));
    h->vihl = 0x45;
    h->len = htons((uint16_t)(sizeof(*h) + len));
    h->id = htons(ip_id++);
    h->frag = htons(0x4000);
    h->ttl = 64;
    h->proto = proto;
    h->src = htonl(src);
    h->dst = htonl(dst);
    h->csum = csum_fin(csum_add(0, h, sizeof(*h)));
    memcpy(pkt + sizeof(*h), pl, len);
    if (is_local(dst)) {
        uint8_t *c;

        if (lo_n >= LOQ || !(c = kmalloc(sizeof(*h) + len)))
            return -ENOBUFS;
        memcpy(c, pkt, sizeof(*h) + len);
        loq[(lo_h + lo_n) % LOQ].p = c;
        loq[(lo_h + lo_n++) % LOQ].len = sizeof(*h) + len;
        return 0;
    }
    if (!nic)
        return -ENETUNREACH;
    if (dst == 0xFFFFFFFFu) {
        memcpy(mac, bcast, 6);
    } else {
        hop = next_hop(dst);
        if (!hop)
            return -ENETUNREACH;
        if (!arp_get(hop, mac)) {
            int r;

            if (!block) {
                arp_send(1, bcast, hop);
                return 0;
            }
            r = arp_resolve(hop, mac);
            if (r < 0)
                return r;
        }
    }
    eth_send(mac, ETH_IP, pkt, sizeof(*h) + len);
    return 0;
}

static int udp_out(uint16_t sport, uint16_t dport, uint32_t dst, const void *pl, size_t len, int block)
{
    uint8_t buf[1500];
    struct udph *u = (struct udph *)buf;

    if (len > 1472)
        return -EINVAL;
    u->sport = htons(sport);
    u->dport = htons(dport);
    u->len = htons((uint16_t)(sizeof(*u) + len));
    u->csum = 0;
    memcpy(buf + sizeof(*u), pl, len);
    u->csum = csum_fin(csum_add(pseudo(ip_source(dst), dst, P_UDP, (uint16_t)(sizeof(*u) + len)), buf, sizeof(*u) + len));
    if (!u->csum)
        u->csum = 0xFFFF;
    return ip_output(P_UDP, ip_source(dst), dst, buf, sizeof(*u) + len, block);
}

static void dhcp_send(int type)
{
    uint8_t m[300];
    uint8_t *o;

    memset(m, 0, sizeof(m));
    m[0] = 1;
    m[1] = 1;
    m[2] = 6;
    m[4] = (uint8_t)(dh.xid >> 24);
    m[5] = (uint8_t)(dh.xid >> 16);
    m[6] = (uint8_t)(dh.xid >> 8);
    m[7] = (uint8_t)dh.xid;
    if (type == 3 && renew_at) {
        m[12] = (uint8_t)(my_ip >> 24);
        m[13] = (uint8_t)(my_ip >> 16);
        m[14] = (uint8_t)(my_ip >> 8);
        m[15] = (uint8_t)my_ip;
    }
    m[10] = 0x80;
    memcpy(m + 28, mymac, 6);
    m[236] = 99; m[237] = 130; m[238] = 83; m[239] = 99;
    o = m + 240;
    *o++ = 53; *o++ = 1; *o++ = (uint8_t)type;
    if (type == 3 && !renew_at) {
        *o++ = 50; *o++ = 4;
        *o++ = (uint8_t)(dh.ip >> 24); *o++ = (uint8_t)(dh.ip >> 16); *o++ = (uint8_t)(dh.ip >> 8); *o++ = (uint8_t)dh.ip;
        *o++ = 54; *o++ = 4;
        *o++ = (uint8_t)(dh.server >> 24); *o++ = (uint8_t)(dh.server >> 16); *o++ = (uint8_t)(dh.server >> 8); *o++ = (uint8_t)dh.server;
    }
    *o++ = 55; *o++ = 3; *o++ = 1; *o++ = 3; *o++ = 6;
    *o++ = 255;
    udp_out(68, 67, 0xFFFFFFFFu, m, (size_t)(o - m), 0);
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void dhcp_input(const uint8_t *m, size_t len)
{
    const uint8_t *o, *end = m + len;
    int type = 0;
    uint32_t mask = 0, gw = 0, dns = 0, server = 0, lease = 0;

    if (!dh.active || len < 244 || m[0] != 2 || rd32(m + 4) != dh.xid || memcmp(m + 28, mymac, 6))
        return;
    for (o = m + 240; o + 1 < end && *o != 255;) {
        uint8_t c = *o, l;

        if (c == 0) {
            o++;
            continue;
        }
        l = o[1];
        if (o + 2 + l > end)
            break;
        if (c == 53) type = o[2];
        else if (c == 1 && l >= 4) mask = rd32(o + 2);
        else if (c == 3 && l >= 4) gw = rd32(o + 2);
        else if (c == 6 && l >= 4) dns = rd32(o + 2);
        else if (c == 54 && l >= 4) server = rd32(o + 2);
        else if (c == 51 && l >= 4) lease = rd32(o + 2);
        o += 2 + l;
    }
    if (type == 2 && !dh.got_offer) {
        dh.ip = rd32(m + 16);
        dh.server = server;
        dh.got_offer = 1;
    } else if (type == 5 && dh.got_offer) {
        dh.mask = mask;
        dh.gw = gw;
        dh.dns = dns;
        dh.lease = lease;
        dh.got_ack = 1;
    }
}

static int dhcp_run(void)
{
    int r, t;

    memset(&dh, 0, sizeof(dh));
    dh.active = 1;
    dh.xid = 0x4E495230u ^ (uint32_t)pit_ticks();
    /* Some links, Hyper-V's among them, take seconds to pass traffic. */
    for (t = 0; t < 12; t++) {
        dhcp_send(1);
        WAIT(dh.got_offer, 100, r);
        if (r == 0)
            break;
    }
    if (!dh.got_offer)
        goto out;
    for (t = 0; t < 3; t++) {
        dhcp_send(3);
        WAIT(dh.got_ack, 100, r);
        if (r == 0)
            break;
    }
out:
    dh.active = 0;
    if (!dh.got_ack)
        return -1;
    my_ip = dh.ip;
    my_mask = dh.mask ? dh.mask : 0xFFFFFF00u;
    my_gw = dh.gw;
    my_dns = dh.dns ? dh.dns : dh.gw;
    if (dh.lease && dh.lease != 0xFFFFFFFFu)
        renew_at = pit_ticks() + (uint64_t)dh.lease * pit_hz() / 2;
    return 0;
}

static void dhcp_tick(void)
{
    if (!renew_at)
        return;
    if (dh.active && dh.got_ack) {
        dh.active = 0;
        renew_at = pit_ticks() + (uint64_t)(dh.lease ? dh.lease : 3600) * pit_hz() / 2;
        return;
    }
    if (pit_ticks() < renew_at)
        return;
    dh.active = dh.got_offer = 1;
    dh.got_ack = 0;
    dh.xid++;
    dhcp_send(3);
    renew_at = pit_ticks() + 30 * (uint64_t)pit_hz();
}

void sock_drop(struct sock *s)
{
    int i;

    if (s->rx)
        kfree(s->rx);
    if (s->tx)
        kfree(s->tx);
    for (i = 0; i < s->dq_n; i++)
        kfree(s->dq[(s->dq_h + i) % DQ]);
    memset(s, 0, sizeof(*s));
}

struct sock *sock_alloc(void)
{
    struct sock *tw = NULL;
    int i;

    for (i = 0; i < NSOCK; i++) {
        if (!socks[i].used)
            break;
        if (socks[i].orphan && socks[i].state == T_TIMEWAIT && (!tw || socks[i].t_wait < tw->t_wait))
            tw = &socks[i];
    }
    if (i == NSOCK) {
        if (!tw)
            return NULL;
        sock_drop(tw);
        i = (int)(tw - socks);
    }
    memset(&socks[i], 0, sizeof(socks[i]));
    socks[i].used = 1;
    return &socks[i];
}

uint16_t port_alloc(void)
{
    int tries, i;

    if (!next_port)
        random_fill(&next_port, sizeof(next_port));
    for (tries = 0; tries < 16384; tries++) {
        uint16_t p = (uint16_t)(49152 + next_port++ % 16384);

        for (i = 0; i < NSOCK; i++)
            if (socks[i].used && socks[i].lport == p)
                break;
        if (i == NSOCK)
            return p;
    }
    return 0;
}

static void udp_input(uint32_t src, const uint8_t *d, size_t len)
{
    const struct udph *u = (const struct udph *)d;
    uint16_t dport, ulen;
    int i;

    if (len < sizeof(*u))
        return;
    ulen = htons(u->len);
    if (ulen < sizeof(*u) || ulen > len)
        return;
    dport = htons(u->dport);
    if (dport == 68) {
        dhcp_input(d + sizeof(*u), ulen - sizeof(*u));
        return;
    }
    for (i = 0; i < NSOCK; i++) {
        struct sock *s = &socks[i];

        if (s->used && s->type == S_DGRAM && s->lport == dport &&
            (!s->connected || (s->raddr == src && s->rport == htons(u->sport)))) {
            struct dgram *g;

            if (s->dq_n >= DQ)
                return;
            g = kmalloc(sizeof(*g) + ulen - sizeof(*u));
            if (!g)
                return;
            g->addr = src;
            g->port = htons(u->sport);
            g->len = (uint16_t)(ulen - sizeof(*u));
            memcpy(g->data, d + sizeof(*u), g->len);
            s->dq[(s->dq_h + s->dq_n++) % DQ] = g;
            return;
        }
    }
}

static void icmp_input(uint32_t src, uint32_t dst, const uint8_t *d, size_t len)
{
    uint8_t buf[1500];
    struct icmph *c = (struct icmph *)buf;

    int i;

    if (len < sizeof(*c) || len > sizeof(buf))
        return;
    if (d[0] == 0) {
        for (i = 0; i < NSOCK; i++) {
            struct sock *s = &socks[i];
            struct dgram *g;

            if (!s->used || s->type != S_ICMP || s->dq_n >= DQ)
                continue;
            g = kmalloc(sizeof(*g) + len);
            if (!g)
                return;
            g->addr = src;
            g->port = 0;
            g->len = (uint16_t)len;
            memcpy(g->data, d, len);
            s->dq[(s->dq_h + s->dq_n++) % DQ] = g;
        }
        return;
    }
    if (d[0] == 3 && d[1] == 4 && len >= 36 && (d[8] >> 4) == 4 && d[17] == P_TCP) {
        tcp_pmtu(rd32(d + 24), (uint32_t)(d[6] << 8 | d[7]));
        return;
    }
    if (d[0] != 8)
        return;
    memcpy(buf, d, len);
    c->type = 0;
    c->csum = 0;
    c->csum = csum_fin(csum_add(0, buf, len));
    ip_output(P_ICMP, dst, src, buf, len, 0);
}

static void ip_input(const uint8_t *p, size_t len)
{
    const struct ip4 *h = (const struct ip4 *)p;
    size_t hl, tl;
    uint32_t dst, src;

    if (len < sizeof(*h) || (h->vihl >> 4) != 4)
        return;
    hl = (size_t)(h->vihl & 15) * 4;
    tl = htons(h->len);
    if (hl < 20 || tl < hl || tl > len || (htons(h->frag) & 0x3FFF))
        return;
    if (csum_fin(csum_add(0, p, hl)))
        return;
    dst = htonl(h->dst);
    src = htonl(h->src);
    if (my_ip && dst != my_ip && (dst >> 24) != 127 && dst != 0xFFFFFFFFu && dst != (my_ip | ~my_mask))
        return;
    if (h->proto == P_UDP)
        udp_input(src, p + hl, tl - hl);
    else if (h->proto == P_TCP && is_local(dst))
        tcp_input(src, dst, p + hl, tl - hl);
    else if (h->proto == P_ICMP && is_local(dst))
        icmp_input(src, dst, p + hl, tl - hl);
}

static void arp_input(const uint8_t *p, size_t len)
{
    const struct arp *a = (const struct arp *)p;

    if (len < sizeof(*a) || htons(a->ptype) != ETH_IP || a->plen != 4)
        return;
    if (my_ip && htonl(ld32(a->spa)) != 0)
        arp_put(htonl(ld32(a->spa)), a->sha);
    if (htons(a->op) == 1 && my_ip && htonl(ld32(a->tpa)) == my_ip)
        arp_send(2, a->sha, htonl(ld32(a->spa)));
}

static unsigned rx_count;

static void rx_frame(const uint8_t *f, size_t len)
{
    rx_count++;
    const struct eth *e = (const struct eth *)f;

    if (len < sizeof(*e))
        return;
    if (htons(e->type) == ETH_ARP)
        arp_input(f + sizeof(*e), len - sizeof(*e));
    else if (htons(e->type) == ETH_IP) {
        const struct ip4 *h = (const struct ip4 *)(f + sizeof(*e));

        if (my_ip && len >= sizeof(*e) + sizeof(*h) && htonl(h->dst) == my_ip && h->src) {
            uint32_t src = htonl(h->src);

            arp_put((src & my_mask) == (my_ip & my_mask) ? src : my_gw, e->src);
        }
        if (len >= sizeof(*e) + sizeof(*h) && ((htonl(h->src) >> 24) == 127 || (htonl(h->dst) >> 24) == 127))
            return;
        ip_input(f + sizeof(*e), len - sizeof(*e));
    }
}

void net_poll(void)
{
    static int busy;
    int budget = 256;

    if (busy)
        return;
    busy = 1;
    if (nic == 1)
        vnet_poll(rx_frame);
    else if (nic == 2)
        e1000_poll(rx_frame);
    else if (nic == 3)
        pcnet_poll(rx_frame);
    else if (nic == 4)
        tulip_poll(rx_frame);
    while (lo_n && budget--) {
        uint8_t *p = loq[lo_h].p;
        size_t len = loq[lo_h].len;

        lo_h = (lo_h + 1) % LOQ;
        lo_n--;
        ip_input(p, len);
        kfree(p);
    }
    busy = 0;
}

void net_tick(void)
{
    net_poll();
    tcp_timers();
    dhcp_tick();
}

void net_init(void)
{
    if (vnet_probe(mymac)) {
        nic = 1;
        kprintf("[ok] net: virtio-net %x:%x:%x:%x:%x:%x\n", mymac[0], mymac[1], mymac[2], mymac[3], mymac[4], mymac[5]);
    } else if (e1000_probe(mymac)) {
        nic = 2;
        kprintf("[ok] net: e1000 %x:%x:%x:%x:%x:%x\n", mymac[0], mymac[1], mymac[2], mymac[3], mymac[4], mymac[5]);
    } else if (pcnet_probe(mymac)) {
        nic = 3;
        kprintf("[ok] net: pcnet %x:%x:%x:%x:%x:%x\n", mymac[0], mymac[1], mymac[2], mymac[3], mymac[4], mymac[5]);
    } else if (tulip_probe(mymac)) {
        nic = 4;
        kprintf("[ok] net: tulip %x:%x:%x:%x:%x:%x\n", mymac[0], mymac[1], mymac[2], mymac[3], mymac[4], mymac[5]);
    }
}

int net_up(void)
{
    if (!nic)
        return -ENODEV;
    if (configured)
        return 0;
    if (dhcp_run() < 0) {
        kprintf("[!!] net: no DHCP lease (%u frames received), using 10.0.2.15\n", rx_count);
        my_ip = 0x0A00020Fu;
        my_mask = 0xFFFFFF00u;
        my_gw = 0x0A000202u;
        my_dns = 0x0A000203u;
    } else {
        kprintf("[ok] net: dhcp %u.%u.%u.%u gw %u.%u.%u.%u dns %u.%u.%u.%u\n",
                my_ip >> 24, (my_ip >> 16) & 255, (my_ip >> 8) & 255, my_ip & 255,
                my_gw >> 24, (my_gw >> 16) & 255, (my_gw >> 8) & 255, my_gw & 255,
                my_dns >> 24, (my_dns >> 16) & 255, (my_dns >> 8) & 255, my_dns & 255);
    }
    configured = 1;
    return 0;
}

int net_set_static(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns)
{
    if (!nic)
        return -ENODEV;
    if (!ip || !mask)
        return -EINVAL;
    my_ip = ip;
    my_mask = mask;
    my_gw = gw;
    my_dns = dns;
    configured = 1;
    return 0;
}

void net_info(struct netinfo *o)
{
    o->ip = my_ip;
    o->mask = my_mask;
    o->gw = my_gw;
    o->dns = my_dns;
    memcpy(o->mac, mymac, 6);
    o->up = (uint16_t)configured;
}

struct sock *sock_new(int type)
{
    struct sock *s;

    if (type != S_STREAM && type != S_DGRAM && type != S_ICMP)
        return NULL;
    s = sock_alloc();
    if (!s)
        return NULL;
    s->type = type;
    return s;
}

int sock_listen(struct sock *s, int backlog)
{
    return s->type == S_STREAM ? tcp_listen(s, backlog) : -EOPNOTSUPP;
}

int sock_accept(struct sock *l, struct sock **out)
{
    return l->type == S_STREAM ? tcp_accept(l, out) : -EOPNOTSUPP;
}

void sock_set_nonblock(struct sock *s, int on)
{
    s->nonblock = on;
}

int sock_type(struct sock *s)
{
    return s->type;
}

int sock_avail(struct sock *s)
{
    if (s->type == S_STREAM)
        return (int)s->rx_n;
    return s->dq_n > 0 ? s->dq[s->dq_h]->len : 0;
}

int sock_poll(struct sock *s, int events)
{
    int r = 0;

    if (s->type == S_STREAM)
        return tcp_poll(s, events);
    if ((events & POLLIN) && s->dq_n > 0)
        r |= POLLIN;
    if (events & POLLOUT)
        r |= POLLOUT;
    return r;
}

int sock_name(struct sock *s, int peer, uint32_t *addr, uint16_t *port)
{
    if (peer) {
        if (s->type == S_STREAM ? s->state < T_EST || s->state == T_DEAD : !s->connected)
            return -ENOTCONN;
        *addr = s->raddr;
        *port = s->rport;
        return 0;
    }
    *addr = s->state == T_LISTEN || s->laddr || !s->lport ? s->laddr : my_ip;
    *port = s->lport;
    return 0;
}

int sock_setopt(struct sock *s, int level, int opt, int val)
{
    if (level == 1) {
        switch (opt) {
        case 2:
        case 15: s->so_reuse = val != 0; return 0;
        case 6:  s->so_broadcast = val != 0; return 0;
        case 9:  s->so_keepalive = val != 0; return 0;
        case 7:
        case 8:
        case 13: return 0;
        case 20: s->rcvtmo = (uint32_t)val; return 0;
        case 21: s->sndtmo = (uint32_t)val; return 0;
        default: return -ENOPROTOOPT;
        }
    }
    if (level == 6 && s->type == S_STREAM) {
        switch (opt) {
        case 1:  s->nodelay = val != 0; return 0;
        case 4:
        case 5:
        case 6:  return 0;
        default: return -ENOPROTOOPT;
        }
    }
    return -ENOPROTOOPT;
}

int sock_getopt(struct sock *s, int level, int opt, int *val)
{
    if (level == 1) {
        switch (opt) {
        case 2:  *val = s->so_reuse; return 0;
        case 3:  *val = s->type; return 0;
        case 4:  *val = s->err; s->err = 0; return 0;
        case 6:  *val = s->so_broadcast; return 0;
        case 7:  *val = TXSZ; return 0;
        case 8:  *val = RXSZ; return 0;
        case 9:  *val = s->so_keepalive; return 0;
        case 13: *val = 0; return 0;
        case 20: *val = (int)s->rcvtmo; return 0;
        case 30: *val = s->state == T_LISTEN; return 0;
        case 21: *val = (int)s->sndtmo; return 0;
        default: return -ENOPROTOOPT;
        }
    }
    if (level == 6 && s->type == S_STREAM) {
        switch (opt) {
        case 1:  *val = s->nodelay; return 0;
        case 4:  *val = 7200; return 0;
        case 5:  *val = 75; return 0;
        case 6:  *val = 9; return 0;
        default: return -ENOPROTOOPT;
        }
    }
    return -ENOPROTOOPT;
}

int sock_shutdown(struct sock *s, int how)
{
    if (how < 0 || how > 2)
        return -EINVAL;
    if (s->type != S_STREAM)
        return s->connected ? 0 : -ENOTCONN;
    return tcp_shutdown(s, how);
}

void sock_free(struct sock *s)
{
    if (s->type == S_STREAM)
        tcp_close(s);
    else
        sock_drop(s);
}

int sock_bind(struct sock *s, uint32_t addr, uint16_t port)
{
    int i;

    if (s->state != T_CLOSED)
        return -EINVAL;
    if (addr && addr != my_ip && (addr >> 24) != 127)
        return -EADDRNOTAVAIL;

    for (i = 0; i < NSOCK; i++)
        if (socks[i].used && &socks[i] != s && socks[i].type == s->type && socks[i].lport == port && port &&
            !(s->so_reuse && (socks[i].incoming || socks[i].orphan || socks[i].state >= T_DEAD)))
            return -EADDRINUSE;
    s->laddr = addr;
    s->lport = port ? port : port_alloc();
    return 0;
}

int sock_connect(struct sock *s, uint32_t addr, uint16_t port)
{
    if (s->type == S_DGRAM) {
        s->raddr = addr;
        s->rport = port;
        s->connected = 1;
        return 0;
    }
    return s->type == S_STREAM ? tcp_connect(s, addr, port) : -EOPNOTSUPP;
}

long sock_send(struct sock *s, const void *buf, size_t n, uint32_t addr, uint16_t port, int hasdst)
{
    if (s->type == S_ICMP) {
        uint8_t m[1500];
        int r;

        if (!hasdst || n < 8 || n > sizeof(m))
            return -EINVAL;
        memcpy(m, buf, n);
        m[2] = m[3] = 0;
        *(uint16_t *)(m + 2) = csum_fin(csum_add(0, m, n));
        r = ip_output(P_ICMP, ip_source(addr), addr, m, n, 1);
        return r < 0 ? r : (long)n;
    }
    if (s->type == S_DGRAM) {
        int r;

        if (!hasdst) {
            if (!s->connected)
                return -EDESTADDRREQ;
            addr = s->raddr;
            port = s->rport;
        }
        if (!s->lport)
            s->lport = port_alloc();
        r = udp_out(s->lport, port, addr, buf, n, 1);
        return r < 0 ? r : (long)n;
    }
    return tcp_send(s, buf, n);
}

long sock_recv(struct sock *s, void *buf, size_t n, uint32_t *addr, uint16_t *port, int flags)
{
    int r, nb = s->nonblock || (flags & SKM_DONTWAIT);

    if (s->type == S_STREAM)
        return tcp_recv(s, buf, n, flags);
    if (s->type == S_DGRAM || s->type == S_ICMP) {
        struct dgram *g;
        size_t c;

        if (nb) {
            net_poll();
            if (s->dq_n == 0)
                return -EAGAIN;
        } else {
            WAIT(s->dq_n > 0, s->rcvtmo ? ms_ticks(s->rcvtmo) : 300, r);
            if (r < 0)
                return r == -ETIMEDOUT ? -EAGAIN : r;
        }
        g = s->dq[s->dq_h];
        c = g->len < n ? g->len : n;
        memcpy(buf, g->data, c);
        if (addr)
            *addr = g->addr;
        if (port)
            *port = g->port;
        if (!(flags & SKM_PEEK)) {
            s->dq_h = (s->dq_h + 1) % DQ;
            s->dq_n--;
            kfree(g);
        }
        return (long)c;
    }
    return -EOPNOTSUPP;
}
