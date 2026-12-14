#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", name);
    if (!ok)
        failures++;
}

static int expect(int fd, const char *want)
{
    char buf[8192];
    size_t len = 0;
    struct pollfd p;
    ssize_t n;

    p.fd = fd;
    p.events = POLLIN;
    while (len < sizeof(buf) - 1 && poll(&p, 1, 3000) > 0) {
        n = read(fd, buf + len, sizeof(buf) - 1 - len);
        if (n <= 0)
            break;
        len += (size_t)n;
        buf[len] = 0;
        if (strstr(buf, want))
            return 1;
    }
    return 0;
}

int main(void)
{
    struct winsize ws = { 30, 100, 0, 0 };
    char name[32];
    int master, slave, status, i;
    char c;
    pid_t pid;

    if (openpty(&master, &slave, name, NULL, &ws) < 0) {
        printf("FAIL: openpty errno %d\n", errno);
        return 1;
    }
    check("openpty", !strncmp(name, "/dev/pts/", 9) && isatty(slave) && isatty(master));

    check("slave write reaches master", write(slave, "hi\n", 3) == 3 && expect(master, "hi\r\n"));
    check("master input echoes", write(master, "abc\177d\r", 6) == 6 && expect(master, "\r\n"));
    check("canonical read", read(slave, name, sizeof(name)) == 4 && !memcmp(name, "abd\n", 4));

    pid = fork();
    if (pid == 0) {
        close(master);
        setsid();
        dup2(slave, 0);
        dup2(slave, 1);
        dup2(slave, 2);
        if (ioctl(slave, TIOCSCTTY, 0) < 0)
            _exit(1);
        close(slave);
        execl("/bin/sh", "sh", (char *)NULL);
        _exit(127);
    }
    close(slave);
    write(master, "echo marker$((40+2))\r", 21);
    check("shell on pty", expect(master, "marker42"));
    write(master, "echo viatty >/dev/tty\r", 22);
    check("/dev/tty is the pty", expect(master, "\r\nviatty"));
    ws.ws_row = 40;
    check("resize", ioctl(master, TIOCSWINSZ, &ws) == 0);
    write(master, "echo alive\r", 11);
    check("shell survives SIGWINCH", expect(master, "\r\nalive"));
    write(master, "sleep 30\r", 9);
    sleep(1);
    write(master, "\003", 1);
    write(master, "echo back\r", 10);
    check("ctrl-c interrupts the job", expect(master, "# back"));
    write(master, "exit\r", 5);
    for (i = 0; i < 200 && read(master, &c, 1) == 1; i++)
        ;
    check("child exits", waitpid(pid, &status, 0) == pid);
    while (read(master, &c, 1) == 1)
        ;
    check("master sees EIO after close", errno == EIO);
    close(master);

    for (i = 0; i < 32; i++) {
        if (openpty(&master, &slave, NULL, NULL, NULL) < 0)
            break;
        close(master);
        if (read(slave, &c, 1) != 0)
            check("hung up slave reads EOF", 0);
        close(slave);
    }
    check("ptys are recycled", i == 32);

    printf("ptytest: %d failure(s)\n", failures);
    return failures != 0;
}
