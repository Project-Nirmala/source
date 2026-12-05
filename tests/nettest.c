#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

#define HOST_IP "10.0.2.2"

static int fails;

#define CHECK(name, cond)                                         \
    do {                                                          \
        int ok_ = !!(cond);                                       \
        printf("%s %s\n", ok_ ? "PASS" : "FAIL", name);           \
        if (!ok_)                                                 \
            fails++;                                              \
    } while (0)

static void mkaddr(struct sockaddr_in *sa, unsigned short port)
{
    memset(sa, 0, sizeof(*sa));
    sa->sin_family = AF_INET;
    sa->sin_port = htons(port);
    sa->sin_addr.s_addr = inet_addr(HOST_IP);
}

static long now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void test_async_connect(void)
{
    struct sockaddr_in sa, name;
    socklen_t nl = sizeof(name), el, tl;
    struct pollfd p;
    char buf[512], peek[8], got[8];
    int fd, err = -1, one = 1, ty = 0, r, total = 0;
    long n, t0;

    fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    CHECK("socket with SOCK_NONBLOCK|SOCK_CLOEXEC", fd >= 0);
    CHECK("F_GETFL reports O_NONBLOCK", (fcntl(fd, F_GETFL) & O_NONBLOCK) != 0);
    CHECK("F_GETFD reports FD_CLOEXEC", (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
    mkaddr(&sa, 8081);
    r = connect(fd, &sa, sizeof(sa));
    CHECK("nonblocking connect returns EINPROGRESS", r < 0 && errno == EINPROGRESS);
    p.fd = fd;
    p.events = POLLOUT;
    p.revents = 0;
    r = poll(&p, 1, 5000);
    CHECK("poll reports POLLOUT when connected", r == 1 && (p.revents & POLLOUT));
    el = sizeof(err);
    r = getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
    CHECK("SO_ERROR is 0 after connect", r == 0 && err == 0);
    r = connect(fd, &sa, sizeof(sa));
    CHECK("second connect returns EISCONN", r < 0 && errno == EISCONN);
    r = getpeername(fd, (struct sockaddr *)&name, &nl);
    CHECK("getpeername matches server", r == 0 && name.sin_port == htons(8081) && name.sin_addr.s_addr == sa.sin_addr.s_addr);
    nl = sizeof(name);
    r = getsockname(fd, (struct sockaddr *)&name, &nl);
    CHECK("getsockname returns local endpoint", r == 0 && name.sin_port != 0 && name.sin_addr.s_addr != 0 && nl == sizeof(name));
    r = setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    CHECK("setsockopt TCP_NODELAY", r == 0);
    one = 0;
    el = sizeof(one);
    r = getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, &el);
    CHECK("getsockopt TCP_NODELAY reads back 1", r == 0 && one == 1);
    one = 1;
    CHECK("setsockopt SO_KEEPALIVE", setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one)) == 0);
    CHECK("setsockopt TCP_KEEPIDLE accepted", setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &one, sizeof(one)) == 0);
    tl = sizeof(ty);
    r = getsockopt(fd, SOL_SOCKET, SO_TYPE, &ty, &tl);
    CHECK("SO_TYPE is SOCK_STREAM", r == 0 && ty == SOCK_STREAM);
    CHECK("unknown option returns ENOPROTOOPT", setsockopt(fd, SOL_SOCKET, 999, &one, sizeof(one)) < 0 && errno == ENOPROTOOPT);
    n = recv(fd, buf, sizeof(buf), 0);
    CHECK("recv without data returns EAGAIN", n < 0 && errno == EAGAIN);
    n = send(fd, "GET / HTTP/1.0\r\n\r\n", 18, 0);
    CHECK("send request", n == 18);
    p.events = POLLIN;
    r = poll(&p, 1, 0);
    CHECK("poll with zero timeout returns immediately", r == 0);
    t0 = now_ms();
    r = poll(&p, 1, 5000);
    CHECK("poll reports POLLIN when data arrives", r == 1 && (p.revents & POLLIN));
    CHECK("poll actually waited for the server delay", now_ms() - t0 >= 100);
    n = recv(fd, peek, 5, MSG_PEEK);
    CHECK("MSG_PEEK returns data", n == 5);
    n = recv(fd, got, 5, 0);
    CHECK("recv after MSG_PEEK returns the same data", n == 5 && !memcmp(peek, got, 5));
    ioctl(fd, FIONREAD, &r);
    CHECK("FIONREAD reports pending bytes", r > 0);
    memcpy(buf, got, 5);
    total = 5;
    for (;;) {
        p.events = POLLIN;
        if (poll(&p, 1, 5000) != 1)
            break;
        n = recv(fd, buf + total, sizeof(buf) - 1 - total, 0);
        if (n <= 0)
            break;
        total += (int)n;
    }
    buf[total] = 0;
    CHECK("full response received", strstr(buf, "HELLO-WORLD") != NULL);
    CHECK("recv returns 0 at end of stream", n == 0);
    CHECK("poll reports POLLIN at end of stream", poll(&p, 1, 0) == 1 && (p.revents & POLLIN));
    CHECK("shutdown SHUT_WR succeeds", shutdown(fd, SHUT_WR) == 0);
    CHECK("send after shutdown returns EPIPE", send(fd, "x", 1, 0) < 0 && errno == EPIPE);
    close(fd);
}

