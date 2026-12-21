/* TCP server smoke test, shaped like an SSH daemon: select, accept, fork. */
#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>

static void reap(int sig)
{
    (void)sig;
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

static void serve(int c)
{
    char buf[4096];
    ssize_t n;

    if (write(c, "hello\n", 6) != 6)
        _exit(1);
    while ((n = read(c, buf, sizeof(buf))) > 0) {
        ssize_t off = 0, w;

        while (off < n) {
            if ((w = write(c, buf + off, (size_t)(n - off))) <= 0)
                _exit(1);
            off += w;
        }
    }
    _exit(0);
}

int main(int argc, char **argv)
{
    struct addrinfo hints, *ai;
    int s, on = 1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_flags = AI_PASSIVE;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(NULL, argc > 1 ? argv[1] : "2222", &hints, &ai))
        return 1;
    s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (s < 0 || bind(s, ai->ai_addr, ai->ai_addrlen) < 0 || listen(s, 8) < 0) {
        perror("listen_test");
        return 1;
    }
    signal(SIGCHLD, reap);
    printf("listen_test: ready\n");
    fflush(stdout);
    for (;;) {
        struct sockaddr_storage peer;
        socklen_t len = sizeof(peer);
        fd_set rd;
        int c;

        FD_ZERO(&rd);
        FD_SET(s, &rd);
        if (select(s + 1, &rd, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            return 1;
        }
        c = accept(s, (struct sockaddr *)&peer, &len);
        if (c < 0)
            continue;
        if (fork() == 0) {
            close(s);
            serve(c);
        }
        close(c);
    }
}
