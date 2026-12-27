#include <unistd.h>
#include <sys/random.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/resource.h>
#include <stdarg.h>
#include <stdlib.h>
#include <time.h>
#include <utime.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <sys/wait.h>
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/statfs.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/sysinfo.h>
#include <sys/syscall.h>
#include <netcfg.h>
#include <sys/reboot.h>
#include <sys/swap.h>
#include <sys/times.h>
#include <sys/time.h>
#include <sys/resource.h>

int errno;

long __syscall6(long n, long a, long b, long c, long d, long e, long f);

static long raw(long n, long a, long b, long c)
{
    long r;

    r = __syscall6(n, a, b, c, 0, 0, 0);
    return r;
}

static long raw4(long n, long a, long b, long c, long d)
{
    long r;

    r = __syscall6(n, a, b, c, (long)d, 0, 0);
    return r;
}

static long fix(long r)
{
    if (r < 0 && r > -4096) {
        errno = (int)-r;
        return -1;
    }
    return r;
}

ssize_t read(int fd, void *buf, size_t n)
{
    return fix(raw(SYS_read, fd, (long)buf, (long)n));
}

ssize_t write(int fd, const void *buf, size_t n)
{
    return fix(raw(SYS_write, fd, (long)buf, (long)n));
}

static char *dirpath[256];

static void savepath(int fd, const char *p)
{
    char buf[1024];
    size_t l = 0;

    if (fd < 0 || fd >= 256)
        return;
    free(dirpath[fd]);
    dirpath[fd] = 0;
    if (p[0] != '/') {
        if (!getcwd(buf, sizeof(buf)))
            return;
        l = strlen(buf);
        if (l + strlen(p) + 2 > sizeof(buf))
            return;
        if (l && buf[l - 1] != '/')
            buf[l++] = '/';
        strcpy(buf + l, p);
        dirpath[fd] = strdup(buf);
    } else {
        dirpath[fd] = strdup(p);
    }
}

int open(const char *path, int flags, ...)
{
    int fd;
    va_list ap;
    int mode = 0;

    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    fd = (int)fix(raw(SYS_open, (long)path, flags, mode));
    if (fd >= 0)
        savepath(fd, path);
    return fd;
}

int close(int fd)
{
    if (fd >= 0 && fd < 256 && dirpath[fd]) {
        free(dirpath[fd]);
        dirpath[fd] = 0;
    }
    return (int)fix(raw(SYS_close, fd, 0, 0));
}

off_t lseek(int fd, off_t off, int whence)
{
    return fix(raw(SYS_lseek, fd, off, whence));
}

pid_t getpid(void)
{
    return (pid_t)raw(SYS_getpid, 0, 0, 0);
}

int sched_yield(void)
{
    return (int)fix(raw(SYS_sched_yield, 0, 0, 0));
}

int usleep(unsigned usec)
{
    long ts[2];

    ts[0] = usec / 1000000;
    ts[1] = (long)(usec % 1000000) * 1000;
    return (int)fix(raw(SYS_nanosleep, (long)ts, 0, 0));
}

int nanosleep(const struct timespec *req, struct timespec *rem)
{
    long ts[2];
    int r;

    ts[0] = (long)req->tv_sec;
    ts[1] = req->tv_nsec;
    {
        long left[2] = { 0, 0 };

        r = (int)fix(raw(SYS_nanosleep, (long)ts, (long)left, 0));
        if (r < 0 && errno == EINTR && rem) {
            rem->tv_sec = left[0];
            rem->tv_nsec = left[1];
        }
    }
    return r;
}

pid_t getpgid(pid_t pid)
{
    return (pid_t)fix(raw(SYS_getpgid, pid, 0, 0));
}

int execve(const char *path, char *const argv[], char *const envp[])
{
    return (int)fix(raw(SYS_execve, (long)path, (long)argv, (long)envp));
}

void _exit(int status)
{
    raw(SYS_exit, status, 0, 0);
    for (;;)
        ;
}

int ioctl(int fd, unsigned long req, ...)
{
    va_list ap;
    unsigned long arg;

    va_start(ap, req);
    arg = va_arg(ap, unsigned long);
    va_end(ap);
    return (int)fix(raw(SYS_ioctl, fd, (long)req, (long)arg));
}

int tcgetattr(int fd, struct termios *t)
{
    return ioctl(fd, TCGETS, t);
}

int tcsetattr(int fd, int action, const struct termios *t)
{
    return ioctl(fd, TCSETS + action, t);
}

pid_t getppid(void)
{
    return (pid_t)raw(SYS_getppid, 0, 0, 0);
}

