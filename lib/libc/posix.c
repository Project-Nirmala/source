#include <errno.h>
#include <shadow.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <termios.h>
#include <poll.h>
#include <fcntl.h>
#include <err.h>
#include <sys/ioctl.h>

__attribute__((weak)) size_t strlcpy(char *dst, const char *src, size_t size)
{
    size_t len = strlen(src);

    if (size) {
        size_t n = len >= size ? size - 1 : len;

        memcpy(dst, src, n);
        dst[n] = 0;
    }
    return len;
}

char *strndup(const char *s, size_t n)
{
    size_t len = 0;
    char *p;

    while (len < n && s[len])
        len++;
    p = malloc(len + 1);
    if (!p)
        return NULL;
    memcpy(p, s, len);
    p[len] = 0;
    return p;
}

int isatty(int fd)
{
    struct termios t;

    return tcgetattr(fd, &t) == 0;
}

speed_t cfgetospeed(const struct termios *t)
{
    return t->c_cflag & 0x100F;
}

speed_t cfgetispeed(const struct termios *t)
{
    return t->c_cflag & 0x100F;
}

int cfsetospeed(struct termios *t, speed_t s)
{
    t->c_cflag = (t->c_cflag & ~0x100Fu) | (s & 0x100F);
    return 0;
}

int cfsetispeed(struct termios *t, speed_t s)
{
    /* one speed field for both directions; 0 means "same as output" */
    return s ? cfsetospeed(t, s) : 0;
}

#include <libgen.h>
#include <string.h>

char *basename(char *path)
{
    char *p;
    size_t n;

    if (!path || !*path)
        return ".";
    n = strlen(path);
    while (n > 1 && path[n - 1] == '/')
        path[--n] = 0;
    if (n == 1 && path[0] == '/')
        return path;
    p = strrchr(path, '/');
    return p ? p + 1 : path;
}

char *dirname(char *path)
{
    char *p;
    size_t n;

    if (!path || !*path)
        return ".";
    n = strlen(path);
    while (n > 1 && path[n - 1] == '/')
        path[--n] = 0;
    p = strrchr(path, '/');
    if (!p)
        return ".";
    while (p > path && p[-1] == '/')
        p--;
    if (p == path)
        path[1] = 0;
    else
        *p = 0;
    return path;
}

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>

long long llabs(long long v)
{
    return v < 0 ? -v : v;
}

ssize_t getline(char **line, size_t *n, FILE *f)
{
    size_t len = 0;
    int c;

    if (!*line || !*n) {
        *n = 128;
        *line = malloc(*n);
        if (!*line)
            return -1;
    }
    while ((c = fgetc(f)) != EOF) {
        if (len + 2 > *n) {
            char *p = realloc(*line, *n * 2);

            if (!p)
                return -1;
            *line = p;
            *n *= 2;
        }
        (*line)[len++] = c;
        if (c == '\n')
            break;
    }
    if (!len)
        return -1;
    (*line)[len] = 0;
    return len;
}

FILE *fmemopen(void *buf, size_t size, const char *mode)
{
    int fds[2];
    const char *p = buf;
    size_t done = 0;
    FILE *f;

    if (!buf || !mode || mode[0] != 'r' || strchr(mode, '+')) {
        errno = ENOSYS;
        return 0;
    }
    if (size > 4000) {
        errno = ENOMEM;
        return 0;
    }
    if (pipe(fds) < 0)
        return 0;
    while (done < size) {
        ssize_t n = write(fds[1], p + done, size - done);

        if (n <= 0) {
            close(fds[0]);
            close(fds[1]);
            errno = ENOMEM;
            return 0;
        }
        done += (size_t)n;
    }
    close(fds[1]);
    f = fdopen(fds[0], "r");
    if (!f)
        close(fds[0]);
    return f;
}

unsigned sleep(unsigned sec)
{
    struct timespec req = { .tv_sec = sec }, rem = { 0 };

    if (nanosleep(&req, &rem) == 0)
        return 0;
    /* interrupted: report the unslept time, rounded up */
    return (unsigned)rem.tv_sec + (rem.tv_nsec > 0);
}

int mkfifo(const char *path, mode_t mode)
{
    return mknod(path, (mode & 07777) | S_IFIFO, 0);
}

const char *__atpath(int dirfd, const char *path, char *out, size_t n);

int fchmodat(int dirfd, const char *path, mode_t mode, int flags)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));
    struct stat st;

    if (!p)
        return -1;
    /* a symlink has no mode of its own to change: leave its target alone */
    if ((flags & AT_SYMLINK_NOFOLLOW) && lstat(p, &st) == 0 && S_ISLNK(st.st_mode))
        return 0;
    return chmod(p, mode);
}



