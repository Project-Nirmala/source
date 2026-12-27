#include <net.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <vfs.h>
#include <uaccess.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/termios.h>

struct sockaddr_in {
    uint16_t family, port;
    uint32_t addr;
    uint8_t  zero[8];
};

#define SOCK_NONBLOCK_FLAG 04000
#define SOCK_CLOEXEC_FLAG  02000000
#define SOL_SOCKET_LEVEL   1
#define SO_RCVTIMEO_OPT    20
#define SO_SNDTIMEO_OPT    21
#define SO_LINGER_OPT      13

long unix_socket(uint64_t type);
int unix_is(struct vnode *vn);
long unix_bind(struct vnode *vn, uint64_t uva, uint64_t len);
long unix_listen(struct vnode *vn, uint64_t backlog);
long unix_connect(struct vnode *vn, uint64_t uva, uint64_t len);
long unix_accept(struct vnode *vn, uint64_t addr_uva, uint64_t len_uva, uint64_t flags);
long unix_shutdown(struct vnode *vn, uint64_t how);
long unix_name(struct vnode *vn, uint64_t addr_uva, uint64_t len_uva, int peer);
long unix_getsockopt(struct vnode *vn, uint64_t level, uint64_t opt, uint64_t val_uva, uint64_t len_uva);
long unix_socketpair(uint64_t type, uint64_t sv_uva);
long unix_send(struct vnode *vn, uint64_t uva, uint64_t n);
long unix_recv(struct vnode *vn, uint64_t uva, uint64_t n);
long unix_sendmsg(struct vnode *vn, uint64_t uva);
long unix_recvmsg(struct vnode *vn, uint64_t uva);

static struct vnode *unix_vn(uint64_t fd)
{
    struct file *f = fd_get((int)fd);

    return f && unix_is(f->vn) ? f->vn : NULL;
}

static long sk_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    (void)off;
    return sock_recv(vn->priv, buf, n, NULL, NULL, 0);
}

static long sk_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)off;
    return sock_send(vn->priv, buf, n, 0, 0, 0);
}

static void sk_release(struct vnode *vn)
{
    sock_free(vn->priv);
    kfree(vn);
}

static long sk_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    int v;

    switch (req) {
    case FIONBIO:
        if (copy_from_user(&v, arg, sizeof(v)) < 0)
            return -EFAULT;
        sock_set_nonblock(vn->priv, v != 0);
        return 0;
    case FIONREAD:
        v = sock_avail(vn->priv);
        return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
    default:
        return -ENOTTY;
    }
}

static int sk_poll(struct vnode *vn, int events)
{
    return sock_poll(vn->priv, events);
}

static void sk_setfl(struct vnode *vn, int flags)
{
    sock_set_nonblock(vn->priv, (flags & O_NONBLOCK) != 0);
}

static const struct vnops sock_ops = {
    .read = sk_read,
    .write = sk_write,
    .ioctl = sk_ioctl,
    .release = sk_release,
    .poll = sk_poll,
    .setfl = sk_setfl,
};

int sock_is_inet(const struct vnode *vn)
{
    return vn && vn->ops && vn->ops->poll == sk_poll;
}

static struct sock *get_sock(uint64_t fd)
{
    struct file *f = fd_get((int)fd);

    return f && f->vn->ops == &sock_ops ? f->vn->priv : NULL;
}

static struct sock *get_sock_err(uint64_t fd, long *err)
{
    struct file *f = fd_get((int)fd);

    if (!f) {
        *err = -EBADF;
        return NULL;
    }
    if (f->vn->ops != &sock_ops) {
        *err = -ENOTSOCK;
        return NULL;
    }
    return f->vn->priv;
}