static void test_refused(void)
{
    struct sockaddr_in sa;
    struct pollfd p;
    int fd, err = 0, r;
    socklen_t el = sizeof(err);
    long t0;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    mkaddr(&sa, 1);
    r = connect(fd, &sa, sizeof(sa));
    CHECK("connect to closed port returns EINPROGRESS", r < 0 && errno == EINPROGRESS);
    p.fd = fd;
    p.events = POLLOUT;
    p.revents = 0;
    t0 = now_ms();
    r = poll(&p, 1, 15000);
    CHECK("poll reports POLLERR for failed connect", r == 1 && (p.revents & POLLERR));
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
    printf("INFO failed connect: SO_ERROR=%d after %ld ms\n", err, now_ms() - t0);
    CHECK("SO_ERROR is ECONNREFUSED or ETIMEDOUT", err == ECONNREFUSED || err == ETIMEDOUT);
    r = connect(fd, &sa, sizeof(sa));
    CHECK("connect after failure reports the error", r < 0 && (errno == ECONNREFUSED || errno == ETIMEDOUT));
    close(fd);
}

static void test_blocking_shutdown(void)
{
    struct sockaddr_in sa;
    char buf[16];
    int fd;
    long n;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    mkaddr(&sa, 8082);
    CHECK("blocking connect", connect(fd, &sa, sizeof(sa)) == 0);
    CHECK("send before half-close", send(fd, "hello", 5, 0) == 5);
    CHECK("shutdown SHUT_WR", shutdown(fd, SHUT_WR) == 0);
    n = recv(fd, buf, sizeof(buf), 0);
    CHECK("reply received after half-close", n == 3 && !memcmp(buf, "bye", 3));
    n = recv(fd, buf, sizeof(buf), 0);
    CHECK("end of stream after reply", n == 0);
    close(fd);
}

static void test_rcvtimeo_and_fionbio(void)
{
    struct sockaddr_in sa;
    struct { long sec, usec; } tv = { 0, 300000 }, back = { -1, -1 };
    socklen_t bl = sizeof(back);
    struct pollfd p;
    char buf[8];
    int fd, one = 1, r;
    long t0, n;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    mkaddr(&sa, 8083);
    CHECK("connect to silent server", connect(fd, &sa, sizeof(sa)) == 0);
    CHECK("setsockopt SO_RCVTIMEO", setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
    CHECK("getsockopt SO_RCVTIMEO reads back", getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &back, &bl) == 0 && back.sec == 0 && back.usec == 300000);
    t0 = now_ms();
    n = recv(fd, buf, sizeof(buf), 0);
    CHECK("recv times out with EAGAIN", n < 0 && errno == EAGAIN);
    CHECK("recv timeout duration is close to 300 ms", now_ms() - t0 >= 250 && now_ms() - t0 < 1500);
    CHECK("ioctl FIONBIO", ioctl(fd, FIONBIO, &one) == 0);
    t0 = now_ms();
    n = recv(fd, buf, sizeof(buf), 0);
    CHECK("recv returns EAGAIN immediately after FIONBIO", n < 0 && errno == EAGAIN && now_ms() - t0 < 100);
    n = recv(fd, buf, sizeof(buf), MSG_DONTWAIT);
    CHECK("MSG_DONTWAIT returns EAGAIN", n < 0 && errno == EAGAIN);
    p.fd = fd;
    p.events = POLLIN | POLLOUT;
    r = poll(&p, 1, 0);
    CHECK("idle socket is writable but not readable", r == 1 && (p.revents & POLLOUT) && !(p.revents & POLLIN));
    close(fd);
}

