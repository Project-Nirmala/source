#include "inet.h"
#include <proc.h>
#include <cpu.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>

#define TF_FIN 1
#define TF_SYN 2
#define TF_RST 4
#define TF_PSH 8
#define TF_ACK 16

#define RTO_MIN   200
#define RTO_INIT  1000
#define RTO_MAX   60000
#define RTX_LIMIT 12
#define MSL2      30000
#define FIN2_TMO  60000
#define KEEP_IDLE 7200000u
#define KEEP_INTV 75000
#define KEEP_CNT  9

struct tcph { uint16_t sport, dport; uint32_t seq, ack; uint8_t off, flags; uint16_t win, csum, urg; };

_Static_assert(sizeof(struct tcph) == 20, "tcph size");

static uint32_t accept_seq;

static inline int sgt(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }
static inline int sge(uint32_t a, uint32_t b) { return (int32_t)(a - b) >= 0; }
static inline uint32_t umin(uint32_t a, uint32_t b) { return a < b ? a : b; }
static inline uint32_t umax(uint32_t a, uint32_t b) { return a > b ? a : b; }
static uint64_t after(uint32_t ms) { return pit_ticks() + ms_ticks(ms); }
static uint32_t now_ms(void) { return (uint32_t)(pit_ticks() * 1000 / pit_hz()); }

static void ring_put(uint8_t *ring, uint32_t size, uint32_t pos, const uint8_t *src, uint32_t n)
{
    uint32_t a = umin(n, size - (pos % size));

    memcpy(ring + pos % size, src, a);
    memcpy(ring, src + a, n - a);
}

static void ring_get(const uint8_t *ring, uint32_t size, uint32_t pos, uint8_t *dst, uint32_t n)
{
    uint32_t a = umin(n, size - (pos % size));

    memcpy(dst, ring + pos % size, a);
    memcpy(dst + a, ring, n - a);
}

static int alive(int st) { return st >= T_EST && st <= T_LASTACK; }

static int bufs(struct sock *s)
{
    if (!s->rx)
        s->rx = kmalloc(RXSZ);
    if (!s->tx)
        s->tx = kmalloc(TXSZ);
    return s->rx && s->tx ? 0 : -ENOMEM;
}

static void buf_release(struct sock *s)
{
    if (s->rx)
        kfree(s->rx);
    if (s->tx)
        kfree(s->tx);
    s->rx = s->tx = NULL;
    s->rx_n = s->tx_n = 0;
}

static void die(struct sock *s, int err)
{
    if (s->orphan || s->parent) {
        sock_drop(s);
        return;
    }
    s->err = err;
    s->state = T_DEAD;
    s->t_rtx = s->t_persist = s->t_wait = s->t_keep = 0;
}

static uint32_t window(const struct sock *s)
{
    return s->rx ? umin(RXSZ - s->rx_n, 65535) : 65535;
}

static void emit(struct sock *s, uint32_t seq, uint8_t flags, uint32_t off, uint32_t len)
{
    static uint8_t seg[24 + MSS];
    struct tcph *t = (struct tcph *)seg;
    size_t hl = flags & TF_SYN ? 24 : 20;

    memset(t, 0, hl);
    t->sport = bswap16(s->lport);
    t->dport = bswap16(s->rport);
    t->seq = bswap32(seq);
    t->ack = flags & TF_ACK ? bswap32(s->rcv_nxt) : 0;
    t->off = (uint8_t)(hl / 4 << 4);
    t->flags = flags;
    s->adv_wnd = window(s);
    t->win = bswap16((uint16_t)s->adv_wnd);
    if (flags & TF_SYN) {
        seg[20] = 2;
        seg[21] = 4;
        seg[22] = MSS >> 8;
        seg[23] = MSS & 0xFF;
    }
    if (len)
        ring_get(s->tx, TXSZ, s->tx_h + off, seg + hl, len);
    t->csum = (uint16_t)net_csum(s->laddr, s->raddr, P_TCP, seg, hl + len);
    ip_output(P_TCP, s->laddr, s->raddr, seg, hl + len, 0);
}

