#include <proc.h>
#include <sys/signal.h>
#include <mm.h>
#include <exec.h>
#include <kern.h>
#include <io.h>
#include <smp.h>
#include <sys/fcntl.h>
#include <sys/errno.h>

static struct proc *ptab[MAXPROC];
static struct proc  idle_procs[MAXCPU];
static int          next_pid = 1;

/* Each CPU has its own idle process; it is what runs when nothing else can. */
void proc_cpu_idle_init(struct cpu *c)
{
    struct proc *idle = &idle_procs[c->id];

    memset(idle, 0, sizeof(*idle));
    idle->pid     = 0;
    idle->slot    = 0;
    idle->state   = P_RUNNABLE;
    idle->running = 1;
    idle->pml4    = kernel_pml4;
    fpu_reset(proc_fpu(idle));
    memcpy(idle->name, "idle", 5);
    c->idle = idle;
    c->cur  = idle;
    c->ktop = 0;
}

void proc_init(void)
{
    proc_cpu_idle_init(&cpus[0]);
    ptab[0] = cpus[0].idle;
}

static struct proc *find_pid(int pid)
{
    int i;

    for (i = 0; i < MAXPROC; i++)
        if (ptab[i] && ptab[i]->pid == pid)
            return ptab[i];
    return NULL;
}

int proc_count(void)
{
    int i, n = 0;

    for (i = 1; i < MAXPROC; i++)
        if (ptab[i])
            n++;
    return n;
}

static int alloc_slot(void)
{
    int slot;

    for (slot = 1; slot < MAXPROC; slot++)
        if (!ptab[slot])
            return slot;
    return -1;
}

int fd_install(struct proc *p, struct file *f)
{
    int i;

    for (i = 0; i < NOFILE; i++) {
        if (!p->fds[i]) {
            p->fds[i] = f;
            p->fdflags[i] = 0;
            return i;
        }
    }
    return -1;
}

struct file *fd_get(int fd)
{
    if (fd < 0 || fd >= NOFILE)
        return NULL;
    return curproc->fds[fd];
}

int fd_close(int fd)
{
    struct file *f = fd_get(fd);

    if (!f)
        return -1;
    curproc->fds[fd] = NULL;
    curproc->fdflags[fd] = 0;
    file_unref(f);
    return 0;
}

static void close_all_fds(struct proc *p)
{
    int i;

    for (i = 0; i < NOFILE; i++) {
        if (p->fds[i]) {
            file_unref(p->fds[i]);
            p->fds[i] = NULL;
        }
    }
}

static void set_name(struct proc *p, const char *path)
{
    const char *base = path;
    int i;

    for (i = 0; path[i]; i++)
        if (path[i] == '/')
            base = path + i + 1;
    memset(p->name, 0, sizeof(p->name));
    for (i = 0; i < 15 && base[i]; i++)
        p->name[i] = base[i];
}

static int setup_kstack(struct proc *p, const struct trapframe *tf)
{
    struct trapframe *dst;
    uint64_t *sp, top;
    int i;

    p->kstack = kmalloc(KSTACK_SIZE);
    if (!p->kstack)
        return -ENOMEM;
    top = ((uint64_t)p->kstack + KSTACK_SIZE) & ~15UL;
    p->ktop = top;

    dst = (struct trapframe *)(top - sizeof(*dst));
    *dst = *tf;

    sp = (uint64_t *)dst;
    *--sp = (uint64_t)isr_return;
    for (i = 0; i < 6; i++)
        *--sp = 0;
    p->ksp = (uint64_t)sp;
    return 0;
}

static void free_proc(struct proc *p)
{
    ptab[p->slot] = NULL;
    vmm_destroy_user(p->pml4);
    kfree(p->kstack);
    kfree(p);
}

struct proc *proc_create_exec(const char *path, char *const argv[], char *const envp[])
{
    struct proc *p;
    struct exec_image img;
    struct trapframe tf;
    int slot, i, r;

    slot = alloc_slot();
    if (slot < 0)
        return NULL;
    p = kzalloc(sizeof(*p));
    p->cmask = 022;
    if (!p)
        return NULL;

    r = exec_prepare(path, vfs_root(), argv, envp, &img);
    if (r < 0) {
        kprintf("[proc] cannot exec %s: error %d\n", path, -r);
        kfree(p);
        return NULL;
    }

    memset(&tf, 0, sizeof(tf));
    tf.rip    = img.entry;
    tf.cs     = SEL_UCODE;
    tf.ss     = SEL_UDATA;
    tf.rflags = 0x202;
    tf.rsp    = img.rsp;
    if (setup_kstack(p, &tf) < 0)
        panic("proc_create_exec: out of memory for kernel stack");

