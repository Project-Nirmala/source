#ifndef _NIRMALA_INET_H
#define _NIRMALA_INET_H

#include <net.h>
#include <cpu.h>

#define P_ICMP 1
#define P_TCP  6
#define P_UDP  17

#define MSS    1460
#define RXSZ   65536u
#define TXSZ   65536u
#define DQ     8
#define NSOCK  256
#define OOO    8
#define BACKLOG_MAX 128

enum {
    T_CLOSED, T_LISTEN, T_SYN, T_SYNRCVD, T_EST, T_CLOSEWAIT,
    T_FIN1, T_FIN2, T_CLOSING, T_LASTACK, T_TIMEWAIT, T_DEAD
};
enum { S_STREAM = 1, S_DGRAM = 2, S_ICMP = 3 };

struct dgram { uint32_t addr; uint16_t port, len; uint8_t data[]; };
struct range { uint32_t lo, hi; };

struct sock {
    int      used, type, state, err, eof, connected;
    uint32_t laddr, raddr;
    uint16_t lport, rport;
    int      nonblock, async, rd_shut, wr_shut, orphan;
    int      so_reuse, so_keepalive, so_broadcast, nodelay, incoming;
    uint32_t rcvtmo, sndtmo;
    struct sock *parent;
    int      backlog;
    uint32_t order;

    struct dgram *dq[DQ];
    int      dq_h, dq_n;

    uint8_t *rx, *tx;
    uint32_t rx_h, rx_n, tx_h, tx_n;
    struct range ooo[OOO];
    int      nooo, fin_seen;
    uint32_t fin_seq, rcv_nxt, adv_wnd;

    uint32_t iss, snd_una, snd_nxt, snd_max, snd_wnd, wl1, wl2;
    int      fin_q, fin_acked;
    uint32_t mss, cwnd, ssthresh, recover;
    int      dupacks, in_rec, retries;
    uint32_t srtt, rttvar, rto, rtt_seq;
    uint64_t rtt_at, t_rtx, t_persist, t_wait, t_keep;
    int      persist_shift, probes;
};

extern struct sock socks[NSOCK];

uint32_t net_csum(uint32_t src, uint32_t dst, uint8_t proto, const void *d, size_t n);
int      ip_output(uint8_t proto, uint32_t src, uint32_t dst, const void *pl, size_t len, int block);
int      ip_resolve(uint32_t dst);
uint32_t ip_source(uint32_t dst);

struct sock *sock_alloc(void);
void     sock_drop(struct sock *s);
uint16_t port_alloc(void);

void tcp_input(uint32_t src, uint32_t dst, const uint8_t *d, size_t len);
void tcp_timers(void);
void tcp_pmtu(uint32_t dst, uint32_t mtu);
int  tcp_connect(struct sock *s, uint32_t addr, uint16_t port);
long tcp_send(struct sock *s, const void *buf, size_t n);
long tcp_recv(struct sock *s, void *buf, size_t n, int flags);
int  tcp_listen(struct sock *s, int backlog);
int  tcp_accept(struct sock *l, struct sock **out);
int  tcp_poll(struct sock *s, int events);
int  tcp_shutdown(struct sock *s, int how);
void tcp_close(struct sock *s);

#define WAIT(cond, ticks, rv)                                           \
    do {                                                                \
        uint64_t _e = pit_ticks() + (uint64_t)(ticks);                  \
        int _k;                                                         \
        (rv) = 0;                                                       \
        for (;;) {                                                      \
            for (_k = 0; _k < 200; _k++) {                              \
                net_poll();                                             \
                if (cond)                                               \
                    break;                                              \
                cpu_pause();                                            \
            }                                                           \
            if (cond)                                                   \
                break;                                                  \
            if (sig_ready(curproc)) { (rv) = -EINTR; break; }           \
            if (pit_ticks() >= _e) { (rv) = -ETIMEDOUT; break; }        \
            proc_sleep_ticks(1);                                        \
        }                                                               \
    } while (0)

static inline uint64_t ms_ticks(uint32_t ms)
{
    return ((uint64_t)ms * pit_hz() + 999) / 1000;
}

#endif
