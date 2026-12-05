#include <netdb.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct ai_entry {
    struct addrinfo    ai;
    struct sockaddr_in sin;
};

static int parse_port(const char *svc, const char *proto, int numeric_only, unsigned short *port)
{
    char *end;
    unsigned long v;
    struct servent *se;

    if (!svc) {
        *port = 0;
        return 0;
    }
    v = strtoul(svc, &end, 10);
    if (*svc && !*end) {
        if (v > 65535)
            return EAI_SERVICE;
        *port = htons((unsigned short)v);
        return 0;
    }
    if (numeric_only)
        return EAI_NONAME;
    se = getservbyname(svc, proto);
    if (!se)
        return EAI_SERVICE;
    *port = (unsigned short)se->s_port;
    return 0;
}

int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
    static const int types[] = { SOCK_STREAM, SOCK_DGRAM };
    static const int protos[] = { IPPROTO_TCP, IPPROTO_UDP };
    static const char *const pnames[] = { "tcp", "udp" };
    int flags = 0, family = AF_UNSPEC, socktype = 0, protocol = 0, i, last = EAI_NONAME;
    struct addrinfo *head = NULL, **tail = &head;
    struct in_addr a;
    unsigned short port;
    unsigned ip;

    if (hints) {
        flags = hints->ai_flags;
        family = hints->ai_family;
        socktype = hints->ai_socktype;
        protocol = hints->ai_protocol;
    }
    if (!node && !service)
        return EAI_NONAME;
    if (flags & ~(AI_PASSIVE | AI_CANONNAME | AI_NUMERICHOST | AI_V4MAPPED | AI_ALL | AI_ADDRCONFIG | AI_NUMERICSERV))
        return EAI_BADFLAGS;
    if ((flags & AI_CANONNAME) && !node)
        return EAI_BADFLAGS;
    if (family == AF_INET6)
        return EAI_NONAME;
    if (family != AF_UNSPEC && family != AF_INET)
        return EAI_FAMILY;
    if (socktype != 0 && socktype != SOCK_STREAM && socktype != SOCK_DGRAM)
        return EAI_SOCKTYPE;
    if (protocol != 0 && protocol != IPPROTO_TCP && protocol != IPPROTO_UDP)
        return EAI_SOCKTYPE;
    if (!node)
        ip = (flags & AI_PASSIVE) ? 0 : htonl(INADDR_LOOPBACK);
    else if (inet_aton(node, &a))
        ip = a.s_addr;
    else if (flags & AI_NUMERICHOST)
        return EAI_NONAME;
    else if (!strcasecmp(node, "localhost"))
        ip = htonl(INADDR_LOOPBACK);
    else if (resolve(node, &ip) < 0)
        return EAI_NONAME;
    for (i = 0; i < 2; i++) {
        struct ai_entry *e;
        int err;

        if (socktype && types[i] != socktype)
            continue;
        if (protocol && protos[i] != protocol)
            continue;
        err = parse_port(service, pnames[i], flags & AI_NUMERICSERV, &port);
        if (err) {
            last = err;
            if (socktype || protocol)
                break;
            continue;
        }
        e = calloc(1, sizeof(*e));
        if (!e) {
            freeaddrinfo(head);
            return EAI_MEMORY;
        }
        e->sin.sin_family = AF_INET;
        e->sin.sin_port = port;
        e->sin.sin_addr.s_addr = ip;
        e->ai.ai_flags = flags;
        e->ai.ai_family = AF_INET;
        e->ai.ai_socktype = types[i];
        e->ai.ai_protocol = protos[i];
        e->ai.ai_addrlen = sizeof(e->sin);
        e->ai.ai_addr = (struct sockaddr *)&e->sin;
        if ((flags & AI_CANONNAME) && !head) {
            e->ai.ai_canonname = strdup(node);
            if (!e->ai.ai_canonname) {
                free(e);
                return EAI_MEMORY;
            }
        }
        *tail = &e->ai;
        tail = &e->ai.ai_next;
    }
    if (!head)
        return last;
    *res = head;
    return 0;
}

void freeaddrinfo(struct addrinfo *res)
{
    while (res) {
        struct addrinfo *next = res->ai_next;

        free(res->ai_canonname);
        free(res);
        res = next;
    }
}

const char *gai_strerror(int err)
{
    switch (err) {
    case 0:            return "Success";
    case EAI_BADFLAGS: return "Bad value for ai_flags";
    case EAI_NONAME:   return "Name or service not known";
    case EAI_AGAIN:    return "Temporary failure in name resolution";
    case EAI_FAIL:     return "Non-recoverable failure in name resolution";
    case EAI_FAMILY:   return "Address family not supported";
    case EAI_SOCKTYPE: return "Socket type not supported";
    case EAI_SERVICE:  return "Service not supported for socket type";
    case EAI_MEMORY:   return "Memory allocation failure";
    case EAI_SYSTEM:   return "System error";
    case EAI_OVERFLOW: return "Result too large for supplied buffer";
    default:           return "Unknown error";
    }
}

int getnameinfo(const struct sockaddr *sa, socklen_t salen, char *host, socklen_t hostlen, char *serv, socklen_t servlen, int flags)
{
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    char tmp[64];
    const char *name;

    if (!sa || salen < sizeof(*in) || sa->sa_family != AF_INET)
        return EAI_FAMILY;
    if (host && hostlen) {
        struct hostent *he = NULL;

        if (!(flags & NI_NUMERICHOST))
            he = gethostbyaddr(&in->sin_addr, 4, AF_INET);
        if (he) {
            name = he->h_name;
        } else {
            if (flags & NI_NAMEREQD)
                return EAI_NONAME;
            inet_ntop(AF_INET, &in->sin_addr, tmp, sizeof(tmp));
            name = tmp;
        }
        if (strlen(name) >= hostlen)
            return EAI_OVERFLOW;
        strcpy(host, name);
    }
    if (serv && servlen) {
        struct servent *se = NULL;

        if (!(flags & NI_NUMERICSERV))
            se = getservbyport(in->sin_port, (flags & NI_DGRAM) ? "udp" : "tcp");
        if (se) {
            name = se->s_name;
        } else {
            snprintf(tmp, sizeof(tmp), "%u", (unsigned)ntohs(in->sin_port));
            name = tmp;
        }
        if (strlen(name) >= servlen)
            return EAI_OVERFLOW;
        strcpy(serv, name);
    }
    return 0;
}
