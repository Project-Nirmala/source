#include <sys/random.h>
#include <stdint.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <dirent.h>
#include <getopt.h>
#include <locale.h>
#include <langinfo.h>
#include <sys/select.h>
#include <sys/file.h>
#include <wctype.h>

__attribute__((weak)) unsigned long long strtoull(const char *s, char **end, int base)
{
    return strtoul(s, end, base);
}

__attribute__((weak)) size_t strlcat(char *dst, const char *src, size_t size)
{
    size_t dl = strnlen(dst, size), sl = strlen(src);

    if (dl == size)
        return size + sl;
    if (sl < size - dl) {
        memcpy(dst + dl, src, sl + 1);
    } else {
        memcpy(dst + dl, src, size - dl - 1);
        dst[size - 1] = 0;
    }
    return dl + sl;
}

__attribute__((weak)) size_t strnlen(const char *s, size_t max)
{
    size_t n = 0;

    while (n < max && s[n])
        n++;
    return n;
}

__attribute__((weak)) char *strsep(char **sp, const char *delim)
{
    char *s = *sp, *p;

    if (!s)
        return NULL;
    p = s + strcspn(s, delim);
    if (*p) {
        *p = 0;
        *sp = p + 1;
    } else {
        *sp = NULL;
    }
    return s;
}

__attribute__((weak)) int fseeko(FILE *f, off_t off, int whence)
{
    return fseek(f, (long)off, whence);
}

__attribute__((weak)) off_t ftello(FILE *f)
{
    return (off_t)ftell(f);
}

__attribute__((weak)) FILE *tmpfile(void)
{
    char path[] = "/tmp/tmpf.XXXXXX";
    int fd = mkstemp(path);
    FILE *f;

    if (fd < 0)
        return NULL;
    unlink(path);
    f = fdopen(fd, "w+");
    if (!f)
        close(fd);
    return f;
}

__attribute__((weak)) int vasprintf(char **out, const char *fmt, va_list ap)
{
    va_list cp;
    int n;
    char *p;

    va_copy(cp, ap);
    n = vsnprintf(NULL, 0, fmt, cp);
    va_end(cp);
    if (n < 0)
        return -1;
    p = malloc((size_t)n + 1);
    if (!p) {
        errno = ENOMEM;
        return -1;
    }
    vsnprintf(p, (size_t)n + 1, fmt, ap);
    *out = p;
    return n;
}

__attribute__((weak)) int asprintf(char **out, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vasprintf(out, fmt, ap);
    va_end(ap);
    return n;
}

__attribute__((weak)) ssize_t getdelim(char **line, size_t *n, int delim, FILE *f)
{
    size_t len = 0;
    int c;

    if (!line || !n) {
        errno = EINVAL;
        return -1;
    }
    if (!*line || !*n) {
        *n = 128;
        *line = malloc(*n);
        if (!*line) {
            errno = ENOMEM;
            return -1;
        }
    }
    while ((c = fgetc(f)) != EOF) {
        if (len + 2 > *n) {
            size_t nn = *n * 2;
            char *p = realloc(*line, nn);

            if (!p) {
                errno = ENOMEM;
                return -1;
            }
            *line = p;
            *n = nn;
        }
        (*line)[len++] = (char)c;
        if (c == delim)
            break;
    }
    if (len == 0)
        return -1;
    (*line)[len] = 0;
    return (ssize_t)len;
}

__attribute__((weak)) char *setlocale(int category, const char *locale)
{
    (void)category;
    if (!locale || !*locale || !strcmp(locale, "C") || !strcmp(locale, "POSIX"))
        return "C";
    return NULL;
}

__attribute__((weak)) char *nl_langinfo(nl_item item)
{
    switch (item) {
    case CODESET:
        return "US-ASCII";
    case RADIXCHAR:
        return ".";
    case ABMON_1:
        return "Jan";
    case ABMON_2:
        return "Feb";
    case ABMON_3:
        return "Mar";
    case ABMON_4:
        return "Apr";
    case ABMON_5:
        return "May";
    case ABMON_6:
        return "Jun";
    case ABMON_7:
        return "Jul";
    case ABMON_8:
        return "Aug";
    case ABMON_9:
        return "Sep";
    case ABMON_10:
        return "Oct";
    case ABMON_11:
        return "Nov";
    case ABMON_12:
        return "Dec";
    default:
        return "";
    }
}

#include <sys/syscall.h>
long __syscall6(long n, long a, long b, long c, long d, long e, long f);