static long put_addr(uint64_t addr_uva, uint64_t len_uva, uint32_t a, uint16_t p)
{
    struct sockaddr_in sa;
    uint32_t cap, l = sizeof(sa);

    if (!addr_uva || !len_uva || copy_from_user(&cap, len_uva, sizeof(cap)) < 0)
        return -EFAULT;
    memset(&sa, 0, sizeof(sa));
    sa.family = 2;
    sa.port = bswap16(p);
    sa.addr = bswap32(a);
    if (copy_to_user(addr_uva, &sa, cap < l ? cap : l) < 0 ||
        copy_to_user(len_uva, &l, sizeof(l)) < 0)
        return -EFAULT;
    return 0;
}

static long get_addr(uint64_t uva, uint64_t len, uint32_t *addr, uint16_t *port)
{
    struct sockaddr_in sa;

    if (len < 8)
        return -EINVAL;
    if (copy_from_user(&sa, uva, 8) < 0)
        return -EFAULT;
    if (sa.family != 2)
        return -EAFNOSUPPORT;
    *port = bswap16(sa.port);
    *addr = bswap32(sa.addr);
    return 0;
}

static long sock_install(struct sock *s, uint64_t tflags)
{
    struct vnode *vn = kzalloc(sizeof(*vn));
    struct file *f;
    int fd;

    if (!vn) {
        sock_free(s);
        return -ENOMEM;
    }
    vn->type = VCHR;
    vn->ops = &sock_ops;
    vn->priv = s;
    vn->nlink = 1;
    vn->mode = 0666;
    vn->ino = vfs_next_ino();
    memcpy(vn->name, "socket", 7);
    f = file_new(vn, O_RDWR);
    if (!f) {
        sock_free(s);
        kfree(vn);
        return -ENOMEM;
    }
    if (tflags & SOCK_NONBLOCK_FLAG) {
        f->flags |= O_NONBLOCK;
        sock_set_nonblock(s, 1);
    }
    fd = fd_install(curproc, f);
    if (fd < 0)
        file_unref(f);
    else if (tflags & SOCK_CLOEXEC_FLAG)
        curproc->fdflags[fd] = FD_CLOEXEC;
    return fd;
}

long sys_socket(uint64_t domain, uint64_t type, uint64_t proto)
{
    struct sock *s;
    long r;

    (void)proto;
    if (domain == 1)
        return unix_socket(type);
    if (domain != 2)
        return -EAFNOSUPPORT;
    if ((type & ~(uint64_t)(0xF | SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG)) != 0)
        return -EINVAL;
    if ((type & 0xF) < 1 || (type & 0xF) > 3)
        return -EPROTONOSUPPORT;
    r = net_up();
    if (r < 0)
        return r;
    s = sock_new((int)(type & 0xF));
    if (!s)
        return -ENOMEM;
    return sock_install(s, type & (SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG));
}

long sys_connect(uint64_t fd, uint64_t addr_uva, uint64_t len)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_connect(uv, addr_uva, len);
    struct sock *s = get_sock(fd);
    uint32_t a;
    uint16_t p;
    long r;

    if (!s)
        return -EBADF;
    r = get_addr(addr_uva, len, &a, &p);
    return r < 0 ? r : sock_connect(s, a, p);
}

long sys_bind(uint64_t fd, uint64_t addr_uva, uint64_t len)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_bind(uv, addr_uva, len);
    struct sock *s = get_sock(fd);
    uint32_t a;
    uint16_t p;
    long r;

    if (!s)
        return -EBADF;
    r = get_addr(addr_uva, len, &a, &p);
    if (r < 0)
        return r;
    if (p && p < 1024 && curproc->euid != 0)
        return -EACCES;
    return sock_bind(s, a, p);
}

long sys_sendmsg(uint64_t fd, uint64_t msg)
{
    struct vnode *uv = unix_vn(fd);

    return uv ? unix_sendmsg(uv, msg) : -EOPNOTSUPP;
}

long sys_recvmsg(uint64_t fd, uint64_t msg)
{
    struct vnode *uv = unix_vn(fd);

    return uv ? unix_recvmsg(uv, msg) : -EOPNOTSUPP;
}