static void send_ack(struct sock *s) { emit(s, s->snd_nxt, TF_ACK, 0, 0); }

static void send_rst(uint32_t src, uint32_t dst, const struct tcph *in, size_t plen)
{
    uint8_t seg[20];
    struct tcph *t = (struct tcph *)seg;

    memset(t, 0, sizeof(*t));
    t->sport = in->dport;
    t->dport = in->sport;
    t->off = 5 << 4;
    if (in->flags & TF_ACK) {
        t->seq = in->ack;
        t->flags = TF_RST;
    } else {
        t->ack = bswap32(bswap32(in->seq) + (uint32_t)plen + ((in->flags & (TF_SYN | TF_FIN)) ? 1 : 0));
        t->flags = TF_RST | TF_ACK;
    }
    t->csum = (uint16_t)net_csum(dst, src, P_TCP, seg, 20);
    ip_output(P_TCP, dst, src, seg, 20, 0);
}

static void output(struct sock *s)
{
    if (!alive(s->state) || s->state == T_FIN2 || s->fin_acked)
        return;
    for (;;) {
        uint32_t off = s->snd_nxt - s->snd_una, wnd = umin(s->snd_wnd, s->cwnd), len = 0;
        int fin;

        if (off > s->tx_n)
            break;
        if (wnd > off)
            len = umin(umin(s->tx_n - off, wnd - off), s->mss);
        fin = s->fin_q && off + len == s->tx_n;
        if (!len && !fin)
            break;
        if (len < s->mss && off && !s->nodelay && !s->fin_q)
            break;
        emit(s, s->snd_nxt, (uint8_t)(TF_ACK | (len ? TF_PSH : 0) | (fin ? TF_FIN : 0)), off, len);
        if (!s->rtt_at && sge(s->snd_nxt, s->snd_max)) {
            s->rtt_at = now_ms() + 1;
            s->rtt_seq = s->snd_nxt + len + (uint32_t)fin;
        }
        s->snd_nxt += len + (uint32_t)fin;
        if (sgt(s->snd_nxt, s->snd_max))
            s->snd_max = s->snd_nxt;
        if (!s->t_rtx)
            s->t_rtx = after(s->rto);
        if (fin)
            break;
    }
    if (!s->snd_wnd && s->tx_n && s->snd_nxt == s->snd_una && !s->t_persist) {
        s->persist_shift = 0;
        s->t_persist = after(s->rto);
    }
}

static void rto_update(struct sock *s)
{
    s->rto = s->srtt ? umin(umax(s->srtt + umax(4 * s->rttvar, 10), RTO_MIN), RTO_MAX) : RTO_INIT;
}

static void rtt_sample(struct sock *s, uint32_t m)
{
    if (!s->srtt) {
        s->srtt = m ? m : 1;
        s->rttvar = m / 2;
    } else {
        uint32_t d = s->srtt > m ? s->srtt - m : m - s->srtt;

        s->rttvar = (3 * s->rttvar + d) / 4;
        s->srtt = (7 * s->srtt + m) / 8;
    }
    rto_update(s);
}

static void retransmit_head(struct sock *s)
{
    uint32_t len = umin(s->tx_n, s->mss);
    int fin = s->fin_q && len == s->tx_n;

    if (len || fin)
        emit(s, s->snd_una, (uint8_t)(TF_ACK | (fin ? TF_FIN : 0)), 0, len);
    s->rtt_at = 0;
}

static void init_cc(struct sock *s)
{
    s->cwnd = 10 * s->mss;
    s->ssthresh = 0x7FFFFFFF;
    s->rto = RTO_INIT;
    s->srtt = s->rttvar = 0;
    s->dupacks = s->in_rec = s->retries = 0;
    s->t_rtx = s->t_persist = s->rtt_at = 0;
}

