#include <net.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <vfs.h>
#include <file.h>
#include <uaccess.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/termios.h>

#define UBUF      65536
#define UBACKLOG  16
#define UPATH     108
#define UMAXLIST  32
#define UFDS      8
#define UMSGFDS   4
#define SOCK_NONBLOCK_FLAG 04000
#define SOCK_CLOEXEC_FLAG  02000000

enum { U_NEW, U_LISTEN, U_CONN };

struct usock {
    int           state;
    int           nonblock;
    int           peer_closed;
    int           shut_rd;
    int           shut_wr;
    struct usock *peer;
    char          path[UPATH];
    size_t        head;
    size_t        count;
    uint8_t      *buf;
    struct usock *bl[UBACKLOG];
    int           nbl;
    uint64_t      rxseq;
    struct file  *fds[UFDS];
    uint64_t      fdat[UFDS];
    int           nfds;
};

static struct usock *listeners[UMAXLIST];

static struct file *u_takefd(struct usock *s)
{
    struct file *f;
    int i;

    if (!s->nfds || s->fdat[0] >= s->rxseq)
        return NULL;
    f = s->fds[0];
    for (i = 1; i < s->nfds; i++) {
        s->fds[i - 1] = s->fds[i];
        s->fdat[i - 1] = s->fdat[i];
    }
    s->nfds--;
    return f;
}

static void u_dropfds(struct usock *s)
{
    int i;

    for (i = 0; i < s->nfds; i++)
        file_unref(s->fds[i]);
    s->nfds = 0;
}

static long u_pull(struct vnode *vn, void *buf, size_t n)
{
    struct usock *s = vn->priv;
    uint8_t *out = buf;
    size_t got = 0;
    int i;

    if (s->state == U_LISTEN)
        return -EINVAL;
    if (s->state != U_CONN)
        return -ENOTCONN;
    if (n == 0)
        return 0;
    for (;;) {
        if (s->count > 0)
            break;
        if (s->peer_closed || s->shut_rd)
            return 0;
        if (s->nonblock)
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(s);
    }
    /* never read past the next batch of passed descriptors */
    for (i = 1; i < s->nfds; i++) {
        if (s->fdat[i] > s->fdat[0]) {
            if (s->fdat[i] > s->rxseq && n > s->fdat[i] - s->rxseq)
                n = s->fdat[i] - s->rxseq;
            break;
        }
    }
    while (got < n && s->count > 0) {
        size_t c = n - got;

        if (c > s->count)
            c = s->count;
        if (c > UBUF - s->head)
            c = UBUF - s->head;
        memcpy(out + got, s->buf + s->head, c);
        got += c;
        s->head = (s->head + c) % UBUF;
        s->count -= c;
        s->rxseq += c;
    }
    if (s->peer)
        proc_wakeup(s->peer);
    return (long)got;
}

static long u_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct file *f;
    long r = u_pull(vn, buf, n);

    (void)off;
    while ((f = u_takefd(vn->priv)) != NULL)
        file_unref(f);
    return r;
}

static long u_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct usock *s = vn->priv;
    const uint8_t *in = buf;
    size_t done = 0;

    (void)off;
    if (s->state != U_CONN)
        return s->state == U_LISTEN ? -EINVAL : -ENOTCONN;
    while (done < n) {
        struct usock *p = s->peer;

        if (!p || s->peer_closed || s->shut_wr || p->shut_rd)
            return done ? (long)done : -EPIPE;
        if (p->count == UBUF) {
            if (s->nonblock)
                return done ? (long)done : -EAGAIN;
            if (sig_ready(curproc))
                return done ? (long)done : -EINTR;
            proc_wait_on(s);
            continue;
        }
        while (done < n && p->count < UBUF) {
            size_t tail = (p->head + p->count) % UBUF, c = n - done;

            if (c > UBUF - p->count)
                c = UBUF - p->count;
            if (c > UBUF - tail)
                c = UBUF - tail;
            memcpy(p->buf + tail, in + done, c);
            done += c;
            p->count += c;
        }
        proc_wakeup(p);
    }
    return (long)done;
}

static void u_unlisten(struct usock *s)
{
    int i;

    for (i = 0; i < UMAXLIST; i++)
        if (listeners[i] == s)
            listeners[i] = NULL;
}

