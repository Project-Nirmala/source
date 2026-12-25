#include <stdint.h>
#include <stddef.h>
#include "proc.h"
#include "cpu.h"
#include "uaccess.h"
#include <smp.h>
#include <kern.h>
#include <sys/errno.h>
#include <sys/syscall.h>

#define SIGKILL_N 9
#define SIGSTOP_N 19
#define USER_TOP  0x0000800000000000UL

struct ksigaction {
    uint64_t handler;
    uint64_t flags;
    uint64_t restorer;
    uint64_t mask;
};

struct sigframe {
    uint64_t ret;
    struct trapframe tf;
    uint64_t mask;
    uint8_t  fpu[FPU_AREA_SIZE];
};

#define SA_RESTART_K    0x10000000UL
#define SA_NODEFER_K    0x40000000UL
#define SA_RESETHAND_K  0x80000000UL
#define UNBLOCKABLE     ((1UL << SIGKILL_N) | (1UL << SIGSTOP_N))
#define SA_NOCLDSTOP_K  1UL
#define SIGCHLD_N       17
#define SIGCONT_N       18
#define STOP_SIGS       ((1UL << 19) | (1UL << 20) | (1UL << 21) | (1UL << 22))

static bool sig_ignored(const struct proc *p, int sig)
{
    uint64_t h = p->sig_handler[sig];

    /* init only receives signals it has asked for */
    if (p->pid == 1 && h == 0)
        return true;
    if (sig == SIGKILL_N || sig == SIGSTOP_N)
        return false;
    return h == 1 || (h == 0 && (sig == 17 || sig == 18 || sig == 23 || sig == 28));
}

/* SIGSTOP, or a terminal stop signal left at its default */
static bool sig_stops(const struct proc *p, int sig)
{
    return sig == SIGSTOP_N || (((STOP_SIGS >> sig) & 1) && p->sig_handler[sig] == 0);
}

/* Tell the parent that a child stopped or continued. */
static void notify_parent(struct proc *p)
{
    struct proc *par = proc_find(p->ppid);

    if (!par)
        return;
    if (!(par->sig_sa_flags[SIGCHLD_N] & SA_NOCLDSTOP_K))
        sig_post(par, SIGCHLD_N);
    proc_wakeup(par);
}

/*
 * Stop the current process while an unblocked stop signal is pending. Returns
 * true if it did stop. It runs from the sleep primitives and on the way back
 * to user mode, so a stop never shows up as EINTR: the caller just sees a
 * spurious wakeup and looks at its condition again.
 */
bool sig_stop_pending(struct proc *p)
{
    bool stopped = false;
    int sig;

    for (sig = SIGSTOP_N; sig <= 22; sig++) {
        uint64_t bit = 1UL << sig;

        if ((p->sig_pending >> SIGKILL_N) & 1)
            break;
        if (!(p->sig_pending & ~p->sig_mask & bit) || !sig_stops(p, sig))
            continue;
        p->sig_pending &= ~bit;
        /* nobody could continue an orphaned group, so only SIGSTOP applies */
        if (p->pid == 1 || (sig != SIGSTOP_N && proc_pgrp_orphaned(p->pgid ? p->pgid : p->pid)))
            continue;
        p->stop_sig = sig;
        p->stop_report = true;
        p->cont_report = false;
        p->wchan = NULL;
        p->state = P_STOPPED;
        notify_parent(p);
        schedule();
        stopped = true;
    }
    return stopped;
}

/*
 * True if a signal is waiting that will run a handler or kill the process.
 * Blocking system calls give up with EINTR exactly when this is true.
 * Unblocked signals that are ignored are discarded here.
 */
bool sig_ready(struct proc *p)
{
    uint64_t m = p->sig_pending & ~p->sig_mask;
    int sig;

    for (sig = 1; m && sig < 32; sig++) {
        if (!((m >> sig) & 1))
            continue;
        if (sig_ignored(p, sig)) {
            m &= ~(1UL << sig);
            p->sig_pending &= ~(1UL << sig);
        } else if (sig_stops(p, sig)) {
            m &= ~(1UL << sig);     /* stays pending; never causes EINTR */
        }
    }
    return m != 0;
}

