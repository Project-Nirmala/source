#include <vfs.h>
#include <tty.h>
#include <proc.h>
#include <fbcon.h>
#include <kern.h>
#include <uaccess.h>
#include <sys/errno.h>
#include <sys/vt.h>

static struct {
    struct vt_mode mode;
    int            pid;
} vts[NVT];

static int active, pending = -1;
static struct vnode vt_nodes[NVT + 1];

int vt_active(void)
{
    return active;
}

int vt_current(void)
{
    struct tty *t = curproc ? curproc->ctty : NULL;

    int which;

    which = active;
    if (t != NULL) {
        if (t->is_pty == false) {
            which = t->vt;
        }
    }
    return which;
}

static bool vt_managed(int n)
{
    struct proc *p;

    if (vts[n].mode.mode != VT_PROCESS)
        return false;
    p = proc_find(vts[n].pid);
    if (p && p->state != P_ZOMBIE)
        return true;
    memset(&vts[n], 0, sizeof(vts[n]));
    fbcon_vt_gfx(n, false);
    return false;
}

static void vt_complete(int n)
{
    active = n;
    pending = -1;
    fbcon_vt_show(n);
    if (vt_managed(n) && vts[n].mode.acqsig)
        proc_signal(vts[n].pid, vts[n].mode.acqsig);
    proc_wakeup(&active);
}

void vt_switch(int n)
{
    int cur;

    if (n < 0) {
        return;
    }
    if (n >= NVT) {
        return;
    }
    cur = active;
    if (n == cur) {
        return;
    }

    if (vt_managed(cur)) {
        if (vts[cur].mode.relsig != 0) {
            pending = n;
            proc_signal(vts[cur].pid, vts[cur].mode.relsig);
            return;
        }
    }

    vt_complete(n);
}

void vt_input(uint8_t c)
{
    tty_receive(&vt_ttys[active], c);
    fbcon_flush();
}

static long vt_ioctl(int n, uint64_t req, uint64_t arg)
{
    struct vt_mode m;
    struct vt_stat st;
    bool allowed = false;
    int v;
    int num;

    if (curproc->euid == 0) {
        allowed = true;
    } else if (curproc->ctty != NULL) {
        if (curproc->ctty->is_pty == false) {
            allowed = true;
        }
    }

    switch (req) {
    case VT_OPENQRY:
        v = -1;
        num = 1;
        while (num < NVT) {
            if (vt_ttys[num].fg_pgrp == 0) {
                v = num + 1;
                break;
            }
            num++;
        }
        return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
    case VT_GETMODE:
        return copy_to_user(arg, &vts[n].mode, sizeof(m)) < 0 ? -EFAULT : 0;
    case VT_SETMODE:
        if (!allowed)
            return -EPERM;
        if (copy_from_user(&m, arg, sizeof(m)) < 0)
            return -EFAULT;
        if (m.mode != VT_AUTO && m.mode != VT_PROCESS)
            return -EINVAL;
        vts[n].mode = m;
        if (m.mode == VT_PROCESS) {
            vts[n].pid = curproc->pid;
        } else {
            vts[n].pid = 0;
            if (n == active) {
                if (pending >= 0) {
                    vt_complete(pending);
                }
            }
        }
        return 0;
    case VT_GETSTATE:
        st.v_active = (unsigned short)(active + 1);
        st.v_signal = 0;
        st.v_state = (unsigned short)(((1u << NVT) - 1) << 1);
        return copy_to_user(arg, &st, sizeof(st)) < 0 ? -EFAULT : 0;
    case VT_ACTIVATE:
        if (!allowed)
            return -EPERM;
        if (arg < 1 || arg > NVT)
            return -ENXIO;
        vt_switch((int)arg - 1);
        return 0;
    case VT_WAITACTIVE:
        if (arg < 1 || arg > NVT)
            return -ENXIO;
        while (active != (int)arg - 1) {
            if (sig_ready(curproc))
                return -EINTR;
            proc_wait_on(&active);
        }
        return 0;
    case VT_RELDISP:
        if (arg == VT_ACKACQ)
            return 0;
        if (vts[n].pid != curproc->pid || n != active || pending < 0)
            return -EINVAL;
        if (arg != 0) {
            num = pending;
            vt_complete(num);
        } else {
            pending = -1;
        }
        return 0;
    }
    return tty_ioctl_on(&vt_ttys[n], req, arg);
}

static int node_vt(struct vnode *vn)
{
    int i;
    int result;

    if (vn == &console_vnode) {
        return 0;
    }

    i = (int)(vn - vt_nodes);
    if (i == 0) {
        result = active;
    } else {
        result = i - 1;
    }
    return result;
}

static long console_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    (void)off;
    return tty_read_on(&vt_ttys[node_vt(vn)], buf, n);
}

static long console_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)off;
    return tty_write_on(&vt_ttys[node_vt(vn)], buf, n);
}

static long console_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    return vt_ioctl(node_vt(vn), req, arg);
}

static int console_poll(struct vnode *vn, int events)
{
    struct tty *t = &vt_ttys[node_vt(vn)];
    int r = 0;

    if ((events & POLLIN) && (t->q_count > 0 || t->eof_pending))
        r |= POLLIN;
    if (events & POLLOUT)
        r |= POLLOUT;
    return r;
}

static const struct vnops console_ops = {
    .read = console_read,
    .write = console_write,
    .ioctl = console_ioctl,
    .poll = console_poll,
};

struct vnode console_vnode = {
    .type = VCHR,
    .ino = 2,
    .mode = 020600,
    .ops = &console_ops,
    .name = "console",
};

struct vnode *vt_vnode(int n)
{
    return &vt_nodes[n + 1];
}

void vt_register(void)
{
    int i;

    for (i = 0; i <= NVT; i++) {
        vt_nodes[i].type = VCHR;
        vt_nodes[i].ops = &console_ops;
        vt_nodes[i].mode = 020620;
        memcpy(vt_nodes[i].name, "tty0", 5);
        vt_nodes[i].name[3] = (char)('0' + i);
        devfs_add_chr(&vt_nodes[i]);
    }
}