pid_t fork(void)
{
    return (pid_t)fix(raw(SYS_fork, 0, 0, 0));
}

int pipe(int fds[2])
{
    return (int)fix(raw(SYS_pipe, (long)fds, 0, 0));
}

int dup(int fd)
{
    return (int)fix(raw(SYS_dup, fd, 0, 0));
}

int dup2(int oldfd, int newfd)
{
    return (int)fix(raw(SYS_dup2, oldfd, newfd, 0));
}

int chdir(const char *path)
{
    return (int)fix(raw(SYS_chdir, (long)path, 0, 0));
}

char *getcwd(char *buf, size_t size)
{
    long r = fix(raw(SYS_getcwd, (long)buf, (long)size, 0));

    return r < 0 ? (char *)0 : buf;
}

pid_t waitpid(pid_t pid, int *status, int options)
{
    return (pid_t)fix(raw4(SYS_wait4, pid, (long)status, options, 0));
}

pid_t wait(int *status)
{
    return waitpid(-1, status, 0);
}

long getdents64(int fd, void *buf, size_t n)
{
    return fix(raw(SYS_getdents64, fd, (long)buf, (long)n));
}

int sysinfo(struct sysinfo *info)
{
    return (int)fix(raw(SYS_sysinfo, (long)info, 0, 0));
}

int stat(const char *path, struct stat *st)
{
    return (int)fix(raw(SYS_stat, (long)path, (long)st, 0));
}

int lstat(const char *path, struct stat *st)
{
    return (int)fix(raw(SYS_lstat, (long)path, (long)st, 0));
}

int fstat(int fd, struct stat *st)
{
    return (int)fix(raw(SYS_fstat, fd, (long)st, 0));
}

int mkdir(const char *path, mode_t mode)
{
    return (int)fix(raw(SYS_mkdir, (long)path, (long)mode, 0));
}

int rmdir(const char *path)
{
    return (int)fix(raw(SYS_rmdir, (long)path, 0, 0));
}

int unlink(const char *path)
{
    return (int)fix(raw(SYS_unlink, (long)path, 0, 0));
}

int link(const char *from, const char *to)
{
    return (int)fix(raw(SYS_link, (long)from, (long)to, 0));
}

int rename(const char *from, const char *to)
{
    return (int)fix(raw(SYS_rename, (long)from, (long)to, 0));
}

int truncate(const char *path, off_t len)
{
    return (int)fix(raw(SYS_truncate, (long)path, len, 0));
}

int ftruncate(int fd, off_t len)
{
    return (int)fix(raw(SYS_ftruncate, fd, len, 0));
}

int access(const char *path, int mode)
{
    return (int)fix(raw(SYS_access, (long)path, mode, 0));
}

int fsync(int fd)
{
    return (int)fix(raw(SYS_fsync, fd, 0, 0));
}

int fdatasync(int fd)
{
    return (int)fix(raw(SYS_fsync, fd, 0, 0));
}

void sync(void)
{
    raw(SYS_sync, 0, 0, 0);
}

int uname(struct utsname *u)
{
    return (int)fix(raw(SYS_uname, (long)u, 0, 0));
}

int statfs(const char *path, struct statfs *buf)
{
    return (int)fix(raw(SYS_statfs, (long)path, (long)buf, 0));
}

int kill(pid_t pid, int sig)
{
    return (int)fix(raw(SYS_kill, pid, sig, 0));
}

void *sbrk(long inc)
{
    static long cur;
    long want, got;

    if (!cur)
        cur = raw(SYS_brk, 0, 0, 0);
    if (inc == 0)
        return (void *)cur;
    want = cur + inc;
    got = raw(SYS_brk, want, 0, 0);
    if (got != want) {
        errno = ENOMEM;
        return (void *)-1;
    }
    got = cur;
    cur = want;
    return (void *)got;
}

time_t time(time_t *t)
{
    time_t now = (time_t)raw(SYS_time, 0, 0, 0);

    if (t)
        *t = now;
    return now;
}

int clock_gettime(int clock, struct timespec *ts)
{
    return (int)fix(raw(SYS_clock_gettime, clock, (long)ts, 0));
}

int gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;
    return (int)fix(raw(SYS_gettimeofday, (long)tv, 0, 0));
}

int utime(const char *path, const struct utimbuf *times)
{
    return (int)fix(raw(SYS_utime, (long)path, (long)times, 0));
}

uid_t getuid(void) { return (uid_t)raw(SYS_getuid, 0, 0, 0); }
uid_t geteuid(void) { return (uid_t)raw(SYS_geteuid, 0, 0, 0); }
gid_t getgid(void) { return (gid_t)raw(SYS_getgid, 0, 0, 0); }
gid_t getegid(void) { return (gid_t)raw(SYS_getegid, 0, 0, 0); }