static void test_poll_misc(void)
{
    struct pollfd p[3];
    int fds[2], r, f;
    long t0;
    char c = 'x';

    t0 = now_ms();
    r = poll(NULL, 0, 200);
    CHECK("poll sleeps for the timeout", r == 0 && now_ms() - t0 >= 180 && now_ms() - t0 < 600);
    CHECK("pipe", pipe(fds) == 0);
    p[0].fd = fds[0];
    p[0].events = POLLIN;
    p[1].fd = fds[1];
    p[1].events = POLLOUT;
    p[2].fd = 999;
    p[2].events = POLLIN;
    r = poll(p, 3, 0);
    CHECK("empty pipe: read end idle, write end ready, bad fd flagged", r == 2 && p[0].revents == 0 && (p[1].revents & POLLOUT) && (p[2].revents & POLLNVAL));
    write(fds[1], &c, 1);
    r = poll(p, 1, 0);
    CHECK("pipe becomes readable after write", r == 1 && (p[0].revents & POLLIN));
    read(fds[0], &c, 1);
    close(fds[1]);
    p[0].events = POLLIN;
    r = poll(p, 1, 0);
    CHECK("pipe reports POLLHUP when writer closes", r == 1 && (p[0].revents & POLLHUP));
    close(fds[0]);
    f = open("/etc/passwd", O_RDONLY);
    p[0].fd = f;
    p[0].events = POLLIN | POLLOUT;
    r = poll(p, 1, 0);
    CHECK("regular file is always ready", r == 1 && (p[0].revents & POLLIN));
    close(f);
}

static void test_getaddrinfo(void)
{
    struct addrinfo hints, *res = NULL, *ai;
    struct sockaddr_in *sin;
    char host[64], serv[32], buf[512];
    int r, fd, total = 0;
    long n;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    r = getaddrinfo(HOST_IP, "8081", &hints, &res);
    CHECK("getaddrinfo numeric host and port", r == 0 && res != NULL);
    sin = (struct sockaddr_in *)res->ai_addr;
    CHECK("result fields", res->ai_family == AF_INET && res->ai_socktype == SOCK_STREAM && res->ai_protocol == IPPROTO_TCP && sin->sin_port == htons(8081) && sin->sin_addr.s_addr == inet_addr(HOST_IP) && res->ai_addrlen == sizeof(*sin));
    CHECK("getnameinfo numeric", getnameinfo(res->ai_addr, res->ai_addrlen, host, sizeof(host), serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV) == 0 && !strcmp(host, HOST_IP) && !strcmp(serv, "8081"));
    fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    CHECK("connect using getaddrinfo result", fd >= 0 && connect(fd, res->ai_addr, res->ai_addrlen) == 0);
    send(fd, "GET / HTTP/1.0\r\n\r\n", 18, 0);
    while ((n = recv(fd, buf + total, sizeof(buf) - 1 - total, 0)) > 0)
        total += (int)n;
    buf[total] = 0;
    CHECK("response through getaddrinfo socket", strstr(buf, "HELLO-WORLD") != NULL);
    close(fd);
    freeaddrinfo(res);
    hints.ai_flags = AI_NUMERICHOST;
    CHECK("AI_NUMERICHOST rejects names", getaddrinfo("localhost", NULL, &hints, &res) == EAI_NONAME);
    hints.ai_flags = 0;
    hints.ai_socktype = 0;
    r = getaddrinfo("localhost", "http", &hints, &res);
    CHECK("localhost with service name", r == 0 && res && ((struct sockaddr_in *)res->ai_addr)->sin_port == htons(80) && ((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr == htonl(0x7f000001));
    for (r = 0, ai = res; ai; ai = ai->ai_next)
        r++;
    CHECK("socktype 0 yields stream entry first", res && res->ai_socktype == SOCK_STREAM && r >= 1);
    freeaddrinfo(res);
    CHECK("unknown service returns EAI_SERVICE", getaddrinfo("localhost", "no-such-service", &hints, &res) == EAI_SERVICE);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    r = getaddrinfo(NULL, "8080", &hints, &res);
    CHECK("AI_PASSIVE gives INADDR_ANY", r == 0 && ((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr == 0);
    freeaddrinfo(res);
    CHECK("gai_strerror is non-empty", gai_strerror(EAI_NONAME)[0] != 0);
}

int main(void)
{
    test_async_connect();
    test_refused();
    test_blocking_shutdown();
    test_rcvtimeo_and_fionbio();
    test_poll_misc();
    test_getaddrinfo();
    printf("DONE fails=%d\n", fails);
    return fails != 0;
}