static int select_masked(int nfds, fd_set *rd, fd_set *wr, fd_set *ex,
                         int timeout, const sigset_t *mask)
{
    struct pollfd *p;
    int i, n = 0, r, ready = 0;

    if (nfds < 0 || nfds > FD_SETSIZE) {
        errno = EINVAL;
        return -1;
    }
    p = calloc((size_t)nfds + 1, sizeof(*p));
    if (!p) {
        errno = ENOMEM;
        return -1;
    }
    for (i = 0; i < nfds; i++) {
        short ev = 0;

        if (rd && FD_ISSET(i, rd))
            ev |= POLLIN;
        if (wr && FD_ISSET(i, wr))
            ev |= POLLOUT;
        if (ev) {
            p[n].fd = i;
            p[n].events = ev;
            n++;
        }
    }
    if (mask) {
        r = (int)__syscall6(SYS_ppoll, (long)p, n, timeout, (long)mask, 0, 0);
        if (r < 0) {
            errno = -r;
            r = -1;
        }
    } else {
        r = poll(p, (nfds_t)n, timeout);
    }
    if (r < 0) {
        free(p);
        return -1;
    }
    if (rd)
        FD_ZERO(rd);
    if (wr)
        FD_ZERO(wr);
    if (ex)
        FD_ZERO(ex);
    for (i = 0; i < n; i++) {
        if (rd && (p[i].revents & (POLLIN | POLLHUP | POLLERR))) {
            FD_SET(p[i].fd, rd);
            ready++;
        }
        if (wr && (p[i].revents & POLLOUT)) {
            FD_SET(p[i].fd, wr);
            ready++;
        }
    }
    free(p);
    return ready;
}

__attribute__((weak)) int select(int nfds, fd_set *rd, fd_set *wr, fd_set *ex, struct timeval *tv)
{
    int timeout = tv ? (int)(tv->tv_sec * 1000 + (tv->tv_usec + 999) / 1000) : -1;

    return select_masked(nfds, rd, wr, ex, timeout, 0);
}

__attribute__((weak)) int lockf(int fd, int cmd, off_t len)
{
    (void)len;
    switch (cmd) {
    case F_ULOCK:
        return flock(fd, LOCK_UN);
    case F_LOCK:
        return flock(fd, LOCK_EX);
    case F_TLOCK:
        return flock(fd, LOCK_EX | LOCK_NB);
    case F_TEST:
        return 0;
    }
    errno = EINVAL;
    return -1;
}

__attribute__((weak)) int alphasort(const struct dirent **a, const struct dirent **b)
{
    return strcmp((*a)->d_name, (*b)->d_name);
}

__attribute__((weak)) int scandir(const char *path, struct dirent ***list, int (*sel)(const struct dirent *),
            int (*cmp)(const struct dirent **, const struct dirent **))
{
    DIR *d = opendir(path);
    struct dirent *e, **v = NULL, **nv;
    size_t n = 0, cap = 0;

    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        struct dirent *c;

        if (sel && !sel(e))
            continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 16;
            nv = realloc(v, cap * sizeof(*v));
            if (!nv)
                goto fail;
            v = nv;
        }
        c = malloc(sizeof(*c));
        if (!c)
            goto fail;
        memcpy(c, e, sizeof(*c));
        v[n++] = c;
    }
    closedir(d);
    if (cmp && n > 1)
        qsort(v, n, sizeof(*v), (int (*)(const void *, const void *))cmp);
    *list = v;
    return (int)n;
fail:
    while (n)
        free(v[--n]);
    free(v);
    closedir(d);
    errno = ENOMEM;
    return -1;
}

static const struct option *lo_find(const struct option *lo, const char *name, size_t nl, int *idx, int *amb)
{
    const struct option *hit = NULL;
    int i;

    *amb = 0;
    for (i = 0; lo && lo[i].name; i++) {
        if (strncmp(lo[i].name, name, nl))
            continue;
        if (strlen(lo[i].name) == nl) {
            *idx = i;
            return &lo[i];
        }
        if (hit)
            *amb = 1;
        else {
            hit = &lo[i];
            *idx = i;
        }
    }
    return hit;
}

static int opt_takes_arg(const char *sh, char c)
{
    const char *p = strchr(sh, c);

    return p && c != ':' && p[1] == ':' && p[2] != ':';
}

static void permute(int argc, char *const argv[], const char *sh, const struct option *lo)
{
    char **v = (char **)argv, **opts, **non;
    int i, no = 0, nn = 0, k = 1, stop = argc;

    opts = malloc((size_t)argc * sizeof(*opts));
    non = malloc((size_t)argc * sizeof(*non));
    if (!opts || !non) {
        free(opts);
        free(non);
        return;
    }
    for (i = 1; i < argc; i++) {
        char *a = v[i];

        if (a[0] != '-' || !a[1]) {
            non[nn++] = a;
            continue;
        }
        if (a[1] == '-' && !a[2]) {
            stop = i;
            break;
        }
        opts[no++] = a;
        if (a[1] == '-') {
            const char *eq = strchr(a + 2, '=');
            int idx, amb;
            const struct option *o = lo_find(lo, a + 2, eq ? (size_t)(eq - a - 2) : strlen(a + 2), &idx, &amb);

            if (o && o->has_arg == required_argument && !eq && i + 1 < argc)
                opts[no++] = v[++i];
        } else {
            int j;

            for (j = 1; a[j]; j++)
                if (opt_takes_arg(sh, a[j])) {
                    if (!a[j + 1] && i + 1 < argc)
                        opts[no++] = v[++i];
                    break;
                }
        }
    }
    for (i = 0; i < no; i++)
        v[k++] = opts[i];
    if (stop < argc) {
        char *dd = v[stop], **rest = &v[stop + 1];
        int nr = argc - stop - 1;

        memmove(opts, rest, (size_t)nr * sizeof(*opts));
        v[k++] = dd;
        for (i = 0; i < nn; i++)
            v[k++] = non[i];
        for (i = 0; i < nr; i++)
            v[k++] = opts[i];
    } else {
        for (i = 0; i < nn; i++)
            v[k++] = non[i];
    }
    free(opts);
    free(non);
}

