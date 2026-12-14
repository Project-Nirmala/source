#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/stat.h>

static int fails;

static void check(int ok, const char *what)
{
    printf("unixtest: %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
}

int main(void)
{
    int sv[2], ls, c, a, st;
    char buf[64];
    struct sockaddr_un sa, pa;
    socklen_t pl;
    struct pollfd p;
    pid_t pid;
    int fl;

    check(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
    check(write(sv[0], "hello", 5) == 5, "pair write");
    check(read(sv[1], buf, sizeof(buf)) == 5 && memcmp(buf, "hello", 5) == 0, "pair read");
    check(write(sv[1], "back", 4) == 4 && read(sv[0], buf, sizeof(buf)) == 4, "pair reverse");
    fl = fcntl(sv[0], F_GETFL);
    fcntl(sv[0], F_SETFL, fl | O_NONBLOCK);
    check(read(sv[0], buf, sizeof(buf)) < 0 && errno == EAGAIN, "nonblock EAGAIN");
    p.fd = sv[1];
    p.events = POLLOUT;
    check(poll(&p, 1, 0) == 1 && (p.revents & POLLOUT), "poll POLLOUT");
    close(sv[1]);
    check(read(sv[0], buf, sizeof(buf)) == 0, "peer closed reads 0");
    check(write(sv[0], "x", 1) < 0 && errno == EPIPE, "peer closed write EPIPE");
    close(sv[0]);

    mkdir("/tmp/.X11-unix", 01777);
    unlink("/tmp/.X11-unix/X9");
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strcpy(sa.sun_path, "/tmp/.X11-unix/X9");
    ls = socket(AF_UNIX, SOCK_STREAM, 0);
    check(ls >= 0, "socket");
    check(bind(ls, &sa, sizeof(sa)) == 0, "bind");
    check(chmod(sa.sun_path, 0777) == 0, "chmod socket path");
    check(listen(ls, 5) == 0, "listen");
    check(access(sa.sun_path, F_OK) == 0, "path exists");

    c = socket(AF_UNIX, SOCK_STREAM, 0);
    check(connect(c, &sa, sizeof(sa)) == 0, "connect");
    memset(&pa, 0, sizeof(pa));
    pl = sizeof(pa);
    a = accept(ls, &pa, &pl);
    check(a >= 0, "accept");
    check(write(c, "ping", 4) == 4 && read(a, buf, sizeof(buf)) == 4, "client->server");
    check(write(a, "pong", 4) == 4 && read(c, buf, sizeof(buf)) == 4, "server->client");
    close(a);
    close(c);

    pid = fork();
    if (pid == 0) {
        int k = socket(AF_UNIX, SOCK_STREAM, 0);
        int i, good = 1;

        sleep(1);
        if (connect(k, &sa, sizeof(sa)) < 0)
            _exit(2);
        for (i = 0; i < 2000; i++) {
            char m[32];

            snprintf(m, sizeof(m), "msg%04d", i);
            if (write(k, m, 8) != 8)
                good = 0;
        }
        close(k);
        _exit(good ? 0 : 3);
    }
    a = accept(ls, 0, 0);
    check(a >= 0, "blocking accept");
    {
        int total = 0, n;

        while ((n = read(a, buf, sizeof(buf))) > 0)
            total += n;
        check(total == 16000, "bulk transfer 16000 bytes across fork");
    }
    waitpid(pid, &st, 0);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0, "child clean exit");
    close(a);

    c = socket(AF_UNIX, SOCK_STREAM, 0);
    close(ls);
    check(connect(c, &sa, sizeof(sa)) < 0 && errno == ECONNREFUSED, "connect refused after listener closed");
    close(c);
    unlink(sa.sun_path);
    printf("unixtest: %s\n", fails ? "FAILED" : "PASS");
    return fails != 0;
}
