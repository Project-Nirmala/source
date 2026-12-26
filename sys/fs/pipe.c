#include <vfs.h>
#include <file.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>
#include <sys/fcntl.h>

#define PIPE_SIZE 4096

struct pipe {
    uint8_t      buf[PIPE_SIZE];
    size_t       head;
    size_t       count;
    int          readers;
    int          writers;
    bool         rd_nonblock, wr_nonblock;
    struct vnode rd;
    struct vnode wr;
    struct vnode *node;
    uint32_t     rgen, wgen;
};

struct fifo_end {
    struct vnode vn;
    struct pipe *p;
    int          acc;
    bool         nonblock;
    uint32_t     wgen;
};

static long do_read(struct pipe *p, void *buf, size_t n, bool nonblock)
{
    uint8_t *out = buf;
    size_t got = 0;

    for (;;) {
        if (p->count > 0)
            break;
        if (p->writers == 0)
            return 0;
        if (nonblock)
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(p);
    }
    while (got < n && p->count > 0) {
        out[got++] = p->buf[p->head];
        p->head = (p->head + 1) % PIPE_SIZE;
        p->count--;
    }
    proc_wakeup(p);
    return (long)got;
}

static long do_write(struct pipe *p, const void *buf, size_t n, bool nonblock)
{
    const uint8_t *in = buf;
    size_t done = 0;

    while (done < n) {
        if (p->readers == 0)
            return done ? (long)done : -EPIPE;
        if (p->count == PIPE_SIZE) {
            if (nonblock)
                return done ? (long)done : -EAGAIN;
            if (sig_ready(curproc))
                return done ? (long)done : -EINTR;
            proc_wait_on(p);
            continue;
        }
        while (done < n && p->count < PIPE_SIZE) {
            p->buf[(p->head + p->count) % PIPE_SIZE] = in[done++];
            p->count++;
        }
        proc_wakeup(p);
    }
    return (long)done;
}

static long pipe_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct pipe *p = vn->priv;

    (void)off;
    return do_read(p, buf, n, p->rd_nonblock);
}

static long pipe_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct pipe *p = vn->priv;

    (void)off;
    return do_write(p, buf, n, p->wr_nonblock);
}

static void pipe_release(struct vnode *vn)
{
    struct pipe *p = vn->priv;

    if (vn == &p->rd)
        p->readers--;
    else
        p->writers--;
    proc_wakeup(p);
    if (p->readers == 0 && p->writers == 0)
        kfree(p);
}

static int pipe_poll(struct vnode *vn, int events)
{
    struct pipe *p = vn->priv;
    int r = 0;

    if (vn == &p->rd) {
        if ((events & POLLIN) && p->count > 0)
            r |= POLLIN;
        if (p->writers == 0)
            r |= POLLHUP;
    } else {
        if ((events & POLLOUT) && p->count < PIPE_SIZE)
            r |= POLLOUT;
        if (p->readers == 0)
            r |= POLLERR;
    }
    return r;
}

static void pipe_setfl(struct vnode *vn, int flags)
{
    struct pipe *p = vn->priv;

    if (vn == &p->rd)
        p->rd_nonblock = (flags & O_NONBLOCK) != 0;
    else
        p->wr_nonblock = (flags & O_NONBLOCK) != 0;
}

static const struct vnops pipe_ops = {
    .read = pipe_read,
    .write = pipe_write,
    .release = pipe_release,
    .poll = pipe_poll,
    .setfl = pipe_setfl,
};

static long fifo_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct fifo_end *e = vn->priv;

    (void)off;
    return e->acc == O_WRONLY ? -EBADF : do_read(e->p, buf, n, e->nonblock);
}

static long fifo_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct fifo_end *e = vn->priv;

    (void)off;
    return e->acc == O_RDONLY ? -EBADF : do_write(e->p, buf, n, e->nonblock);
}