int optreset;

static int getopt_core(int argc, char *const argv[], const char *shortopts,
                       const struct option *lo, int *li, int only)
{
    static int pos = 1;
    static char *const *last_argv;
    const char *sh = shortopts, *p, *a;
    int colon, noperm = 0, c;

    while (*sh == '+' || *sh == '-') {
        if (*sh == '+')
            noperm = 1;
        sh++;
    }
    colon = *sh == ':';
    if (optind == 0 || optreset || last_argv != argv) {
        if (optind == 0)
            optind = 1;
        optreset = 0;
        pos = 1;
        last_argv = argv;
        if (!noperm && !getenv("POSIXLY_CORRECT"))
            permute(argc, argv, sh, lo);
    }
    optarg = NULL;
    if (optind >= argc)
        return -1;
    a = argv[optind];
    if (pos == 1) {
        if (a[0] != '-' || !a[1])
            return -1;
        if (a[1] == '-' && !a[2]) {
            optind++;
            return -1;
        }
    }
    if (pos == 1 && (a[1] == '-' || (only && lo))) {
        const char *name = a + (a[1] == '-' ? 2 : 1), *eq = strchr(name, '=');
        size_t nl = eq ? (size_t)(eq - name) : strlen(name);
        int idx = 0, amb;
        const struct option *o = lo_find(lo, name, nl, &idx, &amb);

        if (!o && a[1] != '-' && strchr(sh, a[1]))
            goto shortopt;
        optind++;
        if (!o || amb) {
            if (opterr)
                fprintf(stderr, "%s: %s option '%s'\n", argv[0], amb ? "ambiguous" : "unrecognized", a);
            optopt = 0;
            return '?';
        }
        if (o->has_arg == no_argument && eq) {
            if (opterr)
                fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n", argv[0], o->name);
            optopt = o->val;
            return '?';
        }
        if (o->has_arg == required_argument && !eq) {
            if (optind >= argc) {
                if (opterr && !colon)
                    fprintf(stderr, "%s: option '--%s' requires an argument\n", argv[0], o->name);
                optopt = o->val;
                return colon ? ':' : '?';
            }
            optarg = argv[optind++];
        } else if (eq && o->has_arg != no_argument) {
            optarg = (char *)eq + 1;
        }
        if (li)
            *li = idx;
        if (o->flag) {
            *o->flag = o->val;
            return 0;
        }
        return o->val;
    }
shortopt:
    c = a[pos];
    p = strchr(sh, c);
    if (!p || c == ':') {
        optopt = c;
        if (!a[++pos]) {
            optind++;
            pos = 1;
        }
        if (opterr && !colon)
            fprintf(stderr, "%s: invalid option -- '%c'\n", argv[0], c);
        return '?';
    }
    if (p[1] == ':') {
        if (a[pos + 1]) {
            optarg = (char *)&a[pos + 1];
        } else if (p[2] == ':') {
            optarg = NULL;
        } else if (optind + 1 < argc) {
            optarg = argv[++optind];
        } else {
            optopt = c;
            optind++;
            pos = 1;
            if (opterr && !colon)
                fprintf(stderr, "%s: option requires an argument -- '%c'\n", argv[0], c);
            return colon ? ':' : '?';
        }
        optind++;
        pos = 1;
        return c;
    }
    if (!a[++pos]) {
        optind++;
        pos = 1;
    }
    return c;
}

__attribute__((weak)) int getopt_long(int argc, char *const argv[], const char *shortopts,
                const struct option *longopts, int *longindex)
{
    return getopt_core(argc, argv, shortopts, longopts, longindex, 0);
}

__attribute__((weak)) int getopt_long_only(int argc, char *const argv[], const char *shortopts,
                     const struct option *longopts, int *longindex)
{
    return getopt_core(argc, argv, shortopts, longopts, longindex, 1);
}

#include <wctype.h>
#include <fenv.h>

__attribute__((weak)) int mblen(const char *s, size_t n)
{
    if (!s)
        return 0;
    if (!n)
        return -1;
    return *s ? 1 : 0;
}

__attribute__((weak)) int mbtowc(wchar_t *wc, const char *s, size_t n)
{
    if (!s)
        return 0;
    if (!n)
        return -1;
    if (wc)
        *wc = (unsigned char)*s;
    return *s ? 1 : 0;
}

