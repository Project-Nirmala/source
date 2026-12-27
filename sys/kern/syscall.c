#include <smp.h>
#include <sys/version.h>
#include <proc.h>
#include <blk.h>
#include <mm.h>
#include <kern.h>
#include <exec.h>
#include <file.h>
#include <vfs.h>
#include <uaccess.h>
#include <wallclock.h>
#include <sys/syscall.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <net.h>
#include <power.h>
#include <kbd.h>
#include <swap.h>

#define IO_CHUNK 512

void random_fill(void *buf, size_t n);

static long sys_getrandom(uint64_t ubuf, uint64_t n, uint64_t flags)
{
    uint8_t chunk[256];
    uint64_t done = 0;

    if (flags & ~3UL)
        return -EINVAL;
    if (n > 65536)
        n = 65536;
    while (done < n) {
        uint64_t k = n - done < sizeof(chunk) ? n - done : sizeof(chunk);

        random_fill(chunk, k);
        if (copy_to_user(ubuf + done, chunk, k) < 0)
            return -EFAULT;
        done += k;
    }
    return (long)done;
}

static char hostname[65] = "nirmala";

long sys_sysctl(uint64_t name, uint64_t namelen, uint64_t oldp, uint64_t oldlenp,
                uint64_t newp, uint64_t newlen, char *host);

static void free_strv(char **v)
{
    int i;

    for (i = 0; v[i]; i++)
        kfree(v[i]);
    kfree(v);
}

static long copy_strv(uint64_t uva, char ***out)
{
    char **v = kzalloc((EXEC_MAX_ARGS + 1) * sizeof(char *));
    char *tmp = kmalloc(EXEC_MAX_ARGLEN);
    size_t total = 0;
    long r = 0;
    int n = 0;

    if (!v || !tmp) {
        kfree(v);
        kfree(tmp);
        return -ENOMEM;
    }
    while (uva) {
        uint64_t p;
        long len;

        if (n >= EXEC_MAX_ARGS) {
            r = -E2BIG;
            break;
        }
        r = copy_from_user(&p, uva + (uint64_t)n * 8, 8);
        if (r < 0 || !p)
            break;
        len = copy_str_from_user(tmp, p, EXEC_MAX_ARGLEN);
        if (len < 0) {
            r = len == -ENAMETOOLONG ? -E2BIG : len;
            break;
        }
        total += (size_t)len + 1;
        if (total > EXEC_MAX_STRBYTES) {
            r = -E2BIG;
            break;
        }
        v[n] = kmalloc((size_t)len + 1);
        if (!v[n]) {
            r = -ENOMEM;
            break;
        }
        memcpy(v[n], tmp, (size_t)len + 1);
        n++;
    }
    kfree(tmp);
    if (r < 0) {
        free_strv(v);
        return r;
    }
    *out = v;
    return n;
}

static long sys_write(uint64_t fd, uint64_t buf, uint64_t count)
{
    struct file *f = fd_get((int)fd);
    char small[IO_CHUNK], *tmp;
    size_t cap;
    uint64_t done = 0;
    long err = 0;

    if (!f)
        return -EBADF;
    if ((f->flags & O_ACCMODE) == O_RDONLY)
        return -EBADF;
    if ((f->flags & O_APPEND) && f->vn->type == VREG)
        f->off = f->vn->size;
    tmp = io_buf(small, sizeof(small), count, &cap);
    while (done < count) {
        size_t n = count - done < cap ? count - done : cap;
        long r = copy_from_user(tmp, buf + done, n);

        if (r == 0)
            r = vnode_write(f->vn, f->off, tmp, n);
        if (r < 0)
        {
            err = r;
            break;
        }
        f->off += (uint64_t)r;
        done += (uint64_t)r;
        if ((size_t)r < n)
            break;
    }
    if (tmp != small)
        kfree(tmp);
    return done ? (long)done : err;
}

static long sys_read(uint64_t fd, uint64_t buf, uint64_t count)
{
    struct file *f = fd_get((int)fd);
    char small[IO_CHUNK], *tmp;
    size_t cap;
    uint64_t done = 0;
    long err = 0;

    if (!f)
        return -EBADF;
    if ((f->flags & O_ACCMODE) == O_WRONLY)
        return -EBADF;
    tmp = io_buf(small, sizeof(small), count, &cap);
    while (done < count) {
        size_t n = count - done < cap ? count - done : cap;
        long r = vnode_read(f->vn, f->off, tmp, n);

        if (r < 0)
        {
            err = r;
            break;
        }
        if (r == 0)
            break;
        if (copy_to_user(buf + done, tmp, (size_t)r) < 0)
        {
            err = -EFAULT;
            break;
        }
        f->off += (uint64_t)r;
        done += (uint64_t)r;
        if ((size_t)r < n || f->vn->type == VCHR || f->vn->type == VPIPE)
            break;
    }
    if (tmp != small)
        kfree(tmp);
    return done ? (long)done : err;
}

static long sys_prw(uint64_t fd, uint64_t buf, uint64_t count, int64_t off, int wr)
{
    struct file *f = fd_get((int)fd);
    uint64_t saved;
    int flags;
    long r;

    if (!f)
        return -EBADF;
    if (f->vn->type == VPIPE)
        return -ESPIPE;
    if (off < 0)
        return -EINVAL;
    saved = f->off;
    flags = f->flags;
    f->flags &= ~O_APPEND;
    f->off = (uint64_t)off;
    r = wr ? sys_write(fd, buf, count) : sys_read(fd, buf, count);
    f->off = saved;
    f->flags = flags;
    return r;
}