    set_name(p, path);
    p->pid  = next_pid++;
    p->ppid = p->pid == 1 ? 0 : 1;
    p->slot = slot;
    fpu_reset(proc_fpu(p));
    p->pml4 = img.pml4;
    p->brk_start = p->brk = img.brk;
    p->cwd  = vfs_root();
    for (i = 0; i < 3; i++) {
        struct file *f = file_new(&console_vnode, O_RDWR);
        if (!f || fd_install(p, f) != i)
            panic("proc_create_exec: cannot set up standard descriptors");
    }

    p->state = P_RUNNABLE;
    ptab[slot] = p;
    smp_kick();
    ktrace("[proc] pid %d (%s) created, entry %lx\n", p->pid, p->name, img.entry);
    return p;
}

long proc_fork(const struct trapframe *tf)
{
    struct proc *par = curproc, *c;
    struct trapframe ctf;
    int slot, i;

    slot = alloc_slot();
    if (slot < 0)
        return -ENOMEM;
    c = kzalloc(sizeof(*c));
    if (!c)
        return -ENOMEM;
    c->pml4 = vmm_copy_user(par->pml4);
    if (!c->pml4) {
        kfree(c);
        return -ENOMEM;
    }
    ctf = *tf;
    ctf.rax = 0;
    if (setup_kstack(c, &ctf) < 0) {
        vmm_destroy_user(c->pml4);
        kfree(c);
        return -ENOMEM;
    }
    for (i = 0; i < NOFILE; i++)
        if (par->fds[i])
            c->fds[i] = file_ref(par->fds[i]);
    fpu_save(proc_fpu(par));
    memcpy(proc_fpu(c), proc_fpu(par), FPU_AREA_SIZE);
    c->cwd = par->cwd;
    c->root = par->root;
    c->uid = par->uid;
    c->euid = par->euid;
    c->suid = par->suid;
    c->egid = par->egid;
    c->sgid = par->sgid;
    c->ngroups = par->ngroups;
    memcpy(c->groups, par->groups, sizeof(c->groups));
    c->cmask = par->cmask;
    c->nice = par->nice;
    memcpy(c->fdflags, par->fdflags, sizeof(c->fdflags));
    memcpy(c->sig_handler, par->sig_handler, sizeof(c->sig_handler));
    memcpy(c->sig_sa_mask, par->sig_sa_mask, sizeof(c->sig_sa_mask));
    memcpy(c->sig_sa_flags, par->sig_sa_flags, sizeof(c->sig_sa_flags));
    c->sig_restorer = par->sig_restorer;
    c->sig_mask = par->sig_mask;
    c->pgid = par->pgid ? par->pgid : par->pid;
    c->gid = par->gid;
    c->sid = par->sid;
    c->ctty = par->ctty;
    c->brk_start = par->brk_start;
    c->brk = par->brk;
    c->mmap_next = par->mmap_next;
    memcpy(c->name, par->name, sizeof(c->name));
    c->pid = next_pid++;
    c->ppid = par->pid;
    c->slot = slot;
    c->state = P_RUNNABLE;
    ptab[slot] = c;
    smp_kick();
    ktrace("[proc] pid %d forked from pid %d\n", c->pid, par->pid);
    return c->pid;
}

void schedule(void)
{
    struct cpu *c = this_cpu();
    struct proc *old = c->cur, *n = NULL;
    int i;

    /*
     * Pick the next runnable process after the current one. A process that
     * is executing on another CPU (running) is not available; the current
     * one is, since it is only "running" here.
     */
    for (i = 1; i <= MAXPROC; i++) {
        struct proc *p = ptab[(old->slot + i) % MAXPROC];
        if (p && p->pid != 0 && p->state == P_RUNNABLE && (p == old || !p->running)) {
            n = p;
            break;
        }
    }
    if (!n)
        n = c->idle;
    if (n == old)
        return;

    /*
     * We hold the BKL until the incoming context returns to user mode (or
     * idle), so nobody can pick up `old` before its context is saved below.
     */
    ktrace("[sched] cpu%d: pid %d -> pid %d (%s)\n", c->id, old->pid, n->pid, n->name);
    old->running = 0;
    n->running   = 1;
    c->cur  = n;
    c->ktop = n->ktop;
    if (n->ktop)
        tss_set_rsp0(n->ktop);
    if (n->pml4 != old->pml4)
        vmm_switch(n->pml4);
    fpu_save(proc_fpu(old));
    fpu_restore(proc_fpu(n));
    switch_context(&old->ksp, n->ksp);
}