static int tty_match(const char *dir, const struct stat *want, char *out, size_t size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;

    if (!d)
        return 0;
    while ((e = readdir(d)) != 0) {
        snprintf(out, size, "%s/%s", dir, e->d_name);
        if (strcmp(e->d_name, "tty") && !stat(out, &st) && S_ISCHR(st.st_mode)
            && st.st_ino == want->st_ino) {
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

char *ttyname(int fd)
{
    static char name[64];
    struct stat st;

    if (!isatty(fd) || fstat(fd, &st) < 0)
        return 0;
    if (tty_match("/dev/pts", &st, name, sizeof(name)) || tty_match("/dev", &st, name, sizeof(name)))
        return name;
    return 0;
}

#include <stdio.h>
#include <string.h>

static int field(char **p, char **out)
{
    char *c = strchr(*p, ':');

    *out = *p;
    if (!c)
        return 0;
    *c = 0;
    *p = c + 1;
    return 1;
}

static struct passwd *pwscan(const char *name, int id)
{
    static struct passwd pw;
    static char pwhash[160];
    static char line[512];
    FILE *f = fopen("/etc/passwd", "r");
    char *p, *n, *salt, *hash, *u, *g, *dir, *sh;

    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        p = line;
        if (!field(&p, &n) || !field(&p, &salt) || !field(&p, &hash) ||
            !field(&p, &u) || !field(&p, &g) || !field(&p, &dir))
            continue;
        sh = p;
        if ((name && !strcmp(n, name)) || (!name && atoi(u) == id)) {
            fclose(f);
            pw.pw_name = n;
            pw.pw_uid = atoi(u);
            pw.pw_gid = atoi(g);
            pw.pw_dir = dir;
            pw.pw_shell = sh;
            pw.pw_gecos = "";    /* /etc/passwd has no such field */
            if (!strcmp(salt, "x"))
                snprintf(pwhash, sizeof(pwhash), "x");    /* the hash is in /etc/shadow */
            else
                snprintf(pwhash, sizeof(pwhash), "%s$%s", salt, hash);
            pw.pw_passwd = pwhash;
            return &pw;
        }
    }
    fclose(f);
    return 0;
}

struct passwd *getpwnam(const char *name)
{
    return pwscan(name, 0);
}

struct passwd *getpwuid(uid_t uid)
{
    return pwscan(0, (int)uid);
}

/* Copy a static entry into the caller's buffer. Not thread safe: the lookup itself is shared. */
static int pwcopy(const struct passwd *src, struct passwd *dst, char *buf, size_t len,
                  struct passwd **result)
{
    const char *in[5];
    char **out[5];
    size_t n;
    int i;

    *result = 0;
    if (!src)
        return 0;
    *dst = *src;
    in[0] = src->pw_name;   out[0] = &dst->pw_name;
    in[1] = src->pw_dir;    out[1] = &dst->pw_dir;
    in[2] = src->pw_shell;  out[2] = &dst->pw_shell;
    in[3] = src->pw_passwd; out[3] = &dst->pw_passwd;
    in[4] = src->pw_gecos;  out[4] = &dst->pw_gecos;
    for (i = 0; i < 5; i++) {
        n = strlen(in[i]) + 1;
        if (n > len)
            return ERANGE;
        memcpy(buf, in[i], n);
        *out[i] = buf;
        buf += n;
        len -= n;
    }
    *result = dst;
    return 0;
}

int getpwnam_r(const char *name, struct passwd *pwd, char *buf, size_t len, struct passwd **result)
{
    return pwcopy(getpwnam(name), pwd, buf, len, result);
}

int getpwuid_r(uid_t uid, struct passwd *pwd, char *buf, size_t len, struct passwd **result)
{
    return pwcopy(getpwuid(uid), pwd, buf, len, result);
}

/* /etc/shadow is "name:salt:hash", readable by root only. */
struct spwd *getspnam(const char *name)
{
    static struct spwd sp;
    static char line[256], value[160];
    FILE *f = fopen("/etc/shadow", "r");
    char *p, *n, *salt;

    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        p = line;
        if (!field(&p, &n) || !field(&p, &salt) || strcmp(n, name))
            continue;
        fclose(f);
        snprintf(value, sizeof(value), "%s$%s", salt, p);
        sp.sp_namp = n;
        sp.sp_pwdp = value;
        return &sp;
    }
    fclose(f);
    return 0;
}

static struct group *grscan(const char *name, int id)
{
    static struct group gr;
    static char line[512];
    static char *mem[32];
    FILE *f = fopen("/etc/group", "r");
    char *p, *n, *pw, *g;

    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        p = line;
        if (!field(&p, &n) || !field(&p, &pw))
            continue;
        g = p;
        p = strchr(g, ':');
        if (p)
            *p++ = 0;
        if ((name && !strcmp(n, name)) || (!name && atoi(g) == id)) {
            fclose(f);
            gr.gr_name = n;
            gr.gr_passwd = pw;
            gr.gr_gid = atoi(g);
            {
                int i = 0;

                while (p && *p && i < 31) {
                    mem[i++] = p;
                    p = strchr(p, ',');
                    if (p)
                        *p++ = 0;
                }
                mem[i] = 0;
            }
            gr.gr_mem = mem;
            return &gr;
        }
    }
    fclose(f);
    return 0;
}

struct group *getgrnam(const char *name)
{
    return grscan(name, 0);
}

struct group *getgrgid(gid_t gid)
{
    return grscan(0, (int)gid);
}

const char *__atpath(int dirfd, const char *path, char *out, size_t n);

int symlinkat(const char *target, int dirfd, const char *path)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    return p ? symlink(target, p) : -1;
}

int linkat(int fd1, const char *p1, int fd2, const char *p2, int flags)
{
    char a[1024], b[1024];
    const char *from = __atpath(fd1, p1, a, sizeof(a));
    const char *to = __atpath(fd2, p2, b, sizeof(b));

    (void)flags;
    return from && to ? link(from, to) : -1;
}

int getpagesize(void)
{
    return 4096;
}

int settimeofday(const struct timeval *tv, const void *tz)
{
    struct timespec ts;

    (void)tz;
    if (!tv)
        return 0;
    ts.tv_sec = tv->tv_sec;
    ts.tv_nsec = tv->tv_usec * 1000;
    return clock_settime(CLOCK_REALTIME, &ts);
}

int adjtime(const struct timeval *delta, struct timeval *old)
{
    (void)delta;
    (void)old;
    errno = ENOSYS;
    return -1;
}

int posix_madvise(void *addr, size_t len, int advice)
{
    (void)addr;
    (void)len;
    (void)advice;
    return 0;
}
