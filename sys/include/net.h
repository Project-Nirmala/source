#ifndef _NIRMALA_NET_H
#define _NIRMALA_NET_H

#include <types.h>
#include <kpoll.h>

struct netinfo {
    uint32_t ip, mask, gw, dns;
    uint8_t  mac[6];
    uint16_t up;
};

bool e1000_probe(uint8_t mac[6]);
int  e1000_send(const void *frame, size_t len);
void e1000_poll(void (*rx)(const uint8_t *, size_t));
bool pcnet_probe(uint8_t mac[6]);
int  pcnet_send(const void *frame, size_t len);
void pcnet_poll(void (*rx)(const uint8_t *, size_t));
bool tulip_probe(uint8_t mac[6]);
int  tulip_send(const void *frame, size_t len);
void tulip_poll(void (*rx)(const uint8_t *, size_t));

#define SKM_PEEK     0x02
#define SKM_DONTWAIT 0x40

struct sock;

bool vnet_probe(uint8_t mac[6]);
int  vnet_send(const void *frame, size_t len);
void vnet_poll(void (*rx)(const uint8_t *, size_t));

void net_init(void);
void net_poll(void);
void net_tick(void);
int  sock_type(struct sock *s);
int  net_up(void);
void net_info(struct netinfo *out);
int  net_set_static(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns);

struct sock *sock_new(int type);
void         sock_free(struct sock *s);
int          sock_connect(struct sock *s, uint32_t addr, uint16_t port);
int          sock_bind(struct sock *s, uint32_t addr, uint16_t port);
int          sock_listen(struct sock *s, int backlog);
int          sock_accept(struct sock *l, struct sock **out);
long         sock_send(struct sock *s, const void *buf, size_t n, uint32_t addr, uint16_t port, int hasdst);
long         sock_recv(struct sock *s, void *buf, size_t n, uint32_t *addr, uint16_t *port, int flags);
int          sock_poll(struct sock *s, int events);
struct vnode;
int          sock_is_inet(const struct vnode *vn);
int          sock_shutdown(struct sock *s, int how);
int          sock_name(struct sock *s, int peer, uint32_t *addr, uint16_t *port);
int          sock_setopt(struct sock *s, int level, int opt, int val);
int          sock_getopt(struct sock *s, int level, int opt, int *val);
void         sock_set_nonblock(struct sock *s, int on);
int          sock_avail(struct sock *s);

#endif