__attribute__((weak)) int wctomb(char *s, wchar_t wc)
{
    if (!s)
        return 0;
    *s = (char)wc;
    return 1;
}

__attribute__((weak)) int iswalpha(wint_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
__attribute__((weak)) int iswdigit(wint_t c) { return c >= '0' && c <= '9'; }
__attribute__((weak)) int iswalnum(wint_t c) { return iswalpha(c) || iswdigit(c); }
__attribute__((weak)) int iswspace(wint_t c) { return c == ' ' || (c >= 9 && c <= 13); }
__attribute__((weak)) int iswupper(wint_t c) { return c >= 'A' && c <= 'Z'; }
__attribute__((weak)) int iswlower(wint_t c) { return c >= 'a' && c <= 'z'; }
__attribute__((weak)) int iswprint(wint_t c) { return c >= 32 && c < 127; }
__attribute__((weak)) int iswpunct(wint_t c) { return iswprint(c) && !iswalnum(c) && c != ' '; }
__attribute__((weak)) wint_t towupper(wint_t c) { return iswlower(c) ? c - 32 : c; }
__attribute__((weak)) wint_t towlower(wint_t c) { return iswupper(c) ? c + 32 : c; }

void __fnclex(void);
unsigned short __fnstsw(void);
unsigned int __stmxcsr(void);
void __ldmxcsr(unsigned int m);

__attribute__((weak)) int feclearexcept(int excepts)
{
    unsigned int m;

    __fnclex();
    m = __stmxcsr();
    m &= ~(unsigned int)(excepts & FE_ALL_EXCEPT);
    __ldmxcsr(m);
    return 0;
}

__attribute__((weak)) int fetestexcept(int excepts)
{
    unsigned int m;
    unsigned short sw;

    sw = __fnstsw();
    m = __stmxcsr();
    return (int)((m | sw) & (unsigned int)(excepts & FE_ALL_EXCEPT));
}

__attribute__((weak)) int feraiseexcept(int excepts)
{
    unsigned int m;

    m = __stmxcsr();
    m |= (unsigned int)(excepts & FE_ALL_EXCEPT);
    __ldmxcsr(m);
    return 0;
}

#include <err.h>
#include <sys/mman.h>
#include <limits.h>

const char *__argv0;
char *__progname = "?";
static const char *progname_set;

__attribute__((weak)) const char *getprogname(void)
{
    const char *p, *b;

    if (progname_set)
        return progname_set;
    if (!__argv0)
        return "?";
    b = __argv0;
    for (p = __argv0; *p; p++)
        if (*p == '/')
            b = p + 1;
    return b;
}

void __init_progname(void)
{
    char *p, *b;

    if (!__argv0)
        return;
    for (p = b = (char *)__argv0; *p; p++)
        if (*p == '/')
            b = p + 1;
    __progname = b;
}

__attribute__((weak)) void setprogname(const char *name)
{
    progname_set = name;
    __progname = (char *)name;
}

__attribute__((weak)) void *reallocarray(void *p, size_t n, size_t size)
{
    if (size && n > (size_t)-1 / size) {
        errno = ENOMEM;
        return NULL;
    }
    return realloc(p, n * size);
}

__attribute__((weak)) void *recallocarray(void *p, size_t oldn, size_t newn, size_t size)
{
    void *q;

    if (size && newn > (size_t)-1 / size) {
        errno = ENOMEM;
        return NULL;
    }
    q = realloc(p, newn * size);
    if (q && newn > oldn)
        memset((char *)q + oldn * size, 0, (newn - oldn) * size);
    return q;
}

__attribute__((weak)) long long strtonum(const char *s, long long min, long long max, const char **errstr)
{
    char *end;
    long long v;
    int saved = errno;

    if (min > max) {
        if (errstr)
            *errstr = "invalid";
        errno = EINVAL;
        return 0;
    }
    errno = 0;
    v = strtoll(s, &end, 10);
    if (end == s || *end) {
        if (errstr)
            *errstr = "invalid";
        errno = EINVAL;
        return 0;
    }
    if (errno == ERANGE || v < min || v > max) {
        if (errstr)
            *errstr = v < min || (errno == ERANGE && v < 0) ? "too small" : "too large";
        errno = ERANGE;
        return 0;
    }
    if (errstr)
        *errstr = NULL;
    errno = saved;
    return v;
}

__attribute__((weak)) char *fgetln(FILE *f, size_t *len)
{
    static char *buf;
    static size_t cap;
    ssize_t n = getline(&buf, &cap, f);

    if (n < 0) {
        *len = 0;
        return NULL;
    }
    *len = (size_t)n;
    return buf;
}

__attribute__((weak)) int madvise(void *addr, size_t len, int advice)
{
    (void)addr;
    (void)len;
    (void)advice;
    return 0;
}

__attribute__((weak)) int msync(void *addr, size_t len, int flags)
{
    (void)addr;
    (void)len;
    (void)flags;
    return 0;
}

#include <time.h>

__attribute__((weak)) char *asctime(const struct tm *tm)
{
    static char buf[32];

    strftime(buf, sizeof(buf), "%a %b %e %H:%M:%S %Y\n", tm);
    return buf;
}

__attribute__((weak)) char *ctime(const time_t *t)
{
    struct tm *tm = localtime(t);

    return tm ? asctime(tm) : NULL;
}

#include <sys/statfs.h>
#include <sys/statvfs.h>

__attribute__((weak)) int statvfs(const char *path, struct statvfs *buf)
{
    struct statfs sf;

    if (statfs(path, &sf) < 0)
        return -1;
    buf->f_bsize = sf.f_bsize;
    buf->f_frsize = sf.f_frsize ? (unsigned long)sf.f_frsize : sf.f_bsize;
    buf->f_blocks = sf.f_blocks;
    buf->f_bfree = sf.f_bfree;
    buf->f_bavail = sf.f_bavail;
    buf->f_files = sf.f_files;
    buf->f_ffree = sf.f_ffree;
    buf->f_favail = sf.f_ffree;
    buf->f_fsid = (unsigned long)sf.f_fsid[0];
    buf->f_flag = (unsigned long)sf.f_flags;
    buf->f_namemax = sf.f_namelen > 0 ? (unsigned long)sf.f_namelen : 255;
    return 0;
}

#include <arpa/inet.h>

__attribute__((weak)) int inet_aton(const char *cp, struct in_addr *addr)
{
    unsigned long parts[4];
    int n = 0;
    uint32_t v;
    char *end;

    for (;;) {
        if (*cp < '0' || *cp > '9')
            return 0;
        parts[n++] = strtoul(cp, &end, 0);
        cp = end;
        if (*cp == '.') {
            if (n == 4)
                return 0;
            cp++;
            continue;
        }
        break;
    }
    if (*cp && !(*cp == ' ' || (*cp >= '\t' && *cp <= '\r')))
        return 0;
    switch (n) {
    case 1:
        v = (uint32_t)parts[0];
        break;
    case 2:
        if (parts[0] > 255 || parts[1] > 0xffffff)
            return 0;
        v = (uint32_t)(parts[0] << 24 | parts[1]);
        break;
    case 3:
        if (parts[0] > 255 || parts[1] > 255 || parts[2] > 0xffff)
            return 0;
        v = (uint32_t)(parts[0] << 24 | parts[1] << 16 | parts[2]);
        break;
    default:
        if (parts[0] > 255 || parts[1] > 255 || parts[2] > 255 || parts[3] > 255)
            return 0;
        v = (uint32_t)(parts[0] << 24 | parts[1] << 16 | parts[2] << 8 | parts[3]);
        break;
    }
    if (addr)
        addr->s_addr = htonl(v);
    return 1;
}

__attribute__((weak)) in_addr_t inet_addr(const char *cp)
{
    struct in_addr a;

    return inet_aton(cp, &a) ? a.s_addr : (in_addr_t)-1;
}

__attribute__((weak)) char *inet_ntoa(struct in_addr in)
{
    static char buf[INET_ADDRSTRLEN];
    unsigned char *b = (unsigned char *)&in.s_addr;

    snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return buf;
}

__attribute__((weak)) int inet_pton(int af, const char *src, void *dst)
{
    struct in_addr a;
    int dots = 0;
    const char *p;

    if (af == AF_INET6) {
        unsigned short w[8];
        int n = 0, gap = -1, i;
        const char *q = src;

        if (*q == ':' && q[1] != ':')
            return 0;
        memset(w, 0, sizeof(w));
        while (*q) {
            unsigned v = 0, d = 0;

            if (*q == ':') {
                if (q[1] == ':') {
                    if (gap >= 0)
                        return 0;
                    gap = n;
                    q += 2;
                    if (!*q)
                        break;
                    continue;
                }
                return 0;
            }
            while ((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'f') || (*q >= 'A' && *q <= 'F')) {
                v = v << 4 | (unsigned)(*q <= '9' ? *q - '0' : (*q | 32) - 'a' + 10);
                q++;
                d++;
                if (d > 4)
                    return 0;
            }
            if (!d || n >= 8)
                return 0;
            w[n++] = (unsigned short)v;
            if (*q == ':') {
                if (q[1] != ':') {
                    q++;
                    if (!*q)
                        return 0;
                }
            } else if (*q) {
                return 0;
            }
        }
        if (gap < 0 && n != 8)
            return 0;
        if (gap >= 0 && n >= 8)
            return 0;
        if (gap >= 0) {
            for (i = n - 1; i >= gap; i--)
                w[8 - (n - i)] = w[i];
            for (i = gap; i < 8 - (n - gap); i++)
                w[i] = 0;
        }
        for (i = 0; i < 8; i++) {
            ((unsigned char *)dst)[i * 2] = (unsigned char)(w[i] >> 8);
            ((unsigned char *)dst)[i * 2 + 1] = (unsigned char)w[i];
        }
        return 1;
    }
    if (af != AF_INET) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    for (p = src; *p; p++) {
        if (*p == '.')
            dots++;
        else if (*p < '0' || *p > '9')
            return 0;
    }
    if (dots != 3 || !inet_aton(src, &a))
        return 0;
    memcpy(dst, &a, sizeof(a));
    return 1;
}

__attribute__((weak)) const char *inet_ntop(int af, const void *src, char *dst, socklen_t size)
{
    const unsigned char *b = src;
    int n;

    if (af != AF_INET) {
        errno = EAFNOSUPPORT;
        return NULL;
    }
    n = snprintf(dst, size, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    if (n < 0 || (socklen_t)n >= size) {
        errno = ENOSPC;
        return NULL;
    }
    return dst;
}

#include <netdb.h>

int h_errno;

__attribute__((weak)) struct hostent *gethostbyname(const char *name)
{
    static struct hostent he;
    static char *aliases[1];
    static char *addrs[2];
    static unsigned ip;
    static char hname[256];
    struct in_addr a;

    if (inet_aton(name, &a)) {
        ip = a.s_addr;
    } else {
        unsigned r;

        if (resolve(name, &r) < 0) {
            h_errno = HOST_NOT_FOUND;
            return NULL;
        }
        ip = htonl(r);
    }
    strncpy(hname, name, sizeof(hname) - 1);
    hname[sizeof(hname) - 1] = 0;
    aliases[0] = NULL;
    addrs[0] = (char *)&ip;
    addrs[1] = NULL;
    he.h_name = hname;
    he.h_aliases = aliases;
    he.h_addrtype = AF_INET;
    he.h_length = 4;
    he.h_addr_list = addrs;
    return &he;
}

__attribute__((weak)) struct hostent *gethostbyaddr(const void *addr, socklen_t len, int type)
{
    (void)addr;
    (void)len;
    (void)type;
    h_errno = HOST_NOT_FOUND;
    return NULL;
}

static const struct {
    const char *name;
    int         port;
    const char *proto;
} services[] = {
    { "ftp", 21, "tcp" }, { "ssh", 22, "tcp" }, { "telnet", 23, "tcp" }, { "smtp", 25, "tcp" },
    { "domain", 53, "udp" }, { "domain", 53, "tcp" }, { "http", 80, "tcp" }, { "pop3", 110, "tcp" },
    { "ntp", 123, "udp" }, { "imap", 143, "tcp" }, { "https", 443, "tcp" },
};

__attribute__((weak)) struct servent *getservbyname(const char *name, const char *proto)
{
    static struct servent se;
    static char *aliases[1];
    unsigned i;

    for (i = 0; i < sizeof(services) / sizeof(*services); i++) {
        if (strcmp(services[i].name, name))
            continue;
        if (proto && strcmp(services[i].proto, proto))
            continue;
        se.s_name = (char *)services[i].name;
        se.s_aliases = aliases;
        se.s_port = (int)htons((unsigned short)services[i].port);
        se.s_proto = (char *)services[i].proto;
        return &se;
    }
    return NULL;
}

__attribute__((weak)) struct servent *getservbyport(int port, const char *proto)
{
    unsigned i;

    for (i = 0; i < sizeof(services) / sizeof(*services); i++)
        if ((int)htons((unsigned short)services[i].port) == port)
            return getservbyname(services[i].name, proto ? proto : services[i].proto);
    return NULL;
}

__attribute__((weak)) struct protoent *getprotobyname(const char *name)
{
    static struct protoent pe;
    static char *aliases[1];

    if (!strcmp(name, "tcp"))
        pe.p_proto = IPPROTO_TCP;
    else if (!strcmp(name, "udp"))
        pe.p_proto = IPPROTO_UDP;
    else if (!strcmp(name, "icmp"))
        pe.p_proto = IPPROTO_ICMP;
    else
        return NULL;
    pe.p_name = (char *)name;
    pe.p_aliases = aliases;
    return &pe;
}

__attribute__((weak)) const char *hstrerror(int err)
{
    switch (err) {
    case HOST_NOT_FOUND:
        return "Unknown host";
    case TRY_AGAIN:
        return "Host name lookup failure";
    case NO_RECOVERY:
        return "Unknown server error";
    case NO_DATA:
        return "No address associated with name";
    }
    return "Resolver internal error";
}

__attribute__((weak)) div_t div(int num, int den)
{
    div_t r;

    r.quot = num / den;
    r.rem = num % den;
    return r;
}

__attribute__((weak)) ldiv_t ldiv(long num, long den)
{
    ldiv_t r;

    r.quot = num / den;
    r.rem = num % den;
    return r;
}

__attribute__((weak)) lldiv_t lldiv(long long num, long long den)
{
    lldiv_t r;

    r.quot = num / den;
    r.rem = num % den;
    return r;
}

__attribute__((weak)) long long atoll(const char *s)
{
    return strtoll(s, NULL, 10);
}

__attribute__((weak)) float strtof(const char *s, char **end)
{
    return (float)strtod(s, end);
}

__attribute__((weak)) long double strtold(const char *s, char **end)
{
    return (long double)strtod(s, end);
}

__attribute__((weak)) size_t mbstowcs(wchar_t *dst, const char *src, size_t n)
{
    size_t i;

    for (i = 0; src[i] && (!dst || i < n); i++)
        if (dst)
            dst[i] = (unsigned char)src[i];
    if (dst && i < n)
        dst[i] = 0;
    return i;
}

__attribute__((weak)) size_t wcstombs(char *dst, const wchar_t *src, size_t n)
{
    size_t i;

    for (i = 0; src[i] && (!dst || i < n); i++)
        if (dst)
            dst[i] = (char)src[i];
    if (dst && i < n)
        dst[i] = 0;
    return i;
}

#include <wchar.h>

__attribute__((weak)) size_t wcslen(const wchar_t *s)
{
    size_t n = 0;

    while (s[n])
        n++;
    return n;
}

__attribute__((weak)) size_t wcsnlen(const wchar_t *s, size_t max)
{
    size_t n = 0;

    while (n < max && s[n])
        n++;
    return n;
}

__attribute__((weak)) int wcscmp(const wchar_t *a, const wchar_t *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (*a > *b) - (*a < *b);
}

__attribute__((weak)) int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    while (n && *a && *a == *b) {
        a++;
        b++;
        n--;
    }
    return n ? (*a > *b) - (*a < *b) : 0;
}

__attribute__((weak)) wchar_t *wcscpy(wchar_t *d, const wchar_t *s)
{
    wchar_t *r = d;

    while ((*d++ = *s++))
        ;
    return r;
}

__attribute__((weak)) wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n)
{
    size_t i;

    for (i = 0; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}

__attribute__((weak)) wchar_t *wcscat(wchar_t *d, const wchar_t *s)
{
    wcscpy(d + wcslen(d), s);
    return d;
}

__attribute__((weak)) wchar_t *wcschr(const wchar_t *s, wchar_t c)
{
    for (; *s; s++)
        if (*s == c)
            return (wchar_t *)s;
    return c ? NULL : (wchar_t *)s;
}

__attribute__((weak)) wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n)
{
    return memcpy(d, s, n * sizeof(wchar_t));
}