static void established(struct sock *s)
{
    s->state = T_EST;
    s->snd_una = s->snd_nxt = s->snd_max = s->iss + 1;
    if (s->rtt_at && !s->retries)
        rtt_sample(s, now_ms() + 1 - (uint32_t)s->rtt_at);
    s->rtt_at = s->t_rtx = 0;
    s->retries = 0;
    s->t_keep = after(KEEP_IDLE);
}

static void time_wait(struct sock *s)
{
    s->state = T_TIMEWAIT;
    s->t_rtx = s->t_persist = s->t_keep = 0;
    s->t_wait = after(MSL2);
    if (s->orphan)
        buf_release(s);
}

static uint32_t parse_mss(const uint8_t *d, size_t hl)
{
    size_t i = 20;

    while (i < hl && d[i]) {
        if (d[i] == 1) {
            i++;
            continue;
        }
        if (i + 1 >= hl || d[i + 1] < 2 || i + d[i + 1] > hl)
            break;
        if (d[i] == 2 && d[i + 1] == 4) {
            uint32_t v = (uint32_t)(d[i + 2] << 8 | d[i + 3]);

            return umin(umax(v, 216), MSS);
        }
        i += d[i + 1];
    }
    return 536;
}

static void new_iss(struct sock *s)
{
    random_fill(&s->iss, sizeof(s->iss));
    s->snd_una = s->iss;
    s->snd_nxt = s->snd_max = s->iss + 1;
}

static void syn_input(struct sock *l, uint32_t src, uint32_t dst, const struct tcph *t, size_t hl)
{
    struct sock *s;
    int i, queued = 0;

    for (i = 0; i < NSOCK; i++)
        if (socks[i].used && socks[i].parent == l)
            queued++;
    if (queued >= l->backlog || !(s = sock_alloc()))
        return;
    s->type = S_STREAM;
    s->state = T_SYNRCVD;
    s->parent = l;
    s->incoming = 1;
    s->laddr = dst;
    s->lport = l->lport;
    s->raddr = src;
    s->rport = bswap16(t->sport);
    s->rcv_nxt = bswap32(t->seq) + 1;
    s->so_reuse = l->so_reuse;
    s->so_keepalive = l->so_keepalive;
    s->nodelay = l->nodelay;
    s->rcvtmo = l->rcvtmo;
    s->sndtmo = l->sndtmo;
    s->mss = parse_mss((const uint8_t *)t, hl);
    s->snd_wnd = bswap16(t->win);
    s->wl1 = bswap32(t->seq);
    init_cc(s);
    new_iss(s);
    s->wl2 = s->iss;
    s->rtt_at = now_ms() + 1;
    emit(s, s->iss, TF_SYN | TF_ACK, 0, 0);
    s->t_rtx = after(s->rto);
}

static void ooo_add(struct sock *s, uint32_t lo, uint32_t hi)
{
    int i = 0;

    while (i < s->nooo)
        if (sge(hi, s->ooo[i].lo) && sge(s->ooo[i].hi, lo)) {
            if (sgt(lo, s->ooo[i].lo))
                lo = s->ooo[i].lo;
            if (sgt(s->ooo[i].hi, hi))
                hi = s->ooo[i].hi;
            s->ooo[i] = s->ooo[--s->nooo];
            i = 0;
        } else {
            i++;
        }
    if (s->nooo < OOO) {
        s->ooo[s->nooo].lo = lo;
        s->ooo[s->nooo++].hi = hi;
    }
}

static void ooo_drain(struct sock *s)
{
    int i = 0;

    while (i < s->nooo)
        if (sge(s->rcv_nxt, s->ooo[i].lo)) {
            if (sgt(s->ooo[i].hi, s->rcv_nxt)) {
                s->rx_n += s->ooo[i].hi - s->rcv_nxt;
                s->rcv_nxt = s->ooo[i].hi;
            }
            s->ooo[i] = s->ooo[--s->nooo];
            i = 0;
        } else {
            i++;
        }
}