static long sys_open(uint64_t path_uva, uint64_t flags, uint64_t mode)
{
    char path[PATH_MAX];
    struct vnode *vn;
    struct file *f;
    long r;
    int fd, existed, acc = (int)(flags & O_ACCMODE);

    r = copy_str_from_user(path, path_uva, sizeof(path));
    if (r < 0)
        return r;
    if (flags & O_CREAT) {
        struct vnode *old;

        existed = vfs_lookup(path, curproc->cwd, &old) == 0;
        r = vfs_create(path, curproc->cwd, (uint32_t)mode & ~curproc->cmask & 07777, (flags & O_EXCL) != 0, &vn);
    } else {
        existed = 1;
        r = vfs_lookup(path, curproc->cwd, &vn);
    }
    if (r < 0)
        return r;
    if (existed) {
        int want = acc == O_RDONLY ? VP_R : acc == O_WRONLY ? VP_W : VP_R | VP_W;

        if ((flags & O_TRUNC) && acc == O_RDONLY)
            want = VP_W;
        if (vfs_perm(vn, want) < 0)
            return -EACCES;
    }
    if (vn->type == VDIR && acc != O_RDONLY)
        return -EISDIR;
    if ((flags & O_DIRECTORY) && vn->type != VDIR)
        return -ENOTDIR;
    if (acc != O_RDONLY && (!vn->ops || !vn->ops->write))
        return -EROFS;
    if (vn->type == VCHR && vn->fs) {
        vn = devfs_by_rdev(vn->rdev);
        if (!vn)
            return -ENXIO;
    }
    if ((flags & O_TRUNC) && acc != O_RDONLY && vn->type == VREG) {
        r = vfs_truncate(vn, 0);
        if (r < 0)
            return r;
    }
    if (vn->ops && vn->ops->open) {
        r = vn->ops->open(&vn);
        if (r < 0)
            return r;
    }
    if (vn->type == VPIPE && vn->fs) {
        r = fifo_open(&vn, (int)flags);
        if (r < 0)
            return r;
    }
    f = file_new(vn, (int)flags);
    if (!f) {
        if (vn->ops && vn->ops->release)
            vn->ops->release(vn);
        return -ENOMEM;
    }
    if ((flags & O_NONBLOCK) && vn->type == VCHR && vn->ops && vn->ops->setfl)
        vn->ops->setfl(vn, (int)flags);
    fd = fd_install(curproc, f);
    if (fd >= 0 && (flags & O_CLOEXEC))
        curproc->fdflags[fd] = FD_CLOEXEC;
    if (fd < 0) {
        file_unref(f);
        return -EMFILE;
    }
    return fd;
}

static long sys_close(uint64_t fd)
{
    return fd_close((int)fd) < 0 ? -EBADF : 0;
}

static long sys_lseek(uint64_t fd, int64_t off, uint64_t whence)
{
    struct file *f = fd_get((int)fd);
    int64_t base;

    if (!f)
        return -EBADF;
    if (f->vn->type == VCHR || f->vn->type == VPIPE)
        return -ESPIPE;
    switch (whence) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = (int64_t)f->off; break;
    case SEEK_END: base = (int64_t)f->vn->size; break;
    default:       return -EINVAL;
    }
    if (base + off < 0)
        return -EINVAL;
    f->off = (uint64_t)(base + off);
    return (long)f->off;
}

static long sys_ioctl(uint64_t fd, uint64_t req, uint64_t arg)
{
    struct file *f = fd_get((int)fd);

    if (!f)
        return -EBADF;
    return vnode_ioctl(f->vn, req, arg);
}

static long sys_pipe(uint64_t fds_uva)
{
    struct file *rd, *wr;
    int fds[2], r;

    r = pipe_create(&rd, &wr);
    if (r < 0)
        return r;
    fds[0] = fd_install(curproc, rd);
    if (fds[0] < 0) {
        file_unref(rd);
        file_unref(wr);
        return -EMFILE;
    }
    fds[1] = fd_install(curproc, wr);
    if (fds[1] < 0) {
        fd_close(fds[0]);
        file_unref(wr);
        return -EMFILE;
    }
    if (copy_to_user(fds_uva, fds, sizeof(fds)) < 0) {
        fd_close(fds[0]);
        fd_close(fds[1]);
        return -EFAULT;
    }
    return 0;
}

static long sys_dup(uint64_t fd)
{
    struct file *f = fd_get((int)fd);
    int n;

    if (!f)
        return -EBADF;
    n = fd_install(curproc, file_ref(f));
    if (n < 0) {
        file_unref(f);
        return -EMFILE;
    }
    return n;
}

static long sys_dup2(uint64_t oldfd, uint64_t newfd)
{
    struct file *f = fd_get((int)oldfd);

    if (!f || newfd >= NOFILE)
        return -EBADF;
    if (oldfd == newfd)
        return (long)newfd;
    if (curproc->fds[newfd])
        fd_close((int)newfd);
    curproc->fds[newfd] = file_ref(f);
    curproc->fdflags[newfd] = 0;
    return (long)newfd;
}

static long sys_umask(uint64_t mask)
{
    uint32_t old = curproc->cmask;

    curproc->cmask = (uint32_t)mask & 0777;
    return old;
}

static long sys_fcntl(uint64_t fd, uint64_t cmd, uint64_t arg)
{
    struct file *f = fd_get((int)fd);
    int i;

    if (!f)
        return -EBADF;
    switch (cmd) {
    case F_DUPFD:
    case F_DUPFD_CLOEXEC:
        if (arg >= NOFILE)
            return -EINVAL;
        for (i = (int)arg; i < NOFILE; i++) {
            if (!curproc->fds[i]) {
                curproc->fds[i] = file_ref(f);
                curproc->fdflags[i] = cmd == F_DUPFD_CLOEXEC ? FD_CLOEXEC : 0;
                return i;
            }
        }
        return -EMFILE;
    case F_GETFD:
        return curproc->fdflags[fd] & FD_CLOEXEC;
    case F_SETFD:
        curproc->fdflags[fd] = (uint8_t)(arg & FD_CLOEXEC);
        return 0;
    case F_GETFL:
        return f->flags;
    case F_SETFL:
        f->flags = (f->flags & ~(O_APPEND | O_NONBLOCK)) | ((int)arg & (O_APPEND | O_NONBLOCK));
        if (f->vn->ops && f->vn->ops->setfl)
            f->vn->ops->setfl(f->vn, f->flags);
        return 0;
    default:
        return -EINVAL;
    }
}

static long sys_fchdir(uint64_t fd)
{
    struct file *f = fd_get((int)fd);

    if (!f)
        return -EBADF;
    if (f->vn->type != VDIR)
        return -ENOTDIR;
    if (vfs_perm(f->vn, VP_X) < 0)
        return -EACCES;
    curproc->cwd = f->vn;
    return 0;
}