static void u_free(struct usock *s)
{
    int i;

    if (s->state == U_LISTEN) {
        u_unlisten(s);
        for (i = 0; i < s->nbl; i++) {
            struct usock *c = s->bl[i];

            if (c->peer) {
                c->peer->peer = NULL;
                c->peer->peer_closed = 1;
                proc_wakeup(c->peer);
            }
            u_dropfds(c);
            kfree(c->buf);
            kfree(c);
        }
    } else if (s->peer) {
        s->peer->peer = NULL;
        s->peer->peer_closed = 1;
        proc_wakeup(s->peer);
    }
    u_dropfds(s);
    kfree(s->buf);
    kfree(s);
}

static void u_release(struct vnode *vn)
{
    u_free(vn->priv);
    kfree(vn);
}

static int u_poll(struct vnode *vn, int events)
{
    struct usock *s = vn->priv;
    int r = 0;

    if (s->state == U_LISTEN) {
        if ((events & POLLIN) && s->nbl > 0)
            r |= POLLIN;
        return r;
    }
    if (s->state != U_CONN)
        return POLLHUP;
    if ((events & POLLIN) && s->count > 0)
        r |= POLLIN;
    if (s->peer_closed || s->shut_rd) {
        r |= POLLHUP;
        if (events & POLLIN)
            r |= POLLIN;
    }
    if ((events & POLLOUT) && s->peer && s->peer->count < UBUF)
        r |= POLLOUT;
    return r;
}

static long u_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    struct usock *s = vn->priv;
    int v;

    switch (req) {
    case FIONBIO:
        if (copy_from_user(&v, arg, sizeof(v)) < 0)
            return -EFAULT;
        s->nonblock = v != 0;
        return 0;
    case FIONREAD:
        v = (int)s->count;
        return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
    default:
        return -ENOTTY;
    }
}

static void u_setfl(struct vnode *vn, int flags)
{
    struct usock *s = vn->priv;

    s->nonblock = (flags & O_NONBLOCK) != 0;
}

static const struct vnops unix_ops = {
    .read = u_read,
    .write = u_write,
    .ioctl = u_ioctl,
    .release = u_release,
    .poll = u_poll,
    .setfl = u_setfl,
};

int unix_is(struct vnode *vn)
{
    return vn && vn->ops == &unix_ops;
}

static struct usock *u_new(void)
{
    struct usock *s = kzalloc(sizeof(*s));

    if (!s)
        return NULL;
    s->buf = kmalloc(UBUF);
    if (!s->buf) {
        kfree(s);
        return NULL;
    }
    return s;
}

static void u_destroy(struct usock *s)
{
    kfree(s->buf);
    kfree(s);
}

static struct file *u_file(struct usock *s)
{
    struct vnode *vn = kzalloc(sizeof(*vn));
    struct file *f;

    if (!vn)
        return NULL;
    vn->type = VCHR;
    vn->ops = &unix_ops;
    vn->priv = s;
    vn->nlink = 1;
    vn->mode = 0140666;
    vn->ino = vfs_next_ino();
    memcpy(vn->name, "socket", 7);
    f = file_new(vn, O_RDWR);
    if (!f)
        kfree(vn);
    return f;
}

static long u_install(struct file *f, uint64_t flags)
{
    int fd = fd_install(curproc, f);

    if (fd < 0) {
        file_unref(f);
        return -EMFILE;
    }
    if (flags & SOCK_NONBLOCK_FLAG)
        f->flags |= O_NONBLOCK;
    if (flags & SOCK_CLOEXEC_FLAG)
        curproc->fdflags[fd] = FD_CLOEXEC;
    return fd;
}

long unix_socket(uint64_t type)
{
    struct usock *s;
    struct file *f;

    if ((type & 0xF) != 1)
        return -EPROTONOSUPPORT;
    s = u_new();
    if (!s)
        return -ENOMEM;
    s->nonblock = (type & SOCK_NONBLOCK_FLAG) != 0;
    f = u_file(s);
    if (!f) {
        u_destroy(s);
        return -ENOMEM;
    }
    return u_install(f, type & (SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG));
}