static int ack_input(struct sock *s, uint32_t seq, uint32_t ack, uint32_t win, size_t plen)
{
    if (sgt(ack, s->snd_max)) {
        send_ack(s);
        return -1;
    }
    if (sgt(ack, s->snd_una)) {
        uint32_t acked = ack - s->snd_una, data = umin(acked, s->tx_n);

        if (acked > s->tx_n && s->fin_q)
            s->fin_acked = 1;
        s->tx_h = (s->tx_h + data) % TXSZ;
        s->tx_n -= data;
        s->snd_una = ack;
        if (sgt(ack, s->snd_nxt))
            s->snd_nxt = ack;
        if (s->rtt_at && sge(ack, s->rtt_seq)) {
            rtt_sample(s, now_ms() + 1 - (uint32_t)s->rtt_at);
            s->rtt_at = 0;
        }
        s->retries = 0;
        s->dupacks = 0;
        rto_update(s);
        if (s->in_rec && sge(ack, s->recover)) {
            s->in_rec = 0;
            s->cwnd = s->ssthresh;
        } else if (s->in_rec) {
            retransmit_head(s);
        } else if (s->cwnd < s->ssthresh) {
            s->cwnd += umin(acked, s->mss);
        } else {
            s->cwnd += umax(s->mss * s->mss / s->cwnd, 1);
        }
        s->cwnd = umin(s->cwnd, TXSZ);
        s->t_rtx = s->snd_una == s->snd_max ? 0 : after(s->rto);
    } else if (ack == s->snd_una && !plen && s->snd_max != s->snd_una && win == s->snd_wnd && win) {
        if (++s->dupacks == 3 && !s->in_rec) {
            s->ssthresh = umax((s->snd_max - s->snd_una) / 2, 2 * s->mss);
            s->recover = s->snd_max;
            s->in_rec = 1;
            retransmit_head(s);
            s->cwnd = s->ssthresh + 3 * s->mss;
        } else if (s->in_rec) {
            s->cwnd = umin(s->cwnd + s->mss, TXSZ);
        }
    }
    if (sgt(seq, s->wl1) || (seq == s->wl1 && sge(ack, s->wl2))) {
        s->snd_wnd = win;
        s->wl1 = seq;
        s->wl2 = ack;
        if (win && s->t_persist) {
            s->t_persist = 0;
            s->snd_nxt = s->snd_una;
        }
    }
    return 0;
}

static struct sock *lookup(uint32_t src, uint32_t dst, uint16_t sport, uint16_t dport)
{
    int i;

    for (i = 0; i < NSOCK; i++) {
        struct sock *s = &socks[i];

        if (s->used && s->type == S_STREAM && s->state >= T_SYN && s->state < T_DEAD &&
            s->lport == dport && s->rport == sport && s->raddr == src && s->laddr == dst)
            return s;
    }
    return NULL;
}

static struct sock *listener(uint32_t dst, uint16_t port)
{
    int i;

    for (i = 0; i < NSOCK; i++)
        if (socks[i].used && socks[i].state == T_LISTEN && socks[i].lport == port &&
            (!socks[i].laddr || socks[i].laddr == dst))
            return &socks[i];
    return NULL;
}

