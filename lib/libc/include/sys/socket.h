#ifndef _LIBC_SYS_SOCKET_H
#define _LIBC_SYS_SOCKET_H

#include <sys/types.h>
#include <stddef.h>
#include <sys/uio.h>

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
#define SOCK_NONBLOCK 04000
#define SOCK_CLOEXEC  02000000
#define SOL_SOCKET  1
#define SOL_TCP     6
#define SO_DEBUG    1
#define SO_REUSEPORT 15
#define SO_REUSEADDR 2
#define SO_TYPE     3
#define SO_BROADCAST 6
#define SO_LINGER   13
#define SO_RCVTIMEO 20
#define SO_SNDTIMEO 21
#define SO_KEEPALIVE 9
#define SO_RCVBUF   8
#define SO_SNDBUF   7
#define SO_ERROR    4
#define SOMAXCONN   128
#define SHUT_RD     0
#define SHUT_WR     1
#define SHUT_RDWR   2
#define MSG_PEEK    2
#define MSG_WAITALL 0x100
#define MSG_DONTWAIT 0x40
#define MSG_NOSIGNAL 0x4000

typedef unsigned int   socklen_t;
typedef unsigned short sa_family_t;

struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

struct linger {
    int l_onoff;
    int l_linger;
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

#define SCM_RIGHTS  1
#define MSG_CTRUNC  8

struct msghdr {
    void         *msg_name;
    socklen_t     msg_namelen;
    struct iovec *msg_iov;
    size_t        msg_iovlen;
    void         *msg_control;
    size_t        msg_controllen;
    int           msg_flags;
};

struct cmsghdr {
    size_t cmsg_len;
    int    cmsg_level;
    int    cmsg_type;
};

#define CMSG_ALIGN(n)   (((n) + sizeof(size_t) - 1) & ~(sizeof(size_t) - 1))
#define CMSG_LEN(n)     (sizeof(struct cmsghdr) + (n))
#define CMSG_SPACE(n)   (sizeof(struct cmsghdr) + CMSG_ALIGN(n))
#define CMSG_DATA(c)    ((unsigned char *)((struct cmsghdr *)(c) + 1))
#define CMSG_FIRSTHDR(m) ((m)->msg_controllen >= sizeof(struct cmsghdr) ? (struct cmsghdr *)(m)->msg_control : (struct cmsghdr *)0)
#define CMSG_NXTHDR(m, c) ((struct cmsghdr *)0)

ssize_t sendmsg(int fd, const struct msghdr *msg, int flags);
ssize_t recvmsg(int fd, struct msghdr *msg, int flags);

struct netinfo {
    unsigned       ip, mask, gw, dns;
    unsigned char  mac[6];
    unsigned short up;
};

int     socket(int domain, int type, int proto);
int     connect(int fd, const void *addr, unsigned len);
int     bind(int fd, const void *addr, unsigned len);
int     listen(int fd, int backlog);
int     accept(int fd, void *addr, socklen_t *len);
int     accept4(int fd, void *addr, socklen_t *len, int flags);
int     socketpair(int domain, int type, int proto, int sv[2]);
ssize_t sendto(int fd, const void *buf, size_t n, int flags, const void *addr, unsigned len);
ssize_t recvfrom(int fd, void *buf, size_t n, int flags, void *addr, unsigned *len);
ssize_t send(int fd, const void *buf, size_t n, int flags);
ssize_t recv(int fd, void *buf, size_t n, int flags);
int     getsockname(int fd, struct sockaddr *addr, socklen_t *len);
int     getpeername(int fd, struct sockaddr *addr, socklen_t *len);
int     getsockopt(int fd, int level, int opt, void *val, socklen_t *len);
int     setsockopt(int fd, int level, int opt, const void *val, socklen_t len);
int     shutdown(int fd, int how);
int     netinfo(struct netinfo *out);
int     resolve(const char *host, unsigned *ip);

#include <netinet/in.h>

#endif