__attribute__((weak)) wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        d[i] = c;
    return d;
}

__attribute__((weak)) int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

__attribute__((weak)) int strcoll(const char *a, const char *b)
{
    return strcmp(a, b);
}

__attribute__((weak)) size_t strxfrm(char *dst, const char *src, size_t n)
{
    size_t len = strlen(src);

    if (n) {
        size_t c = len < n ? len : n - 1;

        memcpy(dst, src, c);
        dst[c] = 0;
    }
    return len;
}

#include <syslog.h>
#include <pwd.h>
#include <grp.h>

static int log_mask = 0xff;

#ifndef LOG_PATH
#define LOG_PATH "/var/log/messages"
#endif

static char log_ident[32];
static int log_opt, log_fac = LOG_USER;

__attribute__((weak)) void openlog(const char *ident, int option, int facility)
{
    snprintf(log_ident, sizeof(log_ident), "%s", ident ? ident : "");
    log_opt = option;
    if (facility)
        log_fac = facility;
}

__attribute__((weak)) void vsyslog(int priority, const char *fmt, va_list ap)
{
    char f[512], msg[768], line[900];
    int saved = errno, fd, n;
    size_t i, o = 0;

    if (!(log_mask & LOG_MASK(priority & LOG_PRIMASK)))
        return;
    /* expand %m before vsnprintf sees it */
    for (i = 0; fmt[i] && o < sizeof(f) - 1; i++) {
        if (fmt[i] == '%' && fmt[i + 1] == 'm') {
            const char *e = strerror(saved);

            while (*e && o < sizeof(f) - 1)
                f[o++] = *e++;
            i++;
            continue;
        }
        if (fmt[i] == '%' && fmt[i + 1] == '%' && o < sizeof(f) - 2)
            f[o++] = fmt[i++];
        f[o++] = fmt[i];
    }
    f[o] = 0;
    vsnprintf(msg, sizeof(msg), f, ap);
    if (log_opt & LOG_PID)
        n = snprintf(line, sizeof(line), "%s[%d]: %s\n", log_ident, (int)getpid(), msg);
    else
        n = snprintf(line, sizeof(line), "%s: %s\n", log_ident, msg);
    if (n >= (int)sizeof(line))
        n = sizeof(line) - 1;
    if (log_opt & LOG_PERROR)
        write(2, line, n);
    fd = open(LOG_PATH, O_WRONLY | O_APPEND | O_CREAT, 0600);
    if (fd < 0)
        fd = open("/dev/console", O_WRONLY);
    if (fd >= 0) {
        write(fd, line, n);
        close(fd);
    }
    errno = saved;
}