void tcp_input(uint32_t src, uint32_t dst, const uint8_t *d, size_t len)
{
    const struct tcph *t = (const struct tcph *)d;
    struct sock *s;
    size_t hl, plen;
    uint32_t seq, ack, win;
    const uint8_t *pl;
    int fin, need_ack = 0;

    if (len < 20)
        return;
    hl = (size_t)(t->off >> 4) * 4;
    if (hl < 20 || hl > len || net_csum(src, dst, P_TCP, d, len))
        return;
    plen = len - hl;
    pl = d + hl;
    seq = bswap32(t->seq);
    ack = bswap32(t->ack);
    win = bswap16(t->win);
    fin = (t->flags & TF_FIN) != 0;
    s = lookup(src, dst, bswap16(t->sport), bswap16(t->dport));
    if (s && s->state == T_TIMEWAIT && (t->flags & (TF_SYN | TF_ACK)) == TF_SYN && sgt(seq, s->rcv_nxt)) {
        if (s->orphan)
            sock_drop(s);
        else
            s->state = T_DEAD;
        s = NULL;
    }
    if (!s) {
        struct sock *l = listener(dst, bswap16(t->dport));

        if (l && (t->flags & (TF_SYN | TF_ACK | TF_RST)) == TF_SYN)
            syn_input(l, src, dst, t, hl);
        else if (!(t->flags & TF_RST))
            send_rst(src, dst, t, plen);
        return;
    }
    if (s->state == T_SYN) {
        int acks = (t->flags & TF_ACK) && ack == s->snd_nxt;

        if (t->flags & TF_RST) {
            if (acks)
                die(s, ECONNREFUSED);
        } else if (acks && (t->flags & TF_SYN)) {
            s->rcv_nxt = seq + 1;
            s->mss = parse_mss(d, hl);
            s->cwnd = 10 * s->mss;
            s->snd_wnd = win;
            s->wl1 = seq;
            s->wl2 = ack;
            established(s);
            send_ack(s);
        } else if ((t->flags & TF_ACK) && !acks) {
            send_rst(src, dst, t, plen);
        }
        return;
    }
    if (t->flags & TF_RST) {
        if (seq == s->rcv_nxt || (sge(seq, s->rcv_nxt) && sgt(s->rcv_nxt + umax(window(s), 1), seq))) {
            if (s->state == T_TIMEWAIT && !s->orphan)
                s->state = T_DEAD;
            else
                die(s, ECONNRESET);
        }
        return;
    }
    if (t->flags & TF_SYN) {
        if (s->state == T_SYNRCVD && seq + 1 == s->rcv_nxt)
            emit(s, s->iss, TF_SYN | TF_ACK, 0, 0);
        else
            send_ack(s);
        return;
    }
    if (s->state == T_TIMEWAIT) {
        if (plen || fin) {
            send_ack(s);
            s->t_wait = after(MSL2);
        }
        return;
    }
    if (sgt(s->rcv_nxt, seq)) {
        uint32_t skip = s->rcv_nxt - seq;

        need_ack = 1;
        if (skip > plen) {
            fin = 0;
            skip = (uint32_t)plen;
        }
        pl += skip;
        plen -= skip;
        seq = s->rcv_nxt;
    }
    if (!(t->flags & TF_ACK))
        return;
    s->probes = 0;
    if (s->state != T_SYNRCVD)
        s->t_keep = after(KEEP_IDLE);
    if (s->state == T_SYNRCVD) {
        if (ack != s->iss + 1) {
            send_rst(src, dst, t, plen);
            return;
        }
        if (bufs(s) < 0) {
            send_rst(src, dst, t, plen);
            sock_drop(s);
            return;
        }
        established(s);
        s->order = ++accept_seq;
    }
    if (ack_input(s, seq, ack, win, plen + (size_t)fin) < 0)
        return;
    if (s->fin_acked) {
        if (s->state == T_FIN1) {
            s->state = T_FIN2;
            s->t_wait = s->orphan ? after(FIN2_TMO) : 0;
        } else if (s->state == T_CLOSING) {
            time_wait(s);
        } else if (s->state == T_LASTACK) {
            if (s->orphan)
                sock_drop(s);
            else
                s->state = T_DEAD;
            return;
        }
    }
    if (plen && s->orphan) {
        send_rst(src, dst, t, plen);
        sock_drop(s);
        return;
    }
    if (s->state == T_EST || s->state == T_FIN1 || s->state == T_FIN2) {
        uint32_t off = seq - s->rcv_nxt, room = RXSZ - s->rx_n;

        if (plen) {
            need_ack = 1;
            if (s->rx && off < room) {
                uint32_t n = umin((uint32_t)plen, room - off);

                ring_put(s->rx, RXSZ, s->rx_h + s->rx_n + off, pl, n);
                ooo_add(s, seq, seq + n);
                ooo_drain(s);
            }
        }
        if (fin) {
            need_ack = 1;
            s->fin_seen = 1;
            s->fin_seq = seq + (uint32_t)plen;
        }
        if (s->fin_seen && s->rcv_nxt == s->fin_seq) {
            s->rcv_nxt++;
            s->fin_seen = 0;
            s->eof = 1;
            need_ack = 1;
            if (s->state == T_EST) {
                s->state = T_CLOSEWAIT;
            } else if (s->state == T_FIN1) {
                s->state = T_CLOSING;
            } else {
                send_ack(s);
                time_wait(s);
                return;
            }
        }
    } else if (fin || plen) {
        need_ack = 1;
    }
    if (need_ack)
        send_ack(s);
    output(s);
}