int setuid(uid_t uid)
{
    return (int)fix(raw(SYS_setuid, (long)uid, 0, 0));
}

int setresuid(uid_t r, uid_t e, uid_t s)
{
    return (int)fix(raw(SYS_setresuid, (long)r, (long)e, (long)s));
}

int setresgid(gid_t r, gid_t e, gid_t s)
{
    return (int)fix(raw(SYS_setresgid, (long)r, (long)e, (long)s));
}

int setgid(gid_t gid)
{
    return (int)fix(raw(SYS_setgid, (long)gid, 0, 0));
}

int chown(const char *path, uid_t uid, gid_t gid)
{
    return (int)fix(raw(SYS_chown, (long)path, (long)uid, (long)gid));
}

int sethostname(const char *name, size_t size)
{
    return (int)fix(raw(SYS_sethostname, (long)name, (long)size, 0));
}

int gethostname(char *name, size_t size)
{
    struct utsname u;
    size_t n;

    if (uname(&u) < 0)
        return -1;
    n = strlen(u.nodename);
    if (n >= size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(name, u.nodename, n + 1);
    return 0;
}

int setkeymap(const char *name)
{
    return (int)fix(raw(SYS_setkeymap, (long)name, 0, 0));
}

int swapon(const char *path, int flags)
{
    return (int)fix(raw(SYS_swapon, (long)path, flags, 0));
}

int swapoff(const char *path)
{
    return (int)fix(raw(SYS_swapoff, (long)path, 0, 0));
}

int reboot(int cmd)
{
    sync();
    return (int)fix(raw(SYS_reboot, 0xfee1dead, 672274793, cmd));
}

int netset(const struct netcfg *cfg)
{
    return (int)fix(raw(SYS_netset, (long)cfg, 0, 0));
}

int ip_parse(const char *text, unsigned int *out)
{
    unsigned int v = 0;
    int part, digits;

    for (part = 0; part < 4; part++) {
        unsigned n = 0;

        digits = 0;
        while (*text >= '0' && *text <= '9' && digits < 4) {
            n = n * 10 + (unsigned)(*text++ - '0');
            digits++;
        }
        if (!digits || n > 255)
            return -1;
        v = v << 8 | n;
        if (part < 3 && *text++ != '.')
            return -1;
    }
    if (*text)
        return -1;
    *out = v;
    return 0;
}

int chmod(const char *path, mode_t mode)
{
    return (int)fix(raw(SYS_chmod, (long)path, (long)mode, 0));
}

mode_t umask(mode_t mask)
{
    return (mode_t)raw(SYS_umask, (long)mask, 0, 0);
}

int execv(const char *path, char *const argv[])
{
    return execve(path, argv, environ);
}

int execvp(const char *file, char *const argv[])
{
    const char *path = getenv("PATH");
    char buf[1024];
    int err = ENOENT;

    if (strchr(file, '/'))
        return execve(file, argv, environ);
    if (!path)
        path = "/bin:/sbin";
    while (*path) {
        size_t dl = 0, fl = strlen(file);

        while (path[dl] && path[dl] != ':')
            dl++;
        if (dl + 1 + fl + 1 <= sizeof(buf)) {
            memcpy(buf, path, dl);
            buf[dl] = '/';
            memcpy(buf + dl + 1, file, fl + 1);
            execve(buf, argv, environ);
            if (errno != ENOENT)
                err = errno;
        }
        path += dl;
        if (*path == ':')
            path++;
    }
    errno = err;
    return -1;
}

int execl(const char *path, const char *arg0, ...)
{
    const char *argv[64];
    va_list ap;
    int n = 0;
    const char *a = arg0;

    va_start(ap, arg0);
    while (a && n < 63) {
        argv[n++] = a;
        a = va_arg(ap, const char *);
    }
    va_end(ap);
    argv[n] = 0;
    return execve(path, (char *const *)argv, environ);
}


#include <fcntl.h>
#include <sys/stat.h>

int creat(const char *path, mode_t mode)
{
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

int lchown(const char *path, uid_t uid, gid_t gid)
{
    return (int)fix(raw(SYS_lchown, (long)path, (long)uid, (long)gid));
}

ssize_t readlink(const char *path, char *buf, size_t n)
{
    return (ssize_t)fix(raw(SYS_readlink, (long)path, (long)buf, (long)n));
}

int symlink(const char *target, const char *path)
{
    return (int)fix(raw(SYS_symlink, (long)target, (long)path, 0));
}

int mknod(const char *path, mode_t mode, dev_t dev)
{
    return (int)fix(raw(SYS_mknod, (long)path, (long)mode, (long)dev));
}

const char *__atpath(int dirfd, const char *path, char *out, size_t n);

int fstatat(int dirfd, const char *path, struct stat *st, int flags)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    if (!p)
        return -1;
    return (flags & AT_SYMLINK_NOFOLLOW) ? lstat(p, st) : stat(p, st);
}

int utimensat(int dirfd, const char *path, const struct timespec times[2], int flags)
{
    struct utimbuf u;

    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    if (!p)
        return -1;
    path = p;
    struct stat st;
    time_t now = time(0);

    if ((flags & AT_SYMLINK_NOFOLLOW) && lstat(path, &st) == 0 && S_ISLNK(st.st_mode))
        return 0;
    if (!times)
        return utime(path, 0);
    if (times[0].tv_nsec == UTIME_OMIT || times[1].tv_nsec == UTIME_OMIT) {
        if (stat(path, &st) < 0)
            return -1;
    }
    u.actime = times[0].tv_nsec == UTIME_OMIT ? st.st_atime :
               times[0].tv_nsec == UTIME_NOW ? now : times[0].tv_sec;
    u.modtime = times[1].tv_nsec == UTIME_OMIT ? st.st_mtime :
                times[1].tv_nsec == UTIME_NOW ? now : times[1].tv_sec;
    return utime(path, &u);
}

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

const char *__atpath(int dirfd, const char *path, char *out, size_t n)
{
    size_t l;

    if (path[0] == '/' || dirfd == AT_FDCWD)
        return path;
    if (dirfd < 0 || dirfd >= 256 || !dirpath[dirfd]) {
        errno = EBADF;
        return 0;
    }
    l = strlen(dirpath[dirfd]);
    if (l + strlen(path) + 2 > n) {
        errno = ENAMETOOLONG;
        return 0;
    }
    memcpy(out, dirpath[dirfd], l);
    out[l] = '/';
    strcpy(out + l + 1, path);
    return out;
}

int openat(int dirfd, const char *path, int flags, ...)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));
    va_list ap;
    mode_t mode;
    int fd;

    if (!p)
        return -1;
    va_start(ap, flags);
    mode = va_arg(ap, mode_t);
    va_end(ap);
    fd = open(p, flags, mode);
    return fd;
}

