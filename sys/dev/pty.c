#include <vfs.h>
#include <tty.h>
#include <proc.h>
#include <kern.h>
#include <uaccess.h>
#include <sys/errno.h>

#define NPTY    8
#define SIGHUP  1

struct pty {
    struct tty   tty;
    struct vnode master;
    struct vnode slave;
    bool         used;
    bool         locked;
    bool         opened;
    int          slaves;
};

static struct pty   ptys[NPTY];
static struct vnode ptmx_vnode;
static struct vnode devtty_vnode;
static struct vnode pts_dir;

static void pty_free(struct pty *p)
{
    int i;

    for (i = 1; i < MAXPROC; i++) {
        struct proc *q = proc_slot(i);

        if (q && q->ctty == &p->tty)
            q->ctty = NULL;
    }
    p->used = false;
}

static long master_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct pty *p = vn->priv;
    struct tty *t = &p->tty;
    uint8_t *out = buf;
    size_t got = 0;

    (void)off;
    while (t->out_count == 0) {
        if (p->opened && p->slaves == 0)
            return -EIO;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(t);
    }
    while (got < n && t->out_count > 0) {
        out[got++] = t->out[t->out_head];
        t->out_head = (t->out_head + 1) % TTY_OSIZE;
        t->out_count--;
    }
    proc_wakeup(t);
    return (long)got;
}

static long master_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct pty *p = vn->priv;
    struct tty *t = &p->tty;
    const uint8_t *in = buf;
    size_t i;

    (void)off;
    for (i = 0; i < n; i++) {
        while (!(t->t.c_lflag & ICANON) && t->q_count == TTY_QSIZE) {
            if (sig_ready(curproc))
                return i ? (long)i : -EINTR;
            proc_wait_on(t);
        }
        tty_receive(t, in[i]);
    }
    proc_wakeup(t);
    return (long)n;
}

static long master_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    struct pty *p = vn->priv;
    int value;

    switch (req) {
    case TIOCGPTN:
        value = (int)(p - ptys);
        return copy_to_user(arg, &value, sizeof(value)) < 0 ? -EFAULT : 0;
    case TIOCSPTLCK:
        if (copy_from_user(&value, arg, sizeof(value)) < 0)
            return -EFAULT;
        p->locked = value != 0;
        return 0;
    case FIONREAD:
        value = (int)p->tty.out_count;
        return copy_to_user(arg, &value, sizeof(value)) < 0 ? -EFAULT : 0;
    case TIOCSCTTY:
        return -EINVAL;
    }
    return tty_ioctl_on(&p->tty, req, arg);
}

static int master_poll(struct vnode *vn, int events)
{
    struct pty *p = vn->priv;
    int r = 0;

    if ((events & POLLIN) && p->tty.out_count > 0)
        r |= POLLIN;
    if (p->opened && p->slaves == 0)
        r |= POLLHUP;
    if ((events & POLLOUT) && ((p->tty.t.c_lflag & ICANON) || p->tty.q_count < TTY_QSIZE))
        r |= POLLOUT;
    return r;
}

static void master_release(struct vnode *vn)
{
    struct pty *p = vn->priv;

    p->tty.hungup = true;
    if (p->tty.fg_pgrp > 0)
        proc_signal_pgrp(p->tty.fg_pgrp, SIGHUP);
    proc_wakeup(&p->tty);
    if (p->slaves == 0)
        pty_free(p);
}

static long slave_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct pty *p = vn->priv;

    (void)off;
    return tty_read_on(&p->tty, buf, n);
}

static long slave_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct pty *p = vn->priv;
    struct tty *t = &p->tty;
    const uint8_t *in = buf;
    size_t done = 0;

    (void)off;
    while (done < n) {
        if (t->hungup)
            return done ? (long)done : -EIO;
        if (tty_out_put(t, in[done])) {
            done++;
            continue;
        }
        proc_wakeup(t);
        if (sig_ready(curproc))
            return done ? (long)done : -EINTR;
        proc_wait_on(t);
    }
    proc_wakeup(t);
    return (long)done;
}

static long slave_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    struct pty *p = vn->priv;

    return tty_ioctl_on(&p->tty, req, arg);
}

static int slave_poll(struct vnode *vn, int events)
{
    struct pty *p = vn->priv;
    struct tty *t = &p->tty;
    int r = 0;

    if ((events & POLLIN) && (t->q_count > 0 || t->eof_pending || t->hungup))
        r |= POLLIN;
    if ((events & POLLOUT) && t->out_count < TTY_OSIZE - 1)
        r |= POLLOUT;
    if (t->hungup)
        r |= POLLHUP;
    return r;
}