long sys_sendto(uint64_t fd, uint64_t buf, uint64_t n, uint64_t flags, uint64_t addr_uva, uint64_t alen)
{
    struct vnode *uv = unix_vn(fd);

    if (uv) {
        (void)flags;
        (void)addr_uva;
        (void)alen;
        return unix_send(uv, buf, n);
    }
    struct sock *s = get_sock(fd);
    uint8_t tmp[1500];
    uint32_t a = 0;
    uint16_t p = 0;

    if (!s)
        return -EBADF;
    if (sock_type(s) == 1) {
        uint64_t done = 0;

        while (done < n) {
            size_t c = n - done < sizeof(tmp) ? n - done : sizeof(tmp);
            long r;

            if ((flags & SKM_DONTWAIT) && !(sock_poll(s, POLLOUT) & POLLOUT))
                return done ? (long)done : -EAGAIN;
            if (copy_from_user(tmp, buf + done, c) < 0)
                return done ? (long)done : -EFAULT;
            r = sock_send(s, tmp, c, 0, 0, 0);
            if (r < 0)
                return done ? (long)done : r;
            done += (uint64_t)r;
            if ((size_t)r < c)
                break;
        }
        return (long)done;
    }
    if (n > sizeof(tmp))
        n = sizeof(tmp);
    if (addr_uva) {
        long r = get_addr(addr_uva, alen, &a, &p);

        if (r < 0)
            return r;
    }
    if (copy_from_user(tmp, buf, n) < 0)
        return -EFAULT;
    return sock_send(s, tmp, n, a, p, addr_uva != 0);
}

long sys_recvfrom(uint64_t fd, uint64_t buf, uint64_t n, uint64_t flags, uint64_t addr_uva, uint64_t alen_uva)
{
    struct vnode *uv = unix_vn(fd);

    if (uv) {
        (void)flags;
        (void)addr_uva;
        (void)alen_uva;
        return unix_recv(uv, buf, n);
    }
    struct sock *s = get_sock(fd);
    uint8_t tmp[1500];
    uint32_t a = 0;
    uint16_t p = 0;
    long r;

    if (!s)
        return -EBADF;
    if (n > sizeof(tmp))
        n = sizeof(tmp);
    r = sock_recv(s, tmp, n, &a, &p, (int)flags & (SKM_PEEK | SKM_DONTWAIT));
    if (r < 0)
        return r;
    if (copy_to_user(buf, tmp, (size_t)r) < 0)
        return -EFAULT;
    if (addr_uva) {
        struct sockaddr_in sa;
        uint32_t l = 16;

        memset(&sa, 0, sizeof(sa));
        sa.family = 2;
        sa.port = bswap16(p);
        sa.addr = bswap32(a);
        if (copy_to_user(addr_uva, &sa, sizeof(sa)) < 0 ||
            (alen_uva && copy_to_user(alen_uva, &l, 4) < 0))
            return -EFAULT;
    }
    return r;
}

long sys_netinfo(uint64_t uva)
{
    struct netinfo ni;
    long r = net_up();

    if (r < 0)
        return r;
    net_info(&ni);
    return copy_to_user(uva, &ni, sizeof(ni)) < 0 ? -EFAULT : 0;
}

long sys_shutdown(uint64_t fd, uint64_t how)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_shutdown(uv, how);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);

    return s ? sock_shutdown(s, (int)how) : e;
}

long sys_getsockname(uint64_t fd, uint64_t addr_uva, uint64_t len_uva)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_name(uv, addr_uva, len_uva, 0);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);
    uint32_t a;
    uint16_t p;

    if (!s)
        return e;
    e = sock_name(s, 0, &a, &p);
    return e < 0 ? e : put_addr(addr_uva, len_uva, a, p);
}

long sys_getpeername(uint64_t fd, uint64_t addr_uva, uint64_t len_uva)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_name(uv, addr_uva, len_uva, 1);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);
    uint32_t a;
    uint16_t p;

    if (!s)
        return e;
    e = sock_name(s, 1, &a, &p);
    return e < 0 ? e : put_addr(addr_uva, len_uva, a, p);
}