int unlinkat(int dirfd, const char *path, int flags)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    if (!p)
        return -1;
    return (flags & AT_REMOVEDIR) ? rmdir(p) : unlink(p);
}

int fchmod(int fd, mode_t mode)
{
    return (int)fix(raw(SYS_fchmod, fd, (long)mode, 0));
}

int fchown(int fd, uid_t uid, gid_t gid)
{
    return (int)fix(raw(SYS_fchown, fd, (long)uid, (long)gid));
}

int fchownat(int dirfd, const char *path, uid_t uid, gid_t gid, int flags)
{
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    if (!p)
        return -1;
    return (flags & AT_SYMLINK_NOFOLLOW) ? lchown(p, uid, gid) : chown(p, uid, gid);
}

int faccessat(int dirfd, const char *path, int mode, int flags)
{
    (void)flags;
    char buf[1024];
    const char *p = __atpath(dirfd, path, buf, sizeof(buf));

    if (!p)
        return -1;
    return access(p, mode);
}

int execlp(const char *file, const char *arg0, ...)
{
    char *argv[64];
    va_list ap;
    int i = 0;

    argv[i++] = (char *)arg0;
    va_start(ap, arg0);
    while (i < 63 && (argv[i] = va_arg(ap, char *)))
        i++;
    va_end(ap);
    argv[i] = 0;
    return execvp(file, argv);
}

int futimens(int fd, const struct timespec times[2])
{
    if (fd < 0 || fd >= 256 || !dirpath[fd]) {
        errno = EBADF;
        return -1;
    }
    return utimensat(AT_FDCWD, dirpath[fd], times, 0);
}

unsigned alarm(unsigned seconds)
{
    return (unsigned)raw(SYS_alarm, seconds, 0, 0);
}

int setitimer(int which, const struct itimerval *new_value, struct itimerval *old_value)
{
    return (int)fix(raw(SYS_setitimer, which, (long)new_value, (long)old_value));
}

pid_t getsid(pid_t pid)
{
    return (pid_t)fix(raw(SYS_getsid, pid, 0, 0));
}