__attribute__((weak)) void syslog(int priority, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsyslog(priority, fmt, ap);
    va_end(ap);
}

__attribute__((weak)) void closelog(void)
{
}

__attribute__((weak)) int setlogmask(int mask)
{
    int old = log_mask;

    if (mask)
        log_mask = mask;
    return old;
}

__attribute__((weak)) int getc_unlocked(FILE *f)
{
    return fgetc(f);
}

__attribute__((weak)) int getchar_unlocked(void)
{
    return fgetc(stdin);
}

__attribute__((weak)) int putc_unlocked(int c, FILE *f)
{
    return fputc(c, f);
}

__attribute__((weak)) int putchar_unlocked(int c)
{
    return fputc(c, stdout);
}

__attribute__((weak)) int feof_unlocked(FILE *f)
{
    return feof(f);
}

__attribute__((weak)) int ferror_unlocked(FILE *f)
{
    return ferror(f);
}

__attribute__((weak)) int fflush_unlocked(FILE *f)
{
    return fflush(f);
}

__attribute__((weak)) size_t fread_unlocked(void *buf, size_t size, size_t n, FILE *f)
{
    return fread(buf, size, n, f);
}

__attribute__((weak)) size_t fwrite_unlocked(const void *buf, size_t size, size_t n, FILE *f)
{
    return fwrite(buf, size, n, f);
}