long sys_setsockopt(uint64_t fd, uint64_t level, uint64_t opt, uint64_t val_uva, uint64_t len)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return 0;
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);
    int v = 0;

    if (!s)
        return e;
    if (level == SOL_SOCKET_LEVEL && (opt == SO_RCVTIMEO_OPT || opt == SO_SNDTIMEO_OPT)) {
        struct { int64_t sec, usec; } tv;
        int64_t ms;

        if (len < sizeof(tv))
            return -EINVAL;
        if (copy_from_user(&tv, val_uva, sizeof(tv)) < 0)
            return -EFAULT;
        if (tv.sec < 0 || tv.usec < 0 || tv.usec >= 1000000)
            return -EDOM;
        ms = tv.sec * 1000 + tv.usec / 1000;
        if (ms == 0 && tv.usec > 0)
            ms = 1;
        v = ms > 0x7FFFFFFF ? 0x7FFFFFFF : (int)ms;
    } else if (level == SOL_SOCKET_LEVEL && opt == SO_LINGER_OPT) {
        if (len < 8)
            return -EINVAL;
    } else {
        if (len < sizeof(v))
            return -EINVAL;
        if (copy_from_user(&v, val_uva, sizeof(v)) < 0)
            return -EFAULT;
    }
    return sock_setopt(s, (int)level, (int)opt, v);
}

long sys_getsockopt(uint64_t fd, uint64_t level, uint64_t opt, uint64_t val_uva, uint64_t len_uva)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_getsockopt(uv, level, opt, val_uva, len_uva);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);
    uint8_t out[16];
    uint32_t cap, n = sizeof(int);
    int v;

    if (!s)
        return e;
    if (!len_uva || copy_from_user(&cap, len_uva, sizeof(cap)) < 0)
        return -EFAULT;
    e = sock_getopt(s, (int)level, (int)opt, &v);
    if (e < 0)
        return e;
    memset(out, 0, sizeof(out));
    if (level == SOL_SOCKET_LEVEL && (opt == SO_RCVTIMEO_OPT || opt == SO_SNDTIMEO_OPT)) {
        int64_t tv[2];

        tv[0] = (uint32_t)v / 1000;
        tv[1] = (int64_t)((uint32_t)v % 1000) * 1000;
        memcpy(out, tv, sizeof(tv));
        n = sizeof(tv);
    } else if (level == SOL_SOCKET_LEVEL && opt == SO_LINGER_OPT) {
        n = 8;
    } else {
        memcpy(out, &v, sizeof(v));
    }
    if (!val_uva || copy_to_user(val_uva, out, cap < n ? cap : n) < 0 ||
        copy_to_user(len_uva, &n, sizeof(n)) < 0)
        return -EFAULT;
    return 0;
}

long sys_listen(uint64_t fd, uint64_t backlog)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_listen(uv, backlog);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e);

    return s ? sock_listen(s, (int)backlog) : e;
}

long sys_accept4(uint64_t fd, uint64_t addr_uva, uint64_t len_uva, uint64_t flags)
{
    struct vnode *uv = unix_vn(fd);

    if (uv)
        return unix_accept(uv, addr_uva, len_uva, flags);
    long e = 0;
    struct sock *s = get_sock_err(fd, &e), *c;
    uint32_t a;
    uint16_t p;

    if (!s)
        return e;
    if (flags & ~(uint64_t)(SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG))
        return -EINVAL;
    e = sock_accept(s, &c);
    if (e < 0)
        return e;
    if (addr_uva) {
        sock_name(c, 1, &a, &p);
        e = put_addr(addr_uva, len_uva, a, p);
        if (e < 0) {
            sock_free(c);
            return e;
        }
    }
    return sock_install(c, flags);
}

long sys_socketpair(uint64_t domain, uint64_t type, uint64_t proto, uint64_t sv_uva)
{
    (void)proto;
    if (domain != 1)
        return -EAFNOSUPPORT;
    return unix_socketpair(type, sv_uva);
}
