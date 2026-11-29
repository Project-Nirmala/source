#ifndef _LIBC_SYS_SOCKET_H
#define _LIBC_SYS_SOCKET_H

#include <sys/types.h>
#include <stddef.h>

#define AF_UNSPEC   0
#define AF_UNIX     1
#define AF_INET     2
#define AF_INET6    10
#define PF_UNSPEC   AF_UNSPEC
#define PF_UNIX     AF_UNIX
#define PF_INET     AF_INET
#define PF_INET6    AF_INET6
#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define SOCK_RAW    3
#define SOL_SOCKET  1
#define SO_REUSEADDR 2
#define SO_KEEPALIVE 9
#define SO_RCVBUF   8
#define SO_SNDBUF   7
#define SO_ERROR    4
#define SOMAXCONN   128
#define SHUT_RD     0
#define SHUT_WR     1
#define SHUT_RDWR   2
#define MSG_PEEK    2
#define MSG_DONTWAIT 0x40
#define MSG_NOSIGNAL 0x4000

typedef unsigned int   socklen_t;
typedef unsigned short sa_family_t;

struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

struct sockaddr_storage {
    sa_family_t   ss_family;
    char          __ss_pad[126];
    unsigned long __ss_align;
};

#define htons(x) ((unsigned short)__builtin_bswap16(x))
#define ntohs(x) ((unsigned short)__builtin_bswap16(x))
#define htonl(x) ((unsigned)__builtin_bswap32(x))
#define ntohl(x) ((unsigned)__builtin_bswap32(x))

struct netinfo {
    unsigned       ip, mask, gw, dns;
    unsigned char  mac[6];
    unsigned short up;
};

int     socket(int domain, int type, int proto);
int     connect(int fd, const void *addr, unsigned len);
int     bind(int fd, const void *addr, unsigned len);
ssize_t sendto(int fd, const void *buf, size_t n, int flags, const void *addr, unsigned len);
ssize_t recvfrom(int fd, void *buf, size_t n, int flags, void *addr, unsigned *len);
int     netinfo(struct netinfo *out);
int     resolve(const char *host, unsigned *ip);

#include <netinet/in.h>

#endif