void sig_post(struct proc *p, int sig)
{
    if (sig < 1 || sig > 31 || p->state == P_ZOMBIE)
        return;
    if (sig == SIGCONT_N) {
        /* continues the process even if SIGCONT is blocked or ignored */
        p->sig_pending &= ~STOP_SIGS;
        if (p->state == P_STOPPED) {
            p->state = P_RUNNABLE;
            p->stop_report = false;
            p->cont_report = true;
            smp_kick();
            notify_parent(p);
        }
    } else if ((STOP_SIGS >> sig) & 1) {
        p->sig_pending &= ~(1UL << SIGCONT_N);
        if (p->state == P_STOPPED)
            return;
    }
    p->sig_pending |= 1UL << sig;
    if (sig == SIGKILL_N && p->state == P_STOPPED) {
        p->state = P_RUNNABLE;
        smp_kick();
    }
    /* a sleeper wakes to take the signal, or to stop */
    if (p->state == P_SLEEPING &&
        (sig_ready(p) || (p->sig_pending & ~p->sig_mask & (1UL << sig) && sig_stops(p, sig)))) {
        p->wchan = NULL;
        p->state = P_RUNNABLE;
        smp_kick();
    }
}

/* Swap in a temporary mask; sig_deliver() puts the old one back. */
void sig_suspend_mask(struct proc *p, uint64_t mask)
{
    p->sig_saved_mask = p->sig_mask;
    p->sig_restore_mask = true;
    p->sig_mask = mask & ~(UNBLOCKABLE | 1UL);
}

static bool restartable(long nr)
{
    return nr == SYS_read || nr == SYS_write || nr == SYS_open || nr == SYS_ioctl ||
           nr == SYS_wait4 || nr == SYS_accept || nr == SYS_accept4 ||
           nr == SYS_recvfrom || nr == SYS_sendto;
}

/*
 * Deliver one pending signal on the way back to user mode. restart_nr is the
 * number of the system call that just failed with EINTR, or -1.
 */
int sig_deliver(struct trapframe *tf, long restart_nr)
{
    struct proc *p = curproc;
    struct sigframe f;
    uint64_t base, h, flags, mask, old;
    int sig;

    sig_stop_pending(p);
    if (!sig_ready(p))
        goto restore;
    sig = SIGKILL_N;
    if (!((p->sig_pending >> SIGKILL_N) & 1))
        for (sig = 1; !(((p->sig_pending & ~p->sig_mask) >> sig) & 1); sig++)
            ;
    p->sig_pending &= ~(1UL << sig);
    h = p->sig_handler[sig];
    if (sig == SIGKILL_N || h == 0)
        proc_kill_self(sig);
    if (!p->sig_restorer)
        goto restore;

    flags = p->sig_sa_flags[sig];
    old = p->sig_restore_mask ? p->sig_saved_mask : p->sig_mask;
    if (restart_nr >= 0 && (flags & SA_RESTART_K) && restartable(restart_nr)) {
        tf->rax = (uint64_t)restart_nr;
        tf->rip -= 2;           /* back onto the syscall instruction */
    }
    f.ret = p->sig_restorer;
    f.tf = *tf;
    f.mask = old;
    fpu_save(proc_fpu(p));
    memcpy(f.fpu, proc_fpu(p), FPU_AREA_SIZE);
    base = ((tf->rsp - 128 - sizeof(f)) & ~15UL) - 8;
    if (copy_to_user(base, &f, sizeof(f)) < 0)
        proc_kill_self(11);

    mask = p->sig_mask | p->sig_sa_mask[sig];
    if (!(flags & SA_NODEFER_K))
        mask |= 1UL << sig;
    p->sig_mask = mask & ~(UNBLOCKABLE | 1UL);
    p->sig_restore_mask = false;
    if (flags & SA_RESETHAND_K)
        p->sig_handler[sig] = 0;
    tf->rsp = base;
    tf->rip = h;
    tf->rdi = (uint64_t)sig;
    return 1;

restore:
    if (p->sig_restore_mask) {
        p->sig_mask = p->sig_saved_mask;
        p->sig_restore_mask = false;
    }
    return 0;
}