static long sys_wait4(int64_t pid, uint64_t status_uva, int options)
{
    int ws = 0;
    long r;

    if (pid < -1)
        return -EINVAL;
    r = proc_wait(pid == 0 ? -1 : (int)pid, options, &ws);
    if (r > 0 && status_uva && copy_to_user(status_uva, &ws, sizeof(ws)) < 0)
        return -EFAULT;
    return r;
}

static long sys_chdir(uint64_t path_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = copy_str_from_user(path, path_uva, sizeof(path));

    if (r < 0)
        return r;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r < 0)
        return r;
    if (vn->type != VDIR)
        return -ENOTDIR;
    if (vfs_perm(vn, VP_X) < 0)
        return -EACCES;
    curproc->cwd = vn;
    return 0;
}

static long sys_mknod(uint64_t path_uva, uint64_t mode, uint64_t dev)
{
    char path[PATH_MAX];
    uint32_t type = (uint32_t)mode & 0170000;
    long r = copy_str_from_user(path, path_uva, sizeof(path));

    if (r < 0)
        return r;
    if (!type)
        type = 0100000;
    if (type != 0100000 && type != 0010000 && type != 0020000)
        return -EOPNOTSUPP;
    if (type == 0020000 && curproc->euid != 0)
        return -EPERM;
    return vfs_mknod(path, curproc->cwd, type | ((uint32_t)mode & ~curproc->cmask & 07777), (uint32_t)dev);
}

static long sys_priority(uint64_t which, int64_t who, int64_t prio, int set)
{
    int i, found = 0, best = 20;
    long err = 0;

    if (which > 2)
        return -EINVAL;
    if (!who)
        who = which == 0 ? curproc->pid : which == 1 ? curproc->pgid : (int64_t)curproc->uid;
    if (prio < -20)
        prio = -20;
    if (prio > 19)
        prio = 19;
    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = proc_slot(i);

        if (!p || p->state == P_UNUSED || p->state == P_ZOMBIE ||
            (which == 0 ? p->pid != who : which == 1 ? p->pgid != who : (int64_t)p->uid != who))
            continue;
        found = 1;
        if (!set) {
            if (p->nice < best)
                best = p->nice;
        } else if (curproc->euid && curproc->euid != p->uid && curproc->euid != p->euid) {
            err = -EPERM;
        } else if (curproc->euid && prio < p->nice) {
            err = -EACCES;
        } else {
            p->nice = (int)prio;
        }
    }
    if (!found)
        return -ESRCH;
    return set ? err : 20 - best;
}

static long sys_chroot(uint64_t path_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = copy_str_from_user(path, path_uva, sizeof(path));

    if (r < 0)
        return r;
    if (curproc->euid != 0)
        return -EPERM;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r < 0)
        return r;
    if (vn->type != VDIR)
        return -ENOTDIR;
    curproc->root = vn;
    return 0;
}

static long sys_getcwd(uint64_t buf_uva, uint64_t size)
{
    char path[PATH_MAX];
    long n = vfs_getpath(curproc->cwd, path, sizeof(path));

    if (n < 0)
        return n;
    if ((uint64_t)n + 1 > size)
        return -ERANGE;
    if (copy_to_user(buf_uva, path, (size_t)n + 1) < 0)
        return -EFAULT;
    return n + 1;
}

struct dirent_hdr {
    uint64_t d_ino;
    int64_t  d_off;
    uint16_t d_reclen;
    uint8_t  d_type;
};

#define DIRENT_NAME_OFF 19

_Static_assert(offsetof(struct dirent_hdr, d_type) == DIRENT_NAME_OFF - 1, "dirent_hdr layout");

static long sys_getdents64(uint64_t fd, uint64_t buf_uva, uint64_t count)
{
    struct file *f = fd_get((int)fd);
    char tmp[1024];
    size_t used = 0, cap = count < sizeof(tmp) ? count : sizeof(tmp);

    if (!f)
        return -EBADF;
    if (f->vn->type != VDIR)
        return -ENOTDIR;
    for (;;) {
        struct vnode *e;
        char name[NAME_MAX + 1];
        struct dirent_hdr h;
        size_t nlen, reclen;

        if (!vfs_readdir(f->vn, f->off, &e, name))
            break;
        nlen = strlen(name);
        reclen = (DIRENT_NAME_OFF + nlen + 1 + 7) & ~(size_t)7;
        if (used + reclen > cap) {
            if (!used)
                return -EINVAL;
            break;
        }
        h.d_ino = e->ino;
        h.d_off = (int64_t)f->off + 1;
        h.d_reclen = (uint16_t)reclen;
        h.d_type = e->type == VDIR ? 4 : e->type == VCHR ? 2 : e->type == VBLK ? 6 : e->type == VPIPE ? 1 : e->type == VLNK ? 10 : 8;
        memset(tmp + used, 0, reclen);
        memcpy(tmp + used, &h, DIRENT_NAME_OFF);
        memcpy(tmp + used + DIRENT_NAME_OFF, name, nlen + 1);
        used += reclen;
        f->off++;
    }
    if (used && copy_to_user(buf_uva, tmp, used) < 0)
        return -EFAULT;
    return (long)used;
}

struct sysinfo_out {
    int64_t  uptime;
    uint64_t loads[3];
    uint64_t totalram;
    uint64_t freeram;
    uint64_t sharedram;
    uint64_t bufferram;
    uint64_t totalswap;
    uint64_t freeswap;
    uint16_t procs;
    uint16_t pad;
    uint32_t pad2;
    uint64_t totalhigh;
    uint64_t freehigh;
    uint32_t mem_unit;
    char     reserved[4];
};

static long sys_sysinfo(uint64_t uva)
{
    struct sysinfo_out si;

    memset(&si, 0, sizeof(si));
    si.uptime = (int64_t)(pit_ticks() / pit_hz());
    si.totalram = pmm_total_pages() * PAGE_SIZE;
    si.freeram = pmm_free_pages() * PAGE_SIZE;
    si.totalswap = swap_total_bytes();
    si.freeswap = swap_free_bytes();
    si.procs = (uint16_t)proc_count();
    si.mem_unit = 1;
    return copy_to_user(uva, &si, sizeof(si));
}