long unix_socketpair(uint64_t type, uint64_t sv_uva)
{
    struct usock *a, *b;
    struct file *fa, *fb;
    int sv[2];

    if ((type & 0xF) != 1)
        return -EPROTONOSUPPORT;
    a = u_new();
    b = u_new();
    if (!a || !b) {
        if (a)
            u_destroy(a);
        if (b)
            u_destroy(b);
        return -ENOMEM;
    }
    a->state = b->state = U_CONN;
    a->peer = b;
    b->peer = a;
    a->nonblock = b->nonblock = (type & SOCK_NONBLOCK_FLAG) != 0;
    fa = u_file(a);
    if (!fa) {
        u_destroy(a);
        u_destroy(b);
        return -ENOMEM;
    }
    fb = u_file(b);
    if (!fb) {
        a->peer = NULL;
        b->peer = NULL;
        file_unref(fa);
        u_destroy(b);
        return -ENOMEM;
    }
    sv[0] = (int)u_install(fa, type & (SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG));
    if (sv[0] < 0) {
        file_unref(fb);
        return sv[0];
    }
    sv[1] = (int)u_install(fb, type & (SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG));
    if (sv[1] < 0) {
        fd_close(sv[0]);
        return sv[1];
    }
    if (copy_to_user(sv_uva, sv, sizeof(sv)) < 0) {
        fd_close(sv[0]);
        fd_close(sv[1]);
        return -EFAULT;
    }
    return 0;
}

static long u_path(char *dst, uint64_t uva, uint64_t len)
{
    char tmp[UPATH + 4];
    size_t n;

    if (len < 3 || len > sizeof(tmp) - 1)
        return len < 3 ? -EINVAL : -ENAMETOOLONG;
    if (copy_from_user(tmp, uva, len) < 0)
        return -EFAULT;
    if (tmp[0] != 1 || tmp[1] != 0)
        return -EAFNOSUPPORT;
    if (tmp[2] == 0)
        return -EINVAL;
    tmp[len] = 0;
    n = strlen(tmp + 2);
    if (n >= UPATH)
        return -ENAMETOOLONG;
    memcpy(dst, tmp + 2, n + 1);
    return 0;
}

long unix_bind(struct vnode *vn, uint64_t uva, uint64_t len)
{
    struct usock *s = vn->priv;
    struct vnode *node;
    char path[UPATH];
    long r;

    if (s->path[0] || s->state != U_NEW)
        return -EINVAL;
    r = u_path(path, uva, len);
    if (r < 0)
        return r;
    if (vfs_lookup(path, curproc->cwd, &node) == 0)
        return -EADDRINUSE;
    r = vfs_create(path, curproc->cwd, 0777, 1, &node);
    if (r < 0)
        return r;
    memcpy(s->path, path, strlen(path) + 1);
    return 0;
}

long unix_listen(struct vnode *vn, uint64_t backlog)
{
    struct usock *s = vn->priv;
    int i;

    (void)backlog;
    if (!s->path[0] || s->state == U_CONN)
        return -EINVAL;
    if (s->state == U_LISTEN)
        return 0;
    for (i = 0; i < UMAXLIST; i++) {
        if (!listeners[i]) {
            listeners[i] = s;
            s->state = U_LISTEN;
            return 0;
        }
    }
    return -ENOBUFS;
}

long unix_connect(struct vnode *vn, uint64_t uva, uint64_t len)
{
    struct usock *c = vn->priv, *l = NULL, *s;
    struct vnode *node;
    char path[UPATH];
    long r;
    int i;

    if (c->state == U_CONN)
        return -EISCONN;
    if (c->state == U_LISTEN)
        return -EINVAL;
    r = u_path(path, uva, len);
    if (r < 0)
        return r;
    if (vfs_lookup(path, curproc->cwd, &node) < 0)
        return -ENOENT;
    for (i = 0; i < UMAXLIST; i++) {
        if (listeners[i] && strcmp(listeners[i]->path, path) == 0) {
            l = listeners[i];
            break;
        }
    }
    if (!l)
        return -ECONNREFUSED;
    if (l->nbl >= UBACKLOG)
        return -ECONNREFUSED;
    s = u_new();
    if (!s)
        return -ENOMEM;
    s->state = U_CONN;
    s->peer = c;
    c->peer = s;
    c->state = U_CONN;
    l->bl[l->nbl++] = s;
    proc_wakeup(l);
    return 0;
}

