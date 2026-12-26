#include <file.h>
#include <mm.h>
#include <kern.h>
#include <proc.h>
#include <signal.h>
#include <sys/errno.h>
#include <sys/file.h>

static void unlock(struct file *f)
{
    if (!f->lock)
        return;
    if (f->lock == LOCK_EX)
        f->vn->lock_ex = 0;
    else
        f->vn->lock_sh--;
    f->lock = 0;
    proc_wakeup(&f->vn->lock_ex);
}

long file_lock(struct file *f, int op)
{
    int want = op & ~LOCK_NB;

    if (want != LOCK_SH && want != LOCK_EX && want != LOCK_UN)
        return -EINVAL;
    if (f->lock == want)
        return 0;
    unlock(f);
    if (want == LOCK_UN)
        return 0;
    while (f->vn->lock_ex || (want == LOCK_EX && f->vn->lock_sh)) {
        if (op & LOCK_NB)
            return -EAGAIN;
        if (sig_ready(curproc))
            return -EINTR;
        proc_wait_on(&f->vn->lock_ex);
    }
    if (want == LOCK_EX)
        f->vn->lock_ex = 1;
    else
        f->vn->lock_sh++;
    f->lock = want;
    return 0;
}

struct file *file_new(struct vnode *vn, int flags)
{
    struct file *f = kzalloc(sizeof(*f));

    if (!f)
        return NULL;
    f->vn = vn;
    f->flags = flags;
    f->refs = 1;
    vn->refs++;
    return f;
}

struct file *file_ref(struct file *f)
{
    f->refs++;
    return f;
}

void file_unref(struct file *f)
{
    if (--f->refs == 0) {
        unlock(f);
        f->vn->refs--;
        if (f->vn->ops && f->vn->ops->release)
            f->vn->ops->release(f->vn);
        kfree(f);
    }
}