long sys_sigaction(uint64_t sig, uint64_t act, uint64_t old, uint64_t size)
{
    struct proc *p = curproc;
    struct ksigaction k, prev;

    if (sig < 1 || sig > 31 || size != 8)
        return -EINVAL;
    if (act && (sig == SIGKILL_N || sig == SIGSTOP_N))
        return -EINVAL;
    prev.handler = p->sig_handler[sig];
    prev.flags = p->sig_sa_flags[sig];
    prev.restorer = p->sig_restorer;
    prev.mask = p->sig_sa_mask[sig];
    if (act) {
        if (copy_from_user(&k, act, sizeof(k)) < 0)
            return -EFAULT;
        if (k.handler > 1 && k.restorer)
            p->sig_restorer = k.restorer;
        p->sig_handler[sig] = k.handler;
        p->sig_sa_flags[sig] = k.flags;
        p->sig_sa_mask[sig] = k.mask;
        /* setting a signal to ignored discards what was already pending */
        if (sig_ignored(p, (int)sig))
            p->sig_pending &= ~(1UL << sig);
    }
    if (old && copy_to_user(old, &prev, sizeof(prev)) < 0)
        return -EFAULT;
    return 0;
}

long sys_sigpending(uint64_t set_uva, uint64_t size)
{
    uint64_t m = curproc->sig_pending & curproc->sig_mask;

    if (size != 8)
        return -EINVAL;
    return copy_to_user(set_uva, &m, sizeof(m)) < 0 ? -EFAULT : 0;
}

/* The BKL is held from the check to the sleep, so no wakeup can be lost. */
static long wait_for_signal(void)
{
    struct proc *p = curproc;

    while (!sig_ready(p))
        proc_wait_on(&p->sig_pending);
    return -EINTR;
}

long sys_pause(void)
{
    return wait_for_signal();
}

long sys_sigsuspend(uint64_t mask_uva, uint64_t size)
{
    uint64_t m;

    if (size != 8)
        return -EINVAL;
    if (copy_from_user(&m, mask_uva, sizeof(m)) < 0)
        return -EFAULT;
    sig_suspend_mask(curproc, m);
    return wait_for_signal();
}

long sys_sigprocmask(uint64_t how, uint64_t set, uint64_t old, uint64_t size)
{
    struct proc *p = curproc;
    uint64_t m, prev = p->sig_mask;

    if (size != 8)
        return -EINVAL;
    if (old && copy_to_user(old, &prev, sizeof(prev)) < 0)
        return -EFAULT;
    if (!set)
        return 0;
    if (copy_from_user(&m, set, sizeof(m)) < 0)
        return -EFAULT;
    m &= ~((1UL << SIGKILL_N) | (1UL << SIGSTOP_N) | 1UL);
    if (how == 0)
        p->sig_mask |= m;
    else if (how == 1)
        p->sig_mask &= ~m;
    else if (how == 2)
        p->sig_mask = m;
    else
        return -EINVAL;
    return 0;
}