static long sys_nanosleep(uint64_t req, uint64_t rem)
{
    struct { int64_t sec; int64_t nsec; } ts;
    uint64_t ticks, deadline, now, left, hz = pit_hz();
    int r = copy_from_user(&ts, req, sizeof(ts));

    if (r < 0)
        return r;
    if (ts.sec < 0 || ts.nsec < 0 || ts.nsec >= 1000000000L)
        return -EINVAL;
    if (ts.sec > 100000000L)
        ts.sec = 100000000L;
    ticks = (uint64_t)ts.sec * hz + ((uint64_t)ts.nsec * hz + 999999999UL) / 1000000000UL;
    deadline = pit_ticks() + ticks;
    if (!ticks)
        proc_yield();
    while ((now = pit_ticks()) < deadline) {
        if (sig_ready(curproc)) {
            left = deadline - now;
            ts.sec = (int64_t)(left / hz);
            ts.nsec = (int64_t)((left % hz) * (1000000000UL / hz));
            if (rem && copy_to_user(rem, &ts, sizeof(ts)) < 0)
                return -EFAULT;
            return -EINTR;
        }
        proc_sleep_ticks(deadline - now);
    }
    return 0;
}

long sys_poll(uint64_t, uint64_t, int);

/* poll with a signal mask swapped in atomically */
static long sys_ppoll(uint64_t fds, uint64_t nfds, int timeout_ms, uint64_t mask_uva)
{
    uint64_t m;
    long r;

    if (mask_uva) {
        if (copy_from_user(&m, mask_uva, sizeof(m)) < 0)
            return -EFAULT;
        sig_suspend_mask(curproc, m);
    }
    r = sys_poll(fds, nfds, timeout_ms);
    /* keep the temporary mask only if a handler has to run under it */
    if (mask_uva && r != -EINTR) {
        curproc->sig_mask = curproc->sig_saved_mask;
        curproc->sig_restore_mask = false;
    }
    return r;
}

static long sys_execve(struct trapframe *tf, uint64_t path_uva, uint64_t argv_uva, uint64_t envp_uva)
{
    char path[PATH_MAX];
    char **argv = NULL, **envp = NULL;
    struct exec_image img;
    const char *base;
    long r;
    int i;

    r = copy_str_from_user(path, path_uva, sizeof(path));
    if (r < 0)
        return r;
    r = copy_strv(argv_uva, &argv);
    if (r < 0)
        return r;
    r = copy_strv(envp_uva, &envp);
    if (r < 0) {
        free_strv(argv);
        return r;
    }

    r = exec_prepare(path, curproc->cwd, argv, envp, &img);
    free_strv(argv);
    free_strv(envp);
    if (r < 0)
        return r;

    exec_commit(curproc, &img, tf);
    base = path;
    for (i = 0; path[i]; i++)
        if (path[i] == '/')
            base = path + i + 1;
    memset(curproc->name, 0, sizeof(curproc->name));
    for (i = 0; i < 15 && base[i]; i++)
        curproc->name[i] = base[i];
    return 0;
}

static long user_path(uint64_t uva, char *buf)
{
    long r = copy_str_from_user(buf, uva, PATH_MAX);

    return r < 0 ? r : 0;
}

static long sys_mkdir(uint64_t path_uva, uint64_t mode)
{
    char path[PATH_MAX];
    long r = user_path(path_uva, path);

    return r < 0 ? r : vfs_mkdir(path, curproc->cwd, (uint32_t)mode & ~curproc->cmask & 01777);
}

static long sys_rmdir(uint64_t path_uva)
{
    char path[PATH_MAX];
    long r = user_path(path_uva, path);

    return r < 0 ? r : vfs_rmdir(path, curproc->cwd);
}

static long sys_unlink(uint64_t path_uva)
{
    char path[PATH_MAX];
    long r = user_path(path_uva, path);

    return r < 0 ? r : vfs_unlink(path, curproc->cwd);
}

static long sys_rename(uint64_t from_uva, uint64_t to_uva)
{
    char from[PATH_MAX], to[PATH_MAX];
    long r = user_path(from_uva, from);

    if (r < 0)
        return r;
    r = user_path(to_uva, to);
    return r < 0 ? r : vfs_rename(from, to, curproc->cwd);
}

static long sys_link(uint64_t from_uva, uint64_t to_uva)
{
    char from[PATH_MAX], to[PATH_MAX];
    long r = user_path(from_uva, from);

    if (r < 0)
        return r;
    r = user_path(to_uva, to);
    return r < 0 ? r : vfs_link(from, to, curproc->cwd);
}

static long sys_symlink(uint64_t target_uva, uint64_t path_uva)
{
    char target[PATH_MAX], path[PATH_MAX];
    long r = user_path(target_uva, target);

    if (r < 0)
        return r;
    r = user_path(path_uva, path);
    return r < 0 ? r : vfs_symlink(target, path, curproc->cwd);
}

static long sys_readlink(uint64_t path_uva, uint64_t buf_uva, uint64_t size)
{
    char path[PATH_MAX], tmp[PATH_MAX];
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    if (size > PATH_MAX)
        size = PATH_MAX;
    r = vfs_readlink(path, curproc->cwd, tmp, size);
    if (r <= 0)
        return r;
    return copy_to_user(buf_uva, tmp, (size_t)r) < 0 ? -EFAULT : r;
}

static long sys_truncate(uint64_t path_uva, int64_t len)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    if (len < 0)
        return -EINVAL;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r < 0)
        return r;
    if (vfs_perm(vn, VP_W) < 0)
        return -EACCES;
    return vfs_truncate(vn, (uint64_t)len);
}

static long sys_ftruncate(uint64_t fd, int64_t len)
{
    struct file *f = fd_get((int)fd);

    if (!f)
        return -EBADF;
    if ((f->flags & O_ACCMODE) == O_RDONLY || len < 0)
        return -EINVAL;
    return vfs_truncate(f->vn, (uint64_t)len);
}