clock_t times(struct tms *buf)
{
    long t[4];
    long r = fix(raw(SYS_times, (long)t, 0, 0));

    if (buf) {
        buf->tms_utime = t[0];
        buf->tms_stime = t[1];
        buf->tms_cutime = t[2];
        buf->tms_cstime = t[3];
    }
    return r;
}

int getrusage(int who, struct rusage *ru)
{
    struct tms t;
    long u, s;

    if (who != RUSAGE_SELF && who != RUSAGE_CHILDREN) {
        errno = EINVAL;
        return -1;
    }
    times(&t);
    u = who == RUSAGE_SELF ? t.tms_utime : t.tms_cutime;
    s = who == RUSAGE_SELF ? t.tms_stime : t.tms_cstime;
    memset(ru, 0, sizeof(*ru));
    ru->ru_utime.tv_sec = u / 100;
    ru->ru_utime.tv_usec = (u % 100) * 10000;
    ru->ru_stime.tv_sec = s / 100;
    ru->ru_stime.tv_usec = (s % 100) * 10000;
    return 0;
}

__attribute__((weak)) pid_t wait4(pid_t pid, int *status, int options, void *usage)
{
    if (usage)
        memset(usage, 0, sizeof(struct rusage));
    return waitpid(pid, status, options);
}

__attribute__((weak)) int pipe2(int fd[2], int flags)
{
    if (pipe(fd) < 0)
        return -1;
    if (flags & O_CLOEXEC) {
        fcntl(fd[0], F_SETFD, FD_CLOEXEC);
        fcntl(fd[1], F_SETFD, FD_CLOEXEC);
    }
    if (flags & O_NONBLOCK) {
        fcntl(fd[0], F_SETFL, O_NONBLOCK);
        fcntl(fd[1], F_SETFL, O_NONBLOCK);
    }
    return 0;
}

__attribute__((weak)) int dup3(int oldfd, int newfd, int flags)
{
    if (oldfd == newfd) {
        errno = EINVAL;
        return -1;
    }
    if (dup2(oldfd, newfd) < 0)
        return -1;
    if (flags & O_CLOEXEC)
        fcntl(newfd, F_SETFD, FD_CLOEXEC);
    return newfd;
}

__attribute__((weak)) int setegid(gid_t gid)
{
    return setresgid((gid_t)-1, gid, (gid_t)-1);
}

int setgroups(size_t n, const gid_t *list)
{
    return (int)fix(raw(SYS_setgroups, (long)n, (long)list, 0));
}

int getgroups(int n, gid_t *list)
{
    return (int)fix(raw(SYS_getgroups, n, (long)list, 0));
}

ssize_t pread(int fd, void *buf, size_t n, off_t off)
{
    return (ssize_t)fix(raw4(SYS_pread64, fd, (long)buf, (long)n, (long)off));
}

ssize_t pwrite(int fd, const void *buf, size_t n, off_t off)
{
    return (ssize_t)fix(raw4(SYS_pwrite64, fd, (long)buf, (long)n, (long)off));
}

int chroot(const char *path)
{
    return (int)fix(raw(SYS_chroot, (long)path, 0, 0));
}

int flock(int fd, int op)
{
    return (int)fix(raw(SYS_flock, fd, op, 0));
}

int clock_settime(int clock, const struct timespec *ts)
{
    return (int)fix(raw(SYS_clock_settime, clock, (long)ts, 0));
}

int getpriority(int which, int who)
{
    long r = fix(raw(SYS_getpriority, which, who, 0));

    return r < 0 ? -1 : (int)(20 - r);
}

int setpriority(int which, int who, int prio)
{
    return (int)fix(raw(SYS_setpriority, which, who, prio));
}

__attribute__((weak)) int nice(int inc)
{
    long cur = fix(raw(SYS_getpriority, 0, 0, 0));

    if (cur < 0)
        return -1;
    cur = 20 - cur + inc;
    cur = cur < -20 ? -20 : cur > 19 ? 19 : cur;
    if (fix(raw(SYS_setpriority, 0, 0, cur)) < 0) {
        if (errno == EACCES)
            errno = EPERM;
        return -1;
    }
    return (int)cur;
}

__attribute__((weak)) int issetugid(void)
{
    return getuid() != geteuid() || getgid() != getegid();
}

ssize_t getrandom(void *buf, size_t n, unsigned int flags)
{
    return (ssize_t)fix(raw(SYS_getrandom, (long)buf, (long)n, (long)flags));
}

__attribute__((weak)) int getentropy(void *buf, size_t n)
{
    if (n > 256) {
        errno = EIO;
        return -1;
    }
    arc4random_buf(buf, n);
    return 0;
}
