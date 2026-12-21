#include <fcntl.h>
#include <grp.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

clock_t clock(void)
{
    struct timespec ts;

    if (clock_gettime(1, &ts) < 0)
        return (clock_t)-1;
    return (clock_t)(ts.tv_sec * CLOCKS_PER_SEC + ts.tv_nsec / 1000);
}

char *getpass(const char *prompt)
{
    static char buf[128];
    struct termios t, raw;
    int fd = open("/dev/tty", O_RDWR);
    long n;

    if (fd < 0)
        fd = 0;
    write(fd, prompt, strlen(prompt));
    tcgetattr(fd, &t);
    raw = t;
    raw.c_lflag &= ~(unsigned)ECHO;
    tcsetattr(fd, TCSAFLUSH, &raw);
    n = read(fd, buf, sizeof(buf) - 1);
    tcsetattr(fd, TCSAFLUSH, &t);
    write(fd, "\n", 1);
    if (fd > 2)
        close(fd);
    if (n <= 0)
        return 0;
    if (buf[n - 1] == '\n')
        n--;
    buf[n] = 0;
    return buf;
}

int initgroups(const char *user, gid_t gid)
{
    (void)user;
    (void)gid;
    return 0;
}

int getgrouplist(const char *user, gid_t gid, gid_t *groups, int *ngroups)
{
    (void)user;
    if (*ngroups < 1) {
        *ngroups = 1;
        return -1;
    }
    groups[0] = gid;
    *ngroups = 1;
    return 1;
}