long unix_accept(struct vnode *vn, uint64_t addr_uva, uint64_t len_uva, uint64_t flags)
{
    struct usock *l = vn->priv, *s;
    struct file *f;
    long fd;
    int i;

    if (l->state != U_LISTEN)
        return -EINVAL;
    for (;;) {
        if (l->nbl > 0)
            break;
        if (l->nonblock)
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(l);
    }
    s = l->bl[0];
    for (i = 1; i < l->nbl; i++)
        l->bl[i - 1] = l->bl[i];
    l->nbl--;
    f = u_file(s);
    if (!f) {
        if (s->peer) {
            s->peer->peer = NULL;
            s->peer->peer_closed = 1;
            proc_wakeup(s->peer);
        }
        u_destroy(s);
        return -ENOMEM;
    }
    fd = u_install(f, flags & (SOCK_NONBLOCK_FLAG | SOCK_CLOEXEC_FLAG));
    if (fd >= 0 && addr_uva && len_uva) {
        uint32_t cap, have = 2;
        uint16_t fam = 1;

        if (copy_from_user(&cap, len_uva, sizeof(cap)) == 0) {
            if (cap >= 2)
                copy_to_user(addr_uva, &fam, sizeof(fam));
            copy_to_user(len_uva, &have, sizeof(have));
        }
    }
    return fd;
}

long unix_shutdown(struct vnode *vn, uint64_t how)
{
    struct usock *s = vn->priv;

    if (s->state != U_CONN)
        return -ENOTCONN;
    if (how == 0 || how == 2)
        s->shut_rd = 1;
    if (how == 1 || how == 2)
        s->shut_wr = 1;
    if (s->peer)
        proc_wakeup(s->peer);
    proc_wakeup(s);
    return 0;
}

long unix_name(struct vnode *vn, uint64_t addr_uva, uint64_t len_uva, int peer)
{
    struct usock *s = vn->priv;
    char out[2 + UPATH];
    uint32_t cap, have;
    const char *p;
    size_t n;

    if (peer) {
        if (s->state != U_CONN || !s->peer)
            return -ENOTCONN;
        p = s->peer->path;
    } else {
        p = s->path;
    }
    n = strlen(p);
    out[0] = 1;
    out[1] = 0;
    memcpy(out + 2, p, n + 1);
    have = (uint32_t)(2 + n + (n ? 1 : 0));
    if (copy_from_user(&cap, len_uva, sizeof(cap)) < 0)
        return -EFAULT;
    if (copy_to_user(addr_uva, out, cap < have ? cap : have) < 0)
        return -EFAULT;
    if (copy_to_user(len_uva, &have, sizeof(have)) < 0)
        return -EFAULT;
    return 0;
}

long unix_getsockopt(struct vnode *vn, uint64_t level, uint64_t opt, uint64_t val_uva, uint64_t len_uva)
{
    uint32_t cap, out = sizeof(int);
    int v = 0;

    (void)vn;
    if (level == 1 && opt == 3)
        v = 1;
    if (level == 1 && (opt == 7 || opt == 8))
        v = UBUF;
    if (copy_from_user(&cap, len_uva, sizeof(cap)) < 0)
        return -EFAULT;
    if (cap < out)
        out = cap;
    if (copy_to_user(val_uva, &v, out) < 0 || copy_to_user(len_uva, &out, sizeof(out)) < 0)
        return -EFAULT;
    return 0;
}

long unix_send(struct vnode *vn, uint64_t uva, uint64_t n)
{
    char small[1024], *tmp;
    size_t cap;
    uint64_t done = 0;
    long r = 0;

    tmp = io_buf(small, sizeof(small), n, &cap);
    while (done < n) {
        uint64_t c = n - done < cap ? n - done : cap;

        if (copy_from_user(tmp, uva + done, c) < 0)
        {
            r = -EFAULT;
            break;
        }
        r = u_write(vn, 0, tmp, c);
        if (r < 0)
            break;
        done += (uint64_t)r;
        if ((uint64_t)r < c)
            break;
    }
    if (tmp != small)
        kfree(tmp);
    return done ? (long)done : r;
}

long unix_recv(struct vnode *vn, uint64_t uva, uint64_t n)
{
    char small[1024], *tmp;
    size_t cap;
    long r;

    tmp = io_buf(small, sizeof(small), n, &cap);
    r = u_read(vn, 0, tmp, n < cap ? n : cap);
    if (r > 0 && copy_to_user(uva, tmp, (size_t)r) < 0)
        r = -EFAULT;
    if (tmp != small)
        kfree(tmp);
    return r;
}

