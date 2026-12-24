#include <fcntl.h>
#include <errno.h>
#include <grp.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <wctype.h>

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

static int (*const classes[])(wint_t) = {
    iswalnum, iswalpha, iswdigit, iswlower, iswprint, iswpunct, iswspace, iswupper
};

wctype_t wctype(const char *name)
{
    static const char *const names[] = {
        "alnum", "alpha", "digit", "lower", "print", "punct", "space", "upper"
    };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!strcmp(name, names[i]))
            return (wctype_t)(i + 1);
    return 0;
}

int iswctype(wint_t c, wctype_t type)
{
    if (!type || type > sizeof(classes) / sizeof(classes[0]))
        return 0;
    return classes[type - 1](c);
}

wint_t btowc(int c)
{
    return c >= 0 && c < 0x80 ? (wint_t)c : WEOF;
}

/* The kernel keeps one uid and one gid, so real, effective and saved cannot differ. */
int setresuid(uid_t r, uid_t e, uid_t s)
{
    uid_t cur = getuid();
    uid_t want = e != (uid_t)-1 ? e : cur;

    if ((r != (uid_t)-1 ? r : cur) != want || (s != (uid_t)-1 ? s : cur) != want) {
        errno = EPERM;
        return -1;
    }
    return setuid(want);
}

int setresgid(gid_t r, gid_t e, gid_t s)
{
    gid_t cur = getgid();
    gid_t want = e != (gid_t)-1 ? e : cur;

    if ((r != (gid_t)-1 ? r : cur) != want || (s != (gid_t)-1 ? s : cur) != want) {
        errno = EPERM;
        return -1;
    }
    return setgid(want);
}