__attribute__((weak)) char *fgets_unlocked(char *s, int n, FILE *f)
{
    return fgets(s, n, f);
}

__attribute__((weak)) int fputs_unlocked(const char *s, FILE *f)
{
    return fputs(s, f);
}

__attribute__((weak)) void flockfile(FILE *f)
{
    (void)f;
}

__attribute__((weak)) int ftrylockfile(FILE *f)
{
    (void)f;
    return 0;
}

__attribute__((weak)) void funlockfile(FILE *f)
{
    (void)f;
}

#include <locale.h>

struct lconv *localeconv(void)
{
    static struct lconv lc = {
        ".", "", "", "", "", "", "", "", "", "",
        127, 127, 127, 127, 127, 127, 127, 127
    };

    return &lc;
}

#include <math.h>

float sqrtf(float x)
{
    return (float)sqrt((double)x);
}

double cbrt(double x)
{
    double r, neg = 0;
    int i;

    if (x == 0.0 || x != x)
        return x;
    if (x < 0) {
        neg = 1;
        x = -x;
    }
    r = x > 1.0 ? x / 3.0 : 1.0;
    for (i = 0; i < 100; i++) {
        double n = (2.0 * r + x / (r * r)) / 3.0;

        if (n == r)
            break;
        r = n;
    }
    return neg ? -r : r;
}