static void fifo_release(struct vnode *vn)
{
    struct fifo_end *e = vn->priv;
    struct pipe *p = e->p;

    if (e->acc != O_WRONLY)
        p->readers--;
    if (e->acc != O_RDONLY)
        p->writers--;
    kfree(e);
    proc_wakeup(p);
    if (p->readers == 0 && p->writers == 0) {
        struct vnode *node = p->node;

        node->fifo = NULL;
        node->refs--;
        if (node->ops && node->ops->release)
            node->ops->release(node);
        kfree(p);
    }
}

static int fifo_poll(struct vnode *vn, int events)
{
    struct fifo_end *e = vn->priv;
    struct pipe *p = e->p;
    int r = 0;

    if (e->acc != O_WRONLY) {
        if ((events & POLLIN) && p->count > 0)
            r |= POLLIN;
        if (p->writers == 0 && p->wgen != e->wgen)
            r |= POLLHUP;
    }
    if (e->acc != O_RDONLY) {
        if ((events & POLLOUT) && p->count < PIPE_SIZE)
            r |= POLLOUT;
        if (p->readers == 0)
            r |= POLLERR;
    }
    return r;
}

static void fifo_setfl(struct vnode *vn, int flags)
{
    struct fifo_end *e = vn->priv;

    e->nonblock = (flags & O_NONBLOCK) != 0;
}

static const struct vnops fifo_ops = {
    .read = fifo_read,
    .write = fifo_write,
    .release = fifo_release,
    .poll = fifo_poll,
    .setfl = fifo_setfl,
};

int fifo_open(struct vnode **vn, int flags)
{
    struct vnode *node = *vn;
    struct pipe *p = node->fifo;
    struct fifo_end *e;
    int acc = flags & O_ACCMODE;
    uint32_t gen;

    if (acc == O_WRONLY && (flags & O_NONBLOCK) && (!p || !p->readers))
        return -ENXIO;
    e = kzalloc(sizeof(*e));
    if (!e)
        return -ENOMEM;
    if (!p) {
        p = kzalloc(sizeof(*p));
        if (!p) {
            kfree(e);
            return -ENOMEM;
        }
        p->node = node;
        node->fifo = p;
        node->refs++;
    }
    e->p = p;
    e->acc = acc;
    e->nonblock = (flags & O_NONBLOCK) != 0;
    e->wgen = p->wgen;
    e->vn = *node;
    e->vn.ops = &fifo_ops;
    e->vn.fs = NULL;
    e->vn.priv = e;
    e->vn.refs = 0;
    e->vn.lock_sh = e->vn.lock_ex = 0;
    e->vn.fifo = NULL;
    if (acc != O_WRONLY) {
        p->readers++;
        p->rgen++;
    }
    if (acc != O_RDONLY) {
        p->writers++;
        p->wgen++;
    }
    proc_wakeup(p);
    if (!(flags & O_NONBLOCK) && acc != O_RDWR) {
        gen = acc == O_RDONLY ? p->wgen : p->rgen;
        while (acc == O_RDONLY ? !p->writers && p->wgen == gen : !p->readers && p->rgen == gen) {
            if (sig_ready(curproc)) {
                fifo_release(&e->vn);
                return -EINTR;
            }
            proc_wait_on(p);
        }
    }
    *vn = &e->vn;
    return 0;
}

int pipe_create(struct file **rd, struct file **wr)
{
    struct pipe *p = kzalloc(sizeof(*p));

    if (!p)
        return -ENOMEM;
    p->readers = 1;
    p->writers = 1;
    p->rd.type = VPIPE;
    p->rd.ops = &pipe_ops;
    p->rd.priv = p;
    p->rd.ino = vfs_next_ino();
    p->wr = p->rd;
    p->wr.ino = vfs_next_ino();

    *rd = file_new(&p->rd, O_RDONLY);
    *wr = file_new(&p->wr, O_WRONLY);
    if (!*rd || !*wr) {
        if (*rd)
            kfree(*rd);
        if (*wr)
            kfree(*wr);
        kfree(p);
        return -ENOMEM;
    }
    return 0;
}