static int slave_open(struct vnode **vn)
{
    struct pty *p = (*vn)->priv;

    if (!p->used || p->locked || p->tty.hungup)
        return -EIO;
    p->slaves++;
    p->opened = true;
    return 0;
}

static void slave_release(struct vnode *vn)
{
    struct pty *p = vn->priv;

    p->slaves--;
    proc_wakeup(&p->tty);
    if (p->slaves == 0 && p->tty.hungup)
        pty_free(p);
}

static const struct vnops master_ops = {
    .read = master_read,
    .write = master_write,
    .ioctl = master_ioctl,
    .poll = master_poll,
    .release = master_release,
};

static const struct vnops slave_ops = {
    .open = slave_open,
    .read = slave_read,
    .write = slave_write,
    .ioctl = slave_ioctl,
    .poll = slave_poll,
    .release = slave_release,
};

static void node_init(struct vnode *vn, const struct vnops *ops, struct pty *p, uint32_t mode)
{
    memset(vn, 0, sizeof(*vn));
    vn->type = VCHR;
    vn->ops = ops;
    vn->priv = p;
    vn->ino = vfs_next_ino();
    vn->mode = mode;
    vn->nlink = 1;
    vn->parent = &pts_dir;
}

static int ptmx_open(struct vnode **vn)
{
    int i;

    for (i = 0; i < NPTY; i++) {
        struct pty *p = &ptys[i];

        if (p->used)
            continue;
        memset(p, 0, sizeof(*p));
        p->used = true;
        p->locked = true;
        tty_reset(&p->tty, true);
        p->tty.rows = 24;
        p->tty.cols = 80;
        node_init(&p->master, &master_ops, p, 020600);
        node_init(&p->slave, &slave_ops, p, 020620);
        p->slave.uid = curproc->uid;
        p->slave.gid = curproc->gid;
        p->slave.name[0] = (char)('0' + i);
        memcpy(p->master.name, "ptmx", 5);
        *vn = &p->master;
        return 0;
    }
    return -ENOSPC;
}

static int devtty_open(struct vnode **vn)
{
    int i;

    for (i = 0; i < NPTY; i++)
        if (ptys[i].used && curproc->ctty == &ptys[i].tty) {
            *vn = &ptys[i].slave;
            return slave_open(vn);
        }
    struct tty *mine = curproc->ctty;

    *vn = &console_vnode;
    if (mine != NULL) {
        if (mine->is_pty == false) {
            *vn = vt_vnode(mine->vt);
        }
    }
    return 0;
}

static long no_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)vn;
    (void)off;
    (void)buf;
    (void)n;
    return -EIO;
}

static const struct vnops ptmx_ops = { .open = ptmx_open, .write = no_write };
static const struct vnops devtty_ops = { .open = devtty_open, .write = no_write };

static int pts_lookup(struct vnode *dir, const char *name, struct vnode **out)
{
    int i;

    (void)dir;
    if (name[0] < '0' || name[0] >= '0' + NPTY || name[1])
        return -ENOENT;
    i = name[0] - '0';
    if (!ptys[i].used)
        return -ENOENT;
    *out = &ptys[i].slave;
    return 0;
}

static int pts_readdir(struct vnode *dir, uint64_t idx, char *name, struct vnode **ent)
{
    int i;

    (void)dir;
    for (i = 0; i < NPTY; i++) {
        if (!ptys[i].used || idx-- != 0)
            continue;
        memcpy(name, ptys[i].slave.name, 2);
        *ent = &ptys[i].slave;
        return 1;
    }
    return 0;
}

static const struct fsops pts_fsops = {
    .lookup = pts_lookup,
    .readdir = pts_readdir,
};

void pty_init(void)
{
    pts_dir.type = VDIR;
    pts_dir.fs = &pts_fsops;
    pts_dir.mode = 040755;
    pts_dir.nlink = 2;
    memcpy(pts_dir.name, "pts", 4);
    devfs_add_chr(&pts_dir);

    ptmx_vnode.type = VCHR;
    ptmx_vnode.ops = &ptmx_ops;
    ptmx_vnode.mode = 020666;
    memcpy(ptmx_vnode.name, "ptmx", 5);
    devfs_add_chr(&ptmx_vnode);

    devtty_vnode.type = VCHR;
    devtty_vnode.ops = &devtty_ops;
    devtty_vnode.mode = 020666;
    memcpy(devtty_vnode.name, "tty", 4);
    devfs_add_chr(&devtty_vnode);
}