void sched_tick(struct trapframe *tf)
{
    struct cpu *c = this_cpu();

    /* Sleep timeouts are global; the BSP owns the clock. */
    if (c->id == 0) {
        uint64_t now = pit_ticks();
        bool woke = false;
        int i;

        for (i = 1; i < MAXPROC; i++) {
            struct proc *p = ptab[i];
            if (p && p->alarm_tick && now >= p->alarm_tick && p->state != P_ZOMBIE) {
                p->alarm_tick = p->alarm_interval ? now + p->alarm_interval : 0;
                sig_post(p, 14);
            }
            if (p && p->state == P_SLEEPING && now >= p->wake_tick) {
                p->state = P_RUNNABLE;
                woke = true;
            }
        }
        if (woke)
            smp_kick();
    }
    if (curproc != c->idle) {
        if (tf->cs & 3)
            curproc->utime++;
        else
            curproc->stime++;
    }
    if ((tf->cs & 3) && curproc->sig_pending)
        sig_deliver(tf, -1);
    if (curproc == c->idle) {
        schedule();
    } else if ((tf->cs & 3) && ++curproc->slice >= (curproc->nice < 0 ? SLICE_TICKS - curproc->nice * 3 / 4 :
                                                    SLICE_TICKS - (curproc->nice + 4) / 5)) {
        curproc->slice = 0;
        schedule();
    }
}

/* IPI from smp_kick(): if this CPU is idle, go and look for work. */
void sched_resched(struct trapframe *tf)
{
    (void)tf;
    if (curproc == this_cpu()->idle)
        schedule();
}

void proc_yield(void)
{
    curproc->slice = 0;
    schedule();
}

void proc_sleep_ticks(uint64_t ticks)
{
    if (sig_stop_pending(curproc))
        return;
    curproc->wake_tick = pit_ticks() + (ticks ? ticks : 1);
    curproc->state = P_SLEEPING;
    schedule();
    sig_stop_pending(curproc);
}

static char poll_chan;

void proc_poll_sleep(void)
{
    curproc->wchan = &poll_chan;
    proc_sleep_ticks(1);
    curproc->wchan = NULL;
}

void proc_wait_on(void *chan)
{
    if (sig_stop_pending(curproc))
        return;
    curproc->wchan = chan;
    curproc->wake_tick = ~0UL;
    curproc->state = P_SLEEPING;
    schedule();
    sig_stop_pending(curproc);
}

void proc_wakeup(void *chan)
{
    bool woke = false;
    int i;

    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = ptab[i];
        if (p && p->state == P_SLEEPING && (p->wchan == chan || p->wchan == &poll_chan)) {
            p->wchan = NULL;
            p->state = P_RUNNABLE;
            woke = true;
        }
    }
    if (woke)
        smp_kick();
}

int proc_owner(int pid, uint32_t *uid, uint32_t *suid)
{
    struct proc *p = find_pid(pid);

    if (!p || p->pid == 0 || p->state == P_ZOMBIE)
        return -1;
    *uid = p->uid;
    *suid = p->suid;
    return 0;
}

struct proc *proc_find(int pid)
{
    return find_pid(pid);
}

struct proc *proc_slot(int slot)
{
    return slot > 0 && slot < MAXPROC ? ptab[slot] : NULL;
}

int proc_signal_pgrp(int pgid, int sig)
{
    int i, n = 0;

    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = ptab[i];

        if (p && p->state != P_ZOMBIE && (p->pgid ? p->pgid : p->pid) == pgid) {
            sig_post(p, sig);
            n++;
        }
    }
    return n ? 0 : -1;
}

int proc_signal(int pid, int sig)
{
    struct proc *p = find_pid(pid);

    if (!p || p->pid == 0 || p->state == P_ZOMBIE)
        return -1;
    sig_post(p, sig);
    return 0;
}

static bool may_signal(const struct proc *p, int sig)
{
    const struct proc *c = curproc;

    if (sig == SIGCONT && p->sid == c->sid)
        return true;
    return c->euid == 0 || c->uid == p->uid || c->euid == p->uid ||
           c->uid == p->suid || c->euid == p->suid;
}

int proc_kill(int pid, int sig)
{
    struct proc *p = find_pid(pid);

    if (!p || p->pid == 0)
        return -ESRCH;
    if (!may_signal(p, sig))
        return -EPERM;
    if (sig && p->state != P_ZOMBIE)
        sig_post(p, sig);
    return 0;
}

