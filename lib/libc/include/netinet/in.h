#ifndef _LIBC_NETINET_IN_H
#define _LIBC_NETINET_IN_H

#include <sys/types.h>
#include <sys/socket.h>
#include <stdint.h>

typedef uint16_t in_port_t;
typedef uint32_t in_addr_t;

struct in_addr {
    in_addr_t s_addr;
};

struct sockaddr_in {
    sa_family_t    sin_family;
    in_port_t      sin_port;
    struct in_addr sin_addr;
    unsigned char  sin_zero[8];
};

struct in6_addr {
    uint8_t s6_addr[16];
};

struct sockaddr_in6 {
    sa_family_t     sin6_family;
    in_port_t       sin6_port;
    uint32_t        sin6_flowinfo;
    struct in6_addr sin6_addr;
    uint32_t        sin6_scope_id;
};

#define IPPORT_RESERVED 1024
#define IPPROTO_IP   0
#define IPPROTO_ICMP 1
#define IPPROTO_TCP  6
#define IPPROTO_UDP  17
#define IPPROTO_IPV6 41
#define INADDR_ANY       ((in_addr_t)0x00000000)
#define INADDR_LOOPBACK  ((in_addr_t)0x7f000001)
#define INADDR_BROADCAST ((in_addr_t)0xffffffff)
#define INET_ADDRSTRLEN  16
#define INET6_ADDRSTRLEN 46

#define IN6_IS_ADDR_UNSPECIFIED(a) (!((a)->s6_addr[0]|(a)->s6_addr[1]|(a)->s6_addr[2]|(a)->s6_addr[3]|(a)->s6_addr[4]|(a)->s6_addr[5]|(a)->s6_addr[6]|(a)->s6_addr[7]|(a)->s6_addr[8]|(a)->s6_addr[9]|(a)->s6_addr[10]|(a)->s6_addr[11]|(a)->s6_addr[12]|(a)->s6_addr[13]|(a)->s6_addr[14]|(a)->s6_addr[15]))
#define IN6_IS_ADDR_LOOPBACK(a) (!((a)->s6_addr[0]|(a)->s6_addr[1]|(a)->s6_addr[2]|(a)->s6_addr[3]|(a)->s6_addr[4]|(a)->s6_addr[5]|(a)->s6_addr[6]|(a)->s6_addr[7]|(a)->s6_addr[8]|(a)->s6_addr[9]|(a)->s6_addr[10]|(a)->s6_addr[11]|(a)->s6_addr[12]|(a)->s6_addr[13]|(a)->s6_addr[14]) && (a)->s6_addr[15] == 1)
#define IN6_IS_ADDR_V4MAPPED(a) (!((a)->s6_addr[0]|(a)->s6_addr[1]|(a)->s6_addr[2]|(a)->s6_addr[3]|(a)->s6_addr[4]|(a)->s6_addr[5]|(a)->s6_addr[6]|(a)->s6_addr[7]|(a)->s6_addr[8]|(a)->s6_addr[9]) && (a)->s6_addr[10] == 0xff && (a)->s6_addr[11] == 0xff)
#define IN6_IS_ADDR_LINKLOCAL(a) ((a)->s6_addr[0] == 0xfe && ((a)->s6_addr[1] & 0xc0) == 0x80)
#define IN6_IS_ADDR_MULTICAST(a) ((a)->s6_addr[0] == 0xff)

#ifndef IPV6_UNICAST_HOPS
#define IPV6_UNICAST_HOPS 16
#endif
#ifndef IPV6_TCLASS
#define IPV6_TCLASS 67
#endif
#ifndef IPV6_MINHOPCOUNT
#define IPV6_MINHOPCOUNT 73
#endif
#ifndef IP_TOS
#define IP_TOS 0x01
#endif
#ifndef IP_TTL
#define IP_TTL 0x02
#endif
#ifndef IP_MINTTL
#define IP_MINTTL 0x15
#endif
#endif