static void tick_one(struct sock *s, uint64_t now)
{
    if (s->t_wait && now >= s->t_wait) {
        if (s->orphan)
            sock_drop(s);
        else
            die(s, 0);
        return;
    }
    if (s->t_rtx && now >= s->t_rtx) {
        int syn = s->state == T_SYN || s->state == T_SYNRCVD;

        if (++s->retries > (syn ? 6 : RTX_LIMIT)) {
            die(s, ETIMEDOUT);
            return;
        }
        s->rto = umin(s->rto * 2, RTO_MAX);
        s->rtt_at = 0;
        if (syn) {
            emit(s, s->iss, (uint8_t)(s->state == T_SYN ? TF_SYN : TF_SYN | TF_ACK), 0, 0);
        } else {
            s->ssthresh = umax((s->snd_max - s->snd_una) / 2, 2 * s->mss);
            s->cwnd = s->mss;
            s->in_rec = s->dupacks = 0;
            s->snd_nxt = s->snd_una;
            retransmit_head(s);
            s->snd_nxt = s->snd_una + umin(s->tx_n, s->mss) + (s->fin_q && s->tx_n <= s->mss);
        }
        s->t_rtx = after(s->rto);
        return;
    }
    if (s->t_persist && now >= s->t_persist) {
        if (!s->tx_n) {
            s->t_persist = 0;
            return;
        }
        emit(s, s->snd_una, TF_ACK, 0, 1);
        if (sgt(s->snd_una + 1, s->snd_max))
            s->snd_max = s->snd_una + 1;
        if (s->persist_shift < 6)
            s->persist_shift++;
        s->t_persist = after(umin(s->rto << s->persist_shift, RTO_MAX));
    }
    if (s->so_keepalive && s->t_keep && now >= s->t_keep && (s->state == T_EST || s->state == T_CLOSEWAIT)) {
        if (s->probes++ >= KEEP_CNT) {
            die(s, ETIMEDOUT);
            return;
        }
        emit(s, s->snd_una - 1, TF_ACK, 0, 0);
        s->t_keep = after(KEEP_INTV);
    }
}

void tcp_timers(void)
{
    uint64_t now = pit_ticks();
    int i;

    for (i = 0; i < NSOCK; i++)
        if (socks[i].used && socks[i].type == S_STREAM && socks[i].state >= T_SYN && socks[i].state < T_DEAD)
            tick_one(&socks[i], now);
}

void tcp_pmtu(uint32_t dst, uint32_t mtu)
{
    uint32_t mss = mtu > 256 ? umin(mtu - 40, MSS) : 536;
    int i;

    for (i = 0; i < NSOCK; i++) {
        struct sock *s = &socks[i];

        if (s->used && s->type == S_STREAM && alive(s->state) && s->raddr == dst && s->mss > mss) {
            s->mss = mss;
            s->snd_nxt = s->snd_una;
            output(s);
        }
    }
}