static long sys_access(uint64_t path_uva, uint64_t mode)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    uint32_t euid = curproc->euid, egid = curproc->egid;

    if (r < 0)
        return r;
    if (mode & ~7UL)
        return -EINVAL;
    curproc->euid = curproc->uid;
    curproc->egid = curproc->gid;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r == 0 && mode)
        r = vfs_perm(vn, (int)mode);
    if (r == 0 && (mode & 1) && curproc->uid == 0 && vn->type != VDIR && !(vn->mode & 0111))
        r = -EACCES;
    curproc->euid = euid;
    curproc->egid = egid;
    return r;
}

struct kstat {
    uint64_t st_dev, st_ino, st_nlink;
    uint32_t st_mode, st_uid, st_gid, pad0;
    uint64_t st_rdev;
    int64_t  st_size, st_blksize, st_blocks;
    uint64_t atime, atime_ns, mtime, mtime_ns, ctime, ctime_ns;
    int64_t  unused[3];
};

static long put_stat(struct vnode *vn, uint64_t st_uva)
{
    struct kstat st;
    uint32_t mode = vn->mode;

    memset(&st, 0, sizeof(st));
    if (!mode)
        mode = vn->type == VDIR ? 040755 : vn->type == VCHR ? 020620 : vn->type == VBLK ? 060660 :
               vn->type == VPIPE ? 010600 : 0100644;
    st.st_ino = vn->ino;
    st.st_rdev = vn->rdev;
    st.st_nlink = vn->nlink ? vn->nlink : 1;
    st.st_mode = mode;
    st.st_uid = vn->uid;
    st.st_gid = vn->gid;
    st.st_size = (int64_t)vn->size;
    st.st_blksize = 4096;
    st.st_blocks = (int64_t)((vn->size + 511) / 512);
    st.atime = st.mtime = st.ctime = vn->mtime;
    return copy_to_user(st_uva, &st, sizeof(st)) < 0 ? -EFAULT : 0;
}

static long sys_stat(uint64_t path_uva, uint64_t st_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = vfs_lookup(path, curproc->cwd, &vn);
    return r < 0 ? r : put_stat(vn, st_uva);
}

static long sys_lstat(uint64_t path_uva, uint64_t st_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = vfs_lookup_nofollow(path, curproc->cwd, &vn);
    return r < 0 ? r : put_stat(vn, st_uva);
}

static long sys_fstat(uint64_t fd, uint64_t st_uva)
{
    struct file *f = fd_get((int)fd);

    return f ? put_stat(f->vn, st_uva) : -EBADF;
}

struct kstatfs {
    int64_t  f_type;
    uint64_t f_bsize, f_blocks, f_bfree, f_bavail, f_files, f_ffree;
    int32_t  f_fsid[2];
    int64_t  f_namelen, f_frsize, f_flags, f_spare[4];
};

static long sys_statfs(uint64_t path_uva, uint64_t buf_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    struct vstatfs v;
    struct kstatfs k;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r < 0)
        return r;
    r = vfs_statfs(vn, &v);
    if (r < 0)
        return r;
    memset(&k, 0, sizeof(k));
    k.f_type = 0x4C454D4F;
    k.f_bsize = k.f_frsize = v.bsize;
    k.f_blocks = v.blocks;
    k.f_bfree = k.f_bavail = v.bfree;
    k.f_files = v.files;
    k.f_ffree = v.ffree;
    k.f_namelen = v.namelen;
    return copy_to_user(buf_uva, &k, sizeof(k)) < 0 ? -EFAULT : 0;
}

static long sys_uname(uint64_t uva)
{
    char u[6][65];
    const char *const f[6] = { "Nirmala", hostname, NIRMALA_VERSION, "NirmalaSYS " NIRMALA_CODENAME, "x86_64", "" };
    int i, j;

    memset(u, 0, sizeof(u));
    for (i = 0; i < 6; i++)
        for (j = 0; f[i][j]; j++)
            u[i][j] = f[i][j];
    return copy_to_user(uva, u, sizeof(u)) < 0 ? -EFAULT : 0;
}

static long sys_kill(int64_t pid, int64_t sig)
{
    if (sig < 0 || sig > 31)
        return -EINVAL;
    if (pid == 0)
        return proc_kill_pgrp(curproc->pgid ? curproc->pgid : curproc->pid, (int)sig);
    if (pid < -1)
        return proc_kill_pgrp((int)-pid, (int)sig);
    if (pid <= 1)
        return -EPERM;
    return proc_kill((int)pid, (int)sig);
}

struct ktimespec {
    int64_t tv_sec, tv_nsec;
};

static long sys_clock_gettime(uint64_t clk, uint64_t ts_uva)
{
    struct ktimespec ts;
    uint64_t sec;
    uint32_t nsec;

    if (clk == 0 || clk == 5 || clk == 8) {
        wall_time(&sec, &nsec);
    } else if (clk == 1 || clk == 4 || clk == 6 || clk == 7) {
        sec = pit_ticks() / pit_hz();
        nsec = (uint32_t)((pit_ticks() % pit_hz()) * (1000000000UL / pit_hz()));
    } else {
        return -EINVAL;
    }
    ts.tv_sec = (int64_t)sec;
    ts.tv_nsec = nsec;
    return copy_to_user(ts_uva, &ts, sizeof(ts)) < 0 ? -EFAULT : 0;
}

static long sys_time(uint64_t t_uva)
{
    int64_t t = (int64_t)wall_seconds();

    if (t_uva && copy_to_user(t_uva, &t, sizeof(t)) < 0)
        return -EFAULT;
    return t;
}

static long sys_gettimeofday(uint64_t tv_uva)
{
    int64_t tv[2];
    uint64_t sec;
    uint32_t nsec;

    wall_time(&sec, &nsec);
    tv[0] = (int64_t)sec;
    tv[1] = nsec / 1000;
    return tv_uva && copy_to_user(tv_uva, tv, sizeof(tv)) < 0 ? -EFAULT : 0;
}

