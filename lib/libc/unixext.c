#include <limits.h>
#include <stdlib.h>
#include <fcntl.h>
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

static int group_list(const char *user, gid_t gid, gid_t *list, int max)
{
    FILE *f = fopen("/etc/group", "r");
    char line[512];
    int n = 0;

    if (max > 0)
        list[n] = gid;
    n++;
    while (f && fgets(line, sizeof(line), f)) {
        char *save = 0, *ms = 0, *id, *members, *m;
        char *colon = strchr(line, ':');

        if (!colon || !(colon = strchr(colon + 1, ':')))
            continue;
        id = colon + 1;
        members = strchr(id, ':');
        if (!members)
            continue;
        *members++ = 0;
        for (m = strtok_r(members, ",\n", &ms); m; m = strtok_r(0, ",\n", &ms)) {
            gid_t g = (gid_t)strtoul(id, &save, 10);

            if (strcmp(m, user) || g == gid)
                continue;
            if (n < max)
                list[n] = g;
            n++;
            break;
        }
    }
    if (f)
        fclose(f);
    return n;
}

int initgroups(const char *user, gid_t gid)
{
    gid_t list[NGROUPS_MAX];
    int n = group_list(user, gid, list, NGROUPS_MAX);

    return setgroups((size_t)(n < NGROUPS_MAX ? n : NGROUPS_MAX), list);
}

int getgrouplist(const char *user, gid_t gid, gid_t *groups, int *ngroups)
{
    int max = *ngroups;
    int n = group_list(user, gid, groups, max);

    *ngroups = n;
    return n <= max ? n : -1;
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