int tcp_connect(struct sock *s, uint32_t addr, uint16_t port)
{
    int r;

    if (s->async) {
        net_poll();
        if (s->state == T_SYN)
            return -EALREADY;
        s->async = 0;
        if (s->state == T_DEAD) {
            r = s->err ? -s->err : -ECONNREFUSED;
            s->state = T_CLOSED;
            s->err = 0;
            return r;
        }
        return -EISCONN;
    }
    if (s->state != T_CLOSED)
        return -EISCONN;
    if (bufs(s) < 0)
        return -ENOMEM;
    r = ip_resolve(addr);
    if (r < 0)
        return r;
    s->rx_h = s->rx_n = s->tx_h = s->tx_n = 0;
    s->nooo = s->fin_seen = s->fin_q = s->fin_acked = 0;
    s->eof = s->err = s->wr_shut = s->rd_shut = 0;
    s->raddr = addr;
    s->rport = port;
    if (!s->laddr)
        s->laddr = ip_source(addr);
    if (!s->lport)
        s->lport = port_alloc();
    s->mss = MSS;
    s->rcv_nxt = 0;
    init_cc(s);
    new_iss(s);
    s->state = T_SYN;
    s->rtt_at = now_ms() + 1;
    s->t_rtx = after(s->rto);
    emit(s, s->iss, TF_SYN, 0, 0);
    if (s->nonblock) {
        s->async = 1;
        return -EINPROGRESS;
    }
    WAIT(s->state != T_SYN, ms_ticks(75000), r);
    if (s->state != T_SYN && s->state != T_DEAD)
        return 0;
    if (s->state == T_DEAD)
        r = -s->err;
    s->state = T_CLOSED;
    s->err = 0;
    s->t_rtx = 0;
    return r;
}

long tcp_send(struct sock *s, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    size_t done = 0;
    int r;

    while (done < n) {
        uint32_t room;

        if (s->state == T_DEAD)
            return done ? (long)done : s->err ? -s->err : -EPIPE;
        if (s->wr_shut)
            return done ? (long)done : -EPIPE;
        if (s->state != T_EST && s->state != T_CLOSEWAIT)
            return done ? (long)done : -ENOTCONN;
        room = TXSZ - s->tx_n;
        if (room) {
            uint32_t c = umin(room, (uint32_t)umin((uint32_t)(n - done), TXSZ));

            ring_put(s->tx, TXSZ, s->tx_h + s->tx_n, p + done, c);
            s->tx_n += c;
            done += c;
            output(s);
            continue;
        }
        net_poll();
        if (s->tx_n < TXSZ)
            continue;
        if (s->nonblock)
            return done ? (long)done : -EAGAIN;
        WAIT(s->tx_n < TXSZ || s->state == T_DEAD, s->sndtmo ? ms_ticks(s->sndtmo) : ms_ticks(60000), r);
        if (r == -EINTR)
            return done ? (long)done : r;
        if (r == -ETIMEDOUT && s->sndtmo)
            return done ? (long)done : -EAGAIN;
    }
    return (long)done;
}

long tcp_recv(struct sock *s, void *buf, size_t n, int flags)
{
    int r, nb = s->nonblock || (flags & SKM_DONTWAIT);
    uint32_t c;

    if (s->rd_shut)
        return 0;
    if (s->state == T_CLOSED || s->state == T_SYN || s->state == T_LISTEN)
        return -ENOTCONN;
    if (nb) {
        net_poll();
        if (!s->rx_n && !s->eof && s->state != T_DEAD)
            return -EAGAIN;
    } else {
        do {
            WAIT(s->rx_n || s->eof || s->state == T_DEAD,
                 s->rcvtmo ? ms_ticks(s->rcvtmo) : ms_ticks(60000), r);
        } while (r == -ETIMEDOUT && !s->rcvtmo);
        if (r < 0)
            return r == -ETIMEDOUT ? -EAGAIN : r;
    }
    if (!s->rx_n)
        return s->err && !s->eof ? -s->err : 0;
    c = (uint32_t)(n < s->rx_n ? n : s->rx_n);
    ring_get(s->rx, RXSZ, s->rx_h, buf, c);
    if (flags & SKM_PEEK)
        return (long)c;
    s->rx_h = (s->rx_h + c) % RXSZ;
    s->rx_n -= c;
    if (alive(s->state) && s->adv_wnd < 2 * MSS && window(s) >= 2 * MSS)
        send_ack(s);
    return (long)c;
}