int proc_kill_pgrp(int pgid, int sig)
{
    int i, found = 0, sent = 0;

    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = ptab[i];

        if (!p || (p->pgid ? p->pgid : p->pid) != pgid)
            continue;
        found++;
        if (!may_signal(p, sig))
            continue;
        sent++;
        if (sig && p->state != P_ZOMBIE)
            sig_post(p, sig);
    }
    return sent ? 0 : found ? -EPERM : -ESRCH;
}

static int pgrp_of(const struct proc *p)
{
    return p->pgid ? p->pgid : p->pid;
}

/* POSIX: no member has a parent in another group of the same session. */
bool proc_pgrp_orphaned(int pgid)
{
    int i;

    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = ptab[i], *par;

        if (!p || p->state == P_ZOMBIE || pgrp_of(p) != pgid || p->ppid <= 1)
            continue;
        par = find_pid(p->ppid);
        if (par && par->state != P_ZOMBIE && par->sid == p->sid && pgrp_of(par) != pgid)
            return false;
    }
    return true;
}

/*
 * May the current process read a terminal whose foreground group is fg_pgrp?
 * 0: yes. 1: it is a background job of that session (SIGTTIN). -EIO: it is
 * in the background and cannot be stopped.
 */
int proc_tty_access(int fg_pgrp)
{
    struct proc *me = curproc;
    int i;

    if (fg_pgrp <= 0 || pgrp_of(me) == fg_pgrp)
        return 0;
    for (i = 1; i < MAXPROC; i++) {
        struct proc *p = ptab[i];

        if (p && p->state != P_ZOMBIE && pgrp_of(p) == fg_pgrp && p->sid == me->sid) {
            if ((me->sig_mask >> 21) & 1 || me->sig_handler[21] == 1 ||
                proc_pgrp_orphaned(pgrp_of(me)))
                return -EIO;
            return 1;
        }
    }
    return 0;
}

static _Noreturn void exit_common(int wstatus)
{
    struct proc *p = curproc, *parent;
    bool wake_init = false;
    int i;

    if (p->pid == 1)
        panic("init exited, wait status %x", wstatus);
    ktrace("[proc] pid %d (%s) exited, wait status %x\n", p->pid, p->name, wstatus);
    close_all_fds(p);

    for (i = 1; i < MAXPROC; i++) {
        struct proc *q = ptab[i];
        if (q && q->ppid == p->pid) {
            q->ppid = 1;
            if (q->state == P_ZOMBIE)
                wake_init = true;
        }
    }
    p->wstatus = wstatus;
    p->state = P_ZOMBIE;

    /* stopped jobs that just lost their last outside parent must not hang */
    for (i = 1; i < MAXPROC; i++) {
        struct proc *q = ptab[i];

        if (q && q->state == P_STOPPED && proc_pgrp_orphaned(pgrp_of(q))) {
            sig_post(q, 1);
            sig_post(q, 18);
        }
    }

    parent = find_pid(p->ppid);
    if (parent) {
        sig_post(parent, 17);
        proc_wakeup(parent);
    }
    if (wake_init && (parent = find_pid(1)) != NULL)
        proc_wakeup(parent);
    schedule();
    panic("zombie was scheduled again");
}

void proc_exit(int code)
{
    exit_common((code & 0xFF) << 8);
}

void proc_kill_self(int sig)
{
    exit_common(sig & 0x7F);
}

long proc_wait(int pid, int options, int *wstatus)
{
    struct proc *me = curproc;
    int i;

    for (;;) {
        bool has_child = false;

        for (i = 1; i < MAXPROC; i++) {
            struct proc *p = ptab[i];

            if (!p || p->ppid != me->pid)
                continue;
            if (pid > 0 && p->pid != pid)
                continue;
            has_child = true;
            if (p->state == P_ZOMBIE) {
                int cpid = p->pid;

                *wstatus = p->wstatus;
                me->cutime += p->utime + p->cutime;
                me->cstime += p->stime + p->cstime;
                free_proc(p);
                return cpid;
            }
            if (p->stop_report && (options & WUNTRACED)) {
                p->stop_report = false;
                *wstatus = (p->stop_sig << 8) | 0x7F;
                return p->pid;
            }
            if (p->cont_report && (options & WCONTINUED)) {
                p->cont_report = false;
                *wstatus = 0xFFFF;
                return p->pid;
            }
        }
        if (!has_child)
            return -ECHILD;
        if (options & WNOHANG)
            return 0;
        if (sig_ready(me))
            return -EINTR;
        proc_wait_on(me);
    }
}