int seteuid(uid_t uid)
{
    return setresuid((uid_t)-1, uid, (uid_t)-1);
}

void setlinebuf(FILE *f)
{
    setvbuf(f, NULL, _IOLBF, 0);
}

void arc4random_buf(void *buf, size_t n)
{
    unsigned char *p = buf;

    while (n) {
        ssize_t r = getrandom(p, n, 0);

        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            abort();
        p += r;
        n -= (size_t)r;
    }
}

uint32_t arc4random(void)
{
    uint32_t v;

    arc4random_buf(&v, sizeof(v));
    return v;
}

uint32_t arc4random_uniform(uint32_t bound)
{
    uint32_t v, min;

    if (bound < 2)
        return 0;
    min = -bound % bound;
    do
        v = arc4random();
    while (v < min);
    return v % bound;
}

void explicit_bzero(void *p, size_t n)
{
    volatile unsigned char *v = p;

    while (n--)
        *v++ = 0;
}

void freezero(void *p, size_t n)
{
    if (p)
        explicit_bzero(p, n);
    free(p);
}

int timingsafe_bcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    unsigned char d = 0;

    while (n--)
        d |= *x++ ^ *y++;
    return d != 0;
}

int timingsafe_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    int res = 0, done = 0;

    while (n--) {
        int lt = (*x - *y) >> 8, gt = (*y - *x) >> 8;

        res |= (gt & ~lt & 1 & ~done) - (lt & ~gt & 1 & ~done);
        done |= lt | gt;
        x++;
        y++;
    }
    return res;
}

/*
 * Line oriented fscanf: reads one line and scans it. This covers the
 * "one record per line" files that fscanf is used for in practice
 * (fonts.dir, fonts.alias); it does not carry a match across lines.
 */
int vfscanf(FILE *f, const char *fmt, va_list ap)
{
    char line[4096];

    if (!fgets(line, sizeof(line), f))
        return EOF;
    return vsscanf(line, fmt, ap);
}

int fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int r;

    va_start(ap, fmt);
    r = vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

int pselect(int nfds, fd_set *rd, fd_set *wr, fd_set *ex,
            const struct timespec *ts, const sigset_t *mask)
{
    int timeout = ts ? (int)(ts->tv_sec * 1000 + (ts->tv_nsec + 999999) / 1000000) : -1;

    return select_masked(nfds, rd, wr, ex, timeout, mask);
}

int tcsendbreak(int fd, int duration)
{
    (void)duration;
    return isatty(fd) ? 0 : -1;
}