static long sys_utime(uint64_t path_uva, uint64_t times_uva)
{
    char path[PATH_MAX];
    struct vnode *vn;
    int64_t t[2];
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = vfs_lookup(path, curproc->cwd, &vn);
    if (r < 0)
        return r;
    if (curproc->euid != 0 && curproc->euid != vn->uid && (times_uva || vfs_perm(vn, VP_W) < 0))
        return -EPERM;
    if (times_uva) {
        if (copy_from_user(t, times_uva, sizeof(t)) < 0)
            return -EFAULT;
    } else {
        t[1] = (int64_t)wall_seconds();
    }
    return vfs_utime(vn, (uint32_t)t[1]);
}

static long sys_setuid_gid(uint64_t id, int is_gid)
{
    uint32_t *r = is_gid ? &curproc->gid : &curproc->uid;
    uint32_t *e = is_gid ? &curproc->egid : &curproc->euid;
    uint32_t *sv = is_gid ? &curproc->sgid : &curproc->suid;
    uint32_t v = (uint32_t)id;

    if (curproc->euid == 0) {
        *r = *e = *sv = v;
        return 0;
    }
    if (v != *r && v != *sv)
        return -EPERM;
    *e = v;
    return 0;
}

/* -1 leaves an id alone. Without privilege each new id must be one already held. */
static long sys_setres(uint64_t rid, uint64_t eid, uint64_t sid, int is_gid)
{
    uint32_t *slot[3] = { is_gid ? &curproc->gid : &curproc->uid,
                          is_gid ? &curproc->egid : &curproc->euid,
                          is_gid ? &curproc->sgid : &curproc->suid };
    uint32_t want[3] = { (uint32_t)rid, (uint32_t)eid, (uint32_t)sid };
    int i;

    for (i = 0; i < 3; i++)
        if (curproc->euid != 0 && want[i] != (uint32_t)-1 &&
            want[i] != *slot[0] && want[i] != *slot[1] && want[i] != *slot[2])
            return -EPERM;
    for (i = 0; i < 3; i++)
        if (want[i] != (uint32_t)-1)
            *slot[i] = want[i];
    return 0;
}

static long sys_getgroups(uint64_t size, uint64_t list_uva)
{
    int n = curproc->ngroups;

    if ((int)size < 0)
        return -EINVAL;
    if (!size)
        return n;
    if ((int)size < n)
        return -EINVAL;
    if (n && copy_to_user(list_uva, curproc->groups, (size_t)n * sizeof(uint32_t)) < 0)
        return -EFAULT;
    return n;
}

static long sys_setgroups(uint64_t n, uint64_t list_uva)
{
    uint32_t tmp[NGROUPS_MAX];

    if (curproc->euid != 0)
        return -EPERM;
    if (n > NGROUPS_MAX)
        return -EINVAL;
    if (n && copy_from_user(tmp, list_uva, n * sizeof(uint32_t)) < 0)
        return -EFAULT;
    memcpy(curproc->groups, tmp, n * sizeof(uint32_t));
    curproc->ngroups = (int)n;
    return 0;
}

static long sys_clock_settime(uint64_t clk, uint64_t ts_uva)
{
    struct ktimespec ts;

    if (clk != 0)
        return -EINVAL;
    if (curproc->euid != 0)
        return -EPERM;
    if (copy_from_user(&ts, ts_uva, sizeof(ts)) < 0)
        return -EFAULT;
    if (ts.tv_sec < 0 || ts.tv_nsec < 0 || ts.tv_nsec >= 1000000000L)
        return -EINVAL;
    wall_set((uint64_t)ts.tv_sec);
    return 0;
}

static long sys_chown_path(uint64_t path_uva, int64_t uid, int64_t gid, int follow)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = follow ? vfs_lookup(path, curproc->cwd, &vn)
               : vfs_lookup_nofollow(path, curproc->cwd, &vn);
    return r < 0 ? r : vfs_chattr(vn, -1, uid, gid);
}

static long sys_chmod_path(uint64_t path_uva, uint64_t mode)
{
    char path[PATH_MAX];
    struct vnode *vn;
    long r = user_path(path_uva, path);

    if (r < 0)
        return r;
    r = vfs_lookup(path, curproc->cwd, &vn);
    return r < 0 ? r : vfs_chattr(vn, (int32_t)(mode & 07777), -1, -1);
}

static long sys_sethostname(uint64_t name_uva, uint64_t len)
{
    char tmp[65];

    if (curproc->euid != 0)
        return -EPERM;
    if (len == 0 || len > 64)
        return -EINVAL;
    if (copy_from_user(tmp, name_uva, len) < 0)
        return -EFAULT;
    tmp[len] = 0;
    memcpy(hostname, tmp, len + 1);
    return 0;
}

#define LINUX_REBOOT_MAGIC1 0xfee1dead
#define LINUX_REBOOT_MAGIC2 672274793

static long sys_reboot(uint64_t magic1, uint64_t magic2, uint64_t cmd)
{
    if (curproc->euid != 0)
        return -EPERM;
    if ((uint32_t)magic1 != LINUX_REBOOT_MAGIC1 || (uint32_t)magic2 != LINUX_REBOOT_MAGIC2)
        return -EINVAL;
    switch ((uint32_t)cmd) {
    case 0x01234567: power_restart();
    case 0x4321FEDC: power_off();
    case 0xCDEF0123: power_halt();
    default:         return -EINVAL;
    }
}

static long sys_netset(uint64_t uva)
{
    struct netinfo ni;

    if (curproc->euid != 0)
        return -EPERM;
    if (copy_from_user(&ni, uva, sizeof(ni)) < 0)
        return -EFAULT;
    return net_set_static(ni.ip, ni.mask, ni.gw, ni.dns);
}

static long sys_setkeymap(uint64_t name_uva)
{
    char name[16];
    long r;

    if (curproc->euid != 0)
        return -EPERM;
    r = copy_str_from_user(name, name_uva, sizeof(name));
    return r < 0 ? r : kbd_set_map(name);
}

static long swap_target(uint64_t path_uva, struct blkdrv **drv, uint64_t *start, uint64_t *nsect,
                        const char **name)
{
    char spec[96];
    long n;

    if (curproc->euid != 0)
        return -EPERM;
    n = copy_str_from_user(spec, path_uva, sizeof(spec));
    if (n < 0)
        return n;
    if (!devfs_resolve_root(spec, drv, start, nsect, name))
        return -ENOENT;
    return 0;
}