long sys_sigreturn(struct trapframe *tf)
{
    struct proc *p = curproc;
    struct sigframe f;

    if (copy_from_user(&f, tf->rsp - 8, sizeof(f)) < 0)
        proc_kill_self(11);
    if (f.tf.rip >= USER_TOP || f.tf.rsp >= USER_TOP)
        proc_kill_self(11);
    f.tf.cs = tf->cs;
    f.tf.ss = tf->ss;
    f.tf.rflags = (f.tf.rflags & 0x8D5UL) | 0x202UL;
    *tf = f.tf;
    /* the frame is user memory: a reserved MXCSR bit would fault fxrstor */
    *(uint32_t *)(f.fpu + 24) &= 0xFFBF;
    memcpy(proc_fpu(p), f.fpu, FPU_AREA_SIZE);
    fpu_restore(proc_fpu(p));
    p->sig_mask = f.mask & ~((1UL << SIGKILL_N) | (1UL << SIGSTOP_N));
    return (long)f.tf.rax;
}

long sys_getsid(int64_t pid)
{
    struct proc *t = pid ? proc_find((int)pid) : curproc;

    if (!t)
        return -ESRCH;
    return t->sid ? t->sid : t->pid;
}

long sys_alarm(uint64_t sec)
{
    struct proc *p = curproc;
    uint64_t now = pit_ticks(), hz = pit_hz(), left = 0;

    if (p->alarm_tick > now)
        left = (p->alarm_tick - now + hz - 1) / hz;
    p->alarm_tick = sec ? now + sec * hz : 0;
    p->alarm_interval = 0;
    return (long)left;
}

/* tv is { seconds, microseconds }; round up so a short timer is not lost */
static uint64_t tv_ticks(const long *tv, uint64_t hz)
{
    return (uint64_t)tv[0] * hz + ((uint64_t)tv[1] * hz + 999999) / 1000000;
}

static void ticks_tv(uint64_t ticks, uint64_t hz, long *tv)
{
    tv[0] = (long)(ticks / hz);
    tv[1] = (long)((ticks % hz) * 1000000 / hz);
}

long sys_setitimer(int which, uint64_t new_uva, uint64_t old_uva)
{
    struct proc *p = curproc;
    uint64_t now = pit_ticks(), hz = pit_hz(), value;
    long it[4], old[4];    /* interval, then value */

    if (which != 0)    /* only ITIMER_REAL */
        return -EINVAL;
    if (copy_from_user(it, new_uva, sizeof(it)) < 0)
        return -EFAULT;
    if (it[0] < 0 || it[2] < 0 || it[0] > 100000000 || it[2] > 100000000 ||
        it[1] < 0 || it[1] > 999999 || it[3] < 0 || it[3] > 999999)
        return -EINVAL;
    ticks_tv(p->alarm_interval, hz, old);
    ticks_tv(p->alarm_tick > now ? p->alarm_tick - now : 0, hz, old + 2);
    if (old_uva && copy_to_user(old_uva, old, sizeof(old)) < 0)
        return -EFAULT;
    value = tv_ticks(it + 2, hz);
    p->alarm_interval = value ? tv_ticks(it, hz) : 0;
    p->alarm_tick = value ? now + value : 0;
    return 0;
}

long sys_times(uint64_t uva)
{
    struct proc *p = curproc;
    uint64_t hz = pit_hz();
    long t[4];

    t[0] = (long)(p->utime * 100 / hz);
    t[1] = (long)(p->stime * 100 / hz);
    t[2] = (long)(p->cutime * 100 / hz);
    t[3] = (long)(p->cstime * 100 / hz);
    if (uva && copy_to_user(uva, t, sizeof(t)) < 0)
        return -EFAULT;
    return (long)(pit_ticks() * 100 / hz);
}

long sys_setpgid(int64_t pid, int64_t pgid)
{
    struct proc *p = curproc, *t;

    if (pid < 0 || pgid < 0)
        return -EINVAL;
    t = pid ? proc_find((int)pid) : p;
    if (!t || (t != p && t->ppid != p->pid))
        return -ESRCH;
    t->pgid = pgid ? (int)pgid : t->pid;
    return 0;
}

long sys_getpgid(int64_t pid)
{
    struct proc *t = pid ? proc_find((int)pid) : curproc;

    if (!t)
        return -ESRCH;
    return t->pgid ? t->pgid : t->pid;
}