struct umsghdr {
    uint64_t name;
    uint32_t namelen;
    uint32_t pad0;
    uint64_t iov;
    uint64_t iovlen;
    uint64_t control;
    uint64_t controllen;
    uint32_t flags;
    uint32_t pad1;
};

struct uiov {
    uint64_t base;
    uint64_t len;
};

struct ucmsg {
    uint64_t len;
    int      level;
    int      type;
    int      fd[UMSGFDS];
};

static long u_msg(struct umsghdr *m, struct uiov *v, uint64_t uva)
{
    uint64_t i;

    if (copy_from_user(m, uva, sizeof(*m)) < 0)
        return -EFAULT;
    v->base = v->len = 0;
    for (i = 0; i < m->iovlen && i < 16 && !v->len; i++)
        if (copy_from_user(v, m->iov + i * sizeof(*v), sizeof(*v)) < 0)
            return -EFAULT;
    return 0;
}

long unix_sendmsg(struct vnode *vn, uint64_t uva)
{
    struct usock *s = vn->priv, *p;
    struct file *files[UMSGFDS];
    struct umsghdr m;
    struct ucmsg c;
    struct uiov v;
    int i, nf = 0;
    long r;

    r = u_msg(&m, &v, uva);
    if (r < 0)
        return r;
    if (m.control && m.controllen >= 16) {
        uint64_t len = m.controllen < sizeof(c) ? m.controllen : sizeof(c);

        if (copy_from_user(&c, m.control, len) < 0)
            return -EFAULT;
        if (c.level != 1 || c.type != 1 || c.len < 16 || c.len > len)
            return -EINVAL;
        nf = (int)((c.len - 16) / sizeof(int));
    }
    if (!nf)
        return unix_send(vn, v.base, v.len);
    if (!v.len)
        return -EINVAL;
    for (;;) {
        p = s->peer;
        if (s->state != U_CONN || !p || s->peer_closed || s->shut_wr || p->shut_rd)
            return -EPIPE;
        if (p->count < UBUF)
            break;
        if (s->nonblock)
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(s);
    }
    if (p->nfds + nf > UFDS)
        return -ENOBUFS;
    for (i = 0; i < nf; i++) {
        files[i] = fd_get(c.fd[i]);
        if (!files[i])
            return -EBADF;
    }
    for (i = 0; i < nf; i++) {
        p->fds[p->nfds] = file_ref(files[i]);
        p->fdat[p->nfds++] = p->rxseq + p->count;
    }
    r = unix_send(vn, v.base, v.len);
    if (r <= 0 && s->peer == p)
        while (nf--)
            file_unref(p->fds[--p->nfds]);
    return r;
}

long unix_recvmsg(struct vnode *vn, uint64_t uva)
{
    struct usock *s = vn->priv;
    struct umsghdr m;
    struct ucmsg c;
    struct uiov v;
    struct file *f;
    char small[1024], *tmp;
    size_t cap;
    int nf = 0;
    long r;

    r = u_msg(&m, &v, uva);
    if (r < 0)
        return r;
    tmp = io_buf(small, sizeof(small), v.len, &cap);
    r = u_pull(vn, tmp, v.len < cap ? v.len : cap);
    if (r > 0 && copy_to_user(v.base, tmp, (size_t)r) < 0)
        r = -EFAULT;
    if (tmp != small)
        kfree(tmp);
    if (r < 0)
        return r;
    m.flags = 0;
    while ((f = u_takefd(s)) != NULL) {
        int fd = -1;

        if (m.control && nf < UMSGFDS && m.controllen >= 16 + (nf + 1) * sizeof(int))
            fd = fd_install(curproc, f);
        if (fd < 0) {
            file_unref(f);
            m.flags |= 8;
            continue;
        }
        c.fd[nf++] = fd;
    }
    c.len = 16 + nf * sizeof(int);
    c.level = 1;
    c.type = 1;
    if (nf && copy_to_user(m.control, &c, c.len) < 0)
        return -EFAULT;
    m.controllen = nf ? c.len : 0;
    m.namelen = 0;
    if (copy_to_user(uva, &m, sizeof(m)) < 0)
        return -EFAULT;
    return r;
}