static long sys_swapon(uint64_t path_uva, uint64_t flags)
{
    struct blkdrv *drv;
    uint64_t start, nsect;
    const char *name;
    long r;

    (void)flags;
    r = swap_target(path_uva, &drv, &start, &nsect, &name);
    return r < 0 ? r : swap_on(drv, start, nsect, name);
}

static long sys_swapoff(uint64_t path_uva)
{
    struct blkdrv *drv;
    uint64_t start, nsect;
    const char *name;
    long r;

    r = swap_target(path_uva, &drv, &start, &nsect, &name);
    return r < 0 ? r : swap_off(drv, start);
}

long sys_socket(uint64_t, uint64_t, uint64_t);
long sys_connect(uint64_t, uint64_t, uint64_t);
long sys_bind(uint64_t, uint64_t, uint64_t);
long sys_sendmsg(uint64_t, uint64_t);
long sys_recvmsg(uint64_t, uint64_t);
long sys_sendto(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
long sys_recvfrom(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
long sys_netinfo(uint64_t);
long sys_shutdown(uint64_t, uint64_t);
long sys_getsockname(uint64_t, uint64_t, uint64_t);
long sys_getpeername(uint64_t, uint64_t, uint64_t);
long sys_setsockopt(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
long sys_getsockopt(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
long sys_poll(uint64_t, uint64_t, int);
long sys_listen(uint64_t, uint64_t);
long sys_accept4(uint64_t, uint64_t, uint64_t, uint64_t);
long sys_socketpair(uint64_t, uint64_t, uint64_t, uint64_t);

void syscall_dispatch(struct trapframe *tf)
{
    long r, nr = (long)tf->rax;

    bkl_lock();
    switch (tf->rax) {
    case SYS_read:        r = sys_read(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_write:       r = sys_write(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_open:        r = sys_open(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_creat:       r = sys_open(tf->rdi, O_WRONLY | O_CREAT | O_TRUNC, tf->rsi); break;
    case SYS_pread64:     r = sys_prw(tf->rdi, tf->rsi, tf->rdx, (int64_t)tf->r10, 0); break;
    case SYS_pwrite64:    r = sys_prw(tf->rdi, tf->rsi, tf->rdx, (int64_t)tf->r10, 1); break;
    case SYS_getgroups:   r = sys_getgroups(tf->rdi, tf->rsi); break;
    case SYS_setgroups:   r = sys_setgroups(tf->rdi, tf->rsi); break;
    case SYS_clock_settime: r = sys_clock_settime(tf->rdi, tf->rsi); break;
    case SYS_chroot:      r = sys_chroot(tf->rdi); break;
    case SYS_flock: {
        struct file *ff = fd_get((int)tf->rdi);

        r = ff ? file_lock(ff, (int)tf->rsi) : -EBADF;
        break;
    }
    case SYS_brk:         r = proc_brk(curproc, tf->rdi); break;
    case SYS_mmap:        r = sys_mmap(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8, tf->r9); break;
    case SYS_munmap:      r = sys_munmap(tf->rdi, tf->rsi); break;
    case SYS_mprotect:    r = sys_mprotect(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_clock_gettime: r = sys_clock_gettime(tf->rdi, tf->rsi); break;
    case SYS_time:        r = sys_time(tf->rdi); break;
    case SYS_gettimeofday: r = sys_gettimeofday(tf->rdi); break;
    case SYS_utime:       r = sys_utime(tf->rdi, tf->rsi); break;
    case SYS_stat:        r = sys_stat(tf->rdi, tf->rsi); break;
    case SYS_lstat:       r = sys_lstat(tf->rdi, tf->rsi); break;
    case SYS_symlink:     r = sys_symlink(tf->rdi, tf->rsi); break;
    case SYS_readlink:    r = sys_readlink(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_fstat:       r = sys_fstat(tf->rdi, tf->rsi); break;
    case SYS_access:      r = sys_access(tf->rdi, tf->rsi); break;
    case SYS_kill:        r = sys_kill((int64_t)tf->rdi, (int64_t)tf->rsi); break;
    case SYS_rt_sigaction: r = sys_sigaction(tf->rdi, tf->rsi, tf->rdx, tf->r10); break;
    case SYS_rt_sigprocmask: r = sys_sigprocmask(tf->rdi, tf->rsi, tf->rdx, tf->r10); break;
    case SYS_rt_sigsuspend: r = sys_sigsuspend(tf->rdi, tf->rsi); break;
    case SYS_rt_sigpending: r = sys_sigpending(tf->rdi, tf->rsi); break;
    case SYS_pause:       r = sys_pause(); break;
    case SYS_ppoll:       r = sys_ppoll(tf->rdi, tf->rsi, (int)tf->rdx, tf->r10); break;
    case SYS_rt_sigreturn: r = sys_sigreturn(tf); break;
    case SYS_setpgid:     r = sys_setpgid((int64_t)tf->rdi, (int64_t)tf->rsi); break;
    case SYS_getpgrp:     r = sys_getpgid(0); break;
    case SYS_getpgid:     r = sys_getpgid((int64_t)tf->rdi); break;
    case SYS_getsid:      r = sys_getsid((int64_t)tf->rdi); break;
    case SYS_alarm:       r = sys_alarm(tf->rdi); break;
    case SYS_setitimer:   r = sys_setitimer((int)tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_times:       r = sys_times(tf->rdi); break;
    case SYS_mknod:       r = sys_mknod(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_getpriority: r = sys_priority(tf->rdi, (int64_t)tf->rsi, 0, 0); break;
    case SYS_setpriority: r = sys_priority(tf->rdi, (int64_t)tf->rsi, (int32_t)tf->rdx, 1); break;
    case SYS_uname:       r = sys_uname(tf->rdi); break;
    case SYS_getrandom:   r = sys_getrandom(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS___sysctl:    r = sys_sysctl(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8, tf->r9, hostname); break;
    case SYS_truncate:    r = sys_truncate(tf->rdi, (int64_t)tf->rsi); break;
    case SYS_ftruncate:   r = sys_ftruncate(tf->rdi, (int64_t)tf->rsi); break;
    case SYS_rename:      r = sys_rename(tf->rdi, tf->rsi); break;
    case SYS_mkdir:       r = sys_mkdir(tf->rdi, tf->rsi); break;
    case SYS_rmdir:       r = sys_rmdir(tf->rdi); break;
    case SYS_unlink:      r = sys_unlink(tf->rdi); break;
    case SYS_link:        r = sys_link(tf->rdi, tf->rsi); break;
    case SYS_statfs:      r = sys_statfs(tf->rdi, tf->rsi); break;
    case SYS_chmod:       r = sys_chmod_path(tf->rdi, tf->rsi); break;
    case SYS_fchmod: {
        struct file *ff = fd_get((int)tf->rdi);

        r = ff ? vfs_chattr(ff->vn, (int32_t)(tf->rsi & 07777), -1, -1) : -EBADF;
        break;
    }
    case SYS_chown:       r = sys_chown_path(tf->rdi, (int32_t)tf->rsi, (int32_t)tf->rdx, 1); break;
    case SYS_lchown:      r = sys_chown_path(tf->rdi, (int32_t)tf->rsi, (int32_t)tf->rdx, 0); break;
    case SYS_fchown: {
        struct file *ff = fd_get((int)tf->rdi);

        r = ff ? vfs_chattr(ff->vn, -1, (int32_t)tf->rsi, (int32_t)tf->rdx) : -EBADF;
        break;
    }
    case SYS_getuid:      r = curproc->uid; break;
    case SYS_geteuid:     r = curproc->euid; break;
    case SYS_getgid:      r = curproc->gid; break;
    case SYS_getegid:     r = curproc->egid; break;
    case SYS_setresuid:   r = sys_setres(tf->rdi, tf->rsi, tf->rdx, 0); break;
    case SYS_setresgid:   r = sys_setres(tf->rdi, tf->rsi, tf->rdx, 1); break;
    case SYS_setuid:      r = sys_setuid_gid(tf->rdi, 0); break;
    case SYS_setgid:      r = sys_setuid_gid(tf->rdi, 1); break;
    case SYS_sethostname: r = sys_sethostname(tf->rdi, tf->rsi); break;
    case SYS_swapon:      r = sys_swapon(tf->rdi, tf->rsi); break;
    case SYS_swapoff:     r = sys_swapoff(tf->rdi); break;
    case SYS_reboot:      r = sys_reboot(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_netset:      r = sys_netset(tf->rdi); break;
    case SYS_setkeymap:   r = sys_setkeymap(tf->rdi); break;
    case SYS_fsync:
    case SYS_sync:        r = blk_sync_all(); break;
    case SYS_umask:       r = sys_umask(tf->rdi); break;
    case SYS_fcntl:       r = sys_fcntl(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_fchdir:      r = sys_fchdir(tf->rdi); break;
    case SYS_setsid:      curproc->sid = curproc->pgid = curproc->pid; curproc->ctty = NULL; r = curproc->pid; break;
    case SYS_close:       r = sys_close(tf->rdi); break;
    case SYS_ioctl:       r = sys_ioctl(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_lseek:       r = sys_lseek(tf->rdi, (int64_t)tf->rsi, tf->rdx); break;
    case SYS_getpid:      r = curproc->pid; break;
    case SYS_sysinfo:     r = sys_sysinfo(tf->rdi); break;
    case SYS_getppid:     r = curproc->ppid; break;
    case SYS_fork:        r = proc_fork(tf); break;
    case SYS_pipe:        r = sys_pipe(tf->rdi); break;
    case SYS_dup:         r = sys_dup(tf->rdi); break;
    case SYS_dup2:        r = sys_dup2(tf->rdi, tf->rsi); break;
    case SYS_wait4:       r = sys_wait4((int64_t)tf->rdi, tf->rsi, (int)tf->rdx); break;
    case SYS_chdir:       r = sys_chdir(tf->rdi); break;
    case SYS_getcwd:      r = sys_getcwd(tf->rdi, tf->rsi); break;
    case SYS_getdents64:  r = sys_getdents64(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_sched_yield: proc_yield(); r = 0; break;
    case SYS_nanosleep:   r = sys_nanosleep(tf->rdi, tf->rsi); break;
    case SYS_socket:      r = sys_socket(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_connect:     r = sys_connect(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_bind:        r = sys_bind(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_sendmsg:     r = sys_sendmsg(tf->rdi, tf->rsi); break;
    case SYS_recvmsg:     r = sys_recvmsg(tf->rdi, tf->rsi); break;
    case SYS_sendto:      r = sys_sendto(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8, tf->r9); break;
    case SYS_recvfrom:    r = sys_recvfrom(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8, tf->r9); break;
    case SYS_netinfo:     r = sys_netinfo(tf->rdi); break;
    case SYS_shutdown:    r = sys_shutdown(tf->rdi, tf->rsi); break;
    case SYS_getsockname: r = sys_getsockname(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_getpeername: r = sys_getpeername(tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_setsockopt:  r = sys_setsockopt(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8); break;
    case SYS_getsockopt:  r = sys_getsockopt(tf->rdi, tf->rsi, tf->rdx, tf->r10, tf->r8); break;
    case SYS_listen:      r = sys_listen(tf->rdi, tf->rsi); break;
    case SYS_accept:      r = sys_accept4(tf->rdi, tf->rsi, tf->rdx, 0); break;
    case SYS_accept4:     r = sys_accept4(tf->rdi, tf->rsi, tf->rdx, tf->r10); break;
    case SYS_socketpair:  r = sys_socketpair(tf->rdi, tf->rsi, tf->rdx, tf->r10); break;
    case SYS_poll:        r = sys_poll(tf->rdi, tf->rsi, (int)tf->rdx); break;
    case SYS_execve:      r = sys_execve(tf, tf->rdi, tf->rsi, tf->rdx); break;
    case SYS_exit:        proc_exit((int)tf->rdi);
    default:              r = -ENOSYS; break;
    }
    tf->rax = (uint64_t)r;
    if (curproc->sig_pending || curproc->sig_restore_mask)
        sig_deliver(tf, r == -EINTR ? nr : -1);
}