static struct sock *accept_peek(struct sock *l)
{
    struct sock *best = NULL;
    int i;

    for (i = 0; i < NSOCK; i++) {
        struct sock *c = &socks[i];

        if (c->used && c->parent == l && c->state != T_SYNRCVD &&
            (!best || (int32_t)(c->order - best->order) < 0))
            best = c;
    }
    return best;
}

int tcp_listen(struct sock *s, int backlog)
{
    int i;

    if (s->state != T_CLOSED && s->state != T_LISTEN)
        return -EINVAL;
    if (!s->lport)
        s->lport = port_alloc();
    for (i = 0; i < NSOCK; i++)
        if (&socks[i] != s && socks[i].used && socks[i].state == T_LISTEN && socks[i].lport == s->lport)
            return -EADDRINUSE;
    s->backlog = backlog < 1 ? 1 : backlog > BACKLOG_MAX ? BACKLOG_MAX : backlog;
    s->state = T_LISTEN;
    return 0;
}

int tcp_accept(struct sock *l, struct sock **out)
{
    uint64_t end = l->rcvtmo ? pit_ticks() + ms_ticks(l->rcvtmo) : 0;

    for (;;) {
        struct sock *c;

        if (!l->used || l->state != T_LISTEN)
            return -EINVAL;
        net_poll();
        c = accept_peek(l);
        if (c) {
            c->parent = NULL;
            *out = c;
            return 0;
        }
        if (l->nonblock || (end && pit_ticks() >= end))
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_sleep_ticks(1);
    }
}

int tcp_poll(struct sock *s, int events)
{
    int r = 0;

    switch (s->state) {
    case T_LISTEN:
        return accept_peek(s) ? events & POLLIN : 0;
    case T_SYN:
        return 0;
    case T_CLOSED:
        return POLLHUP | (events & POLLOUT);
    case T_DEAD:
        return (s->err ? POLLERR : 0) | POLLHUP | (events & (POLLIN | POLLOUT));
    default:
        break;
    }
    if ((events & POLLIN) && (s->rx_n || s->eof || s->rd_shut))
        r |= POLLIN;
    if ((events & POLLOUT) && (s->wr_shut || TXSZ - s->tx_n >= 2048))
        r |= POLLOUT;
    if (s->eof && s->wr_shut)
        r |= POLLHUP;
    return r;
}

static void queue_fin(struct sock *s)
{
    s->wr_shut = 1;
    if (s->state == T_EST)
        s->state = T_FIN1;
    else if (s->state == T_CLOSEWAIT)
        s->state = T_LASTACK;
    else
        return;
    s->fin_q = 1;
    output(s);
}

int tcp_shutdown(struct sock *s, int how)
{
    if (!alive(s->state) && s->state != T_TIMEWAIT)
        return -ENOTCONN;
    if (how != 1)
        s->rd_shut = 1;
    if (how != 0 && !s->wr_shut)
        queue_fin(s);
    return 0;
}

static void abort_conn(struct sock *s)
{
    emit(s, s->snd_nxt, TF_RST | TF_ACK, 0, 0);
    sock_drop(s);
}

void tcp_close(struct sock *s)
{
    int i;

    if (s->state == T_LISTEN)
        for (i = 0; i < NSOCK; i++)
            if (socks[i].used && socks[i].parent == s)
                abort_conn(&socks[i]);
    if (s->state < T_EST || s->state == T_DEAD) {
        sock_drop(s);
        return;
    }
    if (s->rx_n && alive(s->state)) {
        abort_conn(s);
        return;
    }
    s->orphan = 1;
    s->parent = NULL;
    if (!s->wr_shut)
        queue_fin(s);
    if (s->state == T_FIN2)
        s->t_wait = after(FIN2_TMO);
    if (s->state == T_TIMEWAIT)
        buf_release(s);
}
