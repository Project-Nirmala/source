#ifndef _NIRMALA_PROC_H
#define _NIRMALA_PROC_H

#include <types.h>
#include <cpu.h>
#include <file.h>
#include <fpu.h>

#define KSTACK_SIZE 16384
#define MAXPROC     64
#define SLICE_TICKS 5
#define WNOHANG     1
#define WUNTRACED   2
#define WCONTINUED  8

#define NGROUPS_MAX 16

enum pstate { P_UNUSED, P_RUNNABLE, P_SLEEPING, P_STOPPED, P_ZOMBIE };

struct proc {
    int         pid;
    int         slot;
    enum pstate state;
    uint64_t    ksp;
    uint8_t    *kstack;
    uint64_t    ktop;
    uint64_t    pml4;
    uint64_t    brk_start, brk;
    uint64_t    swap_hand;
    uint64_t    mmap_next;
    int         in_irq;
    int         running;        /* currently executing on some CPU (BKL-protected) */
    uint64_t    wake_tick;
    int         slice;
    int         nice;
    int         ppid;
    int         wstatus;
    char        name[16];
    void       *wchan;
    uint64_t    sig_pending;    /* bit n set: signal n is waiting */
    uint64_t    sig_saved_mask; /* mask to put back after sigsuspend/ppoll */
    bool        sig_restore_mask;
    int         stop_sig;       /* what stopped us, for WUNTRACED */
    bool        stop_report;    /* stop not yet collected by the parent */
    bool        cont_report;    /* same for SIGCONT and WCONTINUED */
    uint64_t    sig_handler[32];
    uint64_t    sig_sa_mask[32];
    uint64_t    sig_sa_flags[32];
    uint64_t    sig_restorer;
    uint64_t    sig_mask;
    int         pgid;
    int         sid;
    struct tty *ctty;
    uint32_t    cmask;
    uint8_t     fdflags[NOFILE];
    uint32_t    uid, gid;       /* real */
    uint32_t    euid, egid;     /* effective: used for permission checks */
    uint32_t    suid, sgid;     /* saved */
    uint32_t    groups[NGROUPS_MAX];
    int         ngroups;
    uint64_t    alarm_tick;
    uint64_t    alarm_interval; /* ticks between SIGALRMs, 0 for one shot */
    uint64_t    utime, stime, cutime, cstime;
    struct file *fds[NOFILE];
    struct vnode *cwd;
    struct vnode *root;
    uint8_t     fpu_raw[FPU_AREA_SIZE + 16];
};

/*
 * Per-CPU data. The first four fields are addressed from assembly through
 * %gs (syscall_entry.S) and boot_stack_top by ap_entry (smp_entry.S); keep
 * their offsets in sync with those files.
 */
struct cpu {
    struct cpu  *self;            /*  0 */
    uint64_t     ktop;            /*  8 */
    uint64_t     scratch;         /* 16 */
    struct proc *cur;             /* 24 */
    uint64_t     boot_stack_top;  /* 32 */
    struct proc *idle;
    int          id;
    uint32_t     lapic_id;
    volatile int online;
};

extern struct cpu cpus[MAXCPU];
extern int        ncpus;

static inline struct cpu *this_cpu(void)
{
    struct cpu *c;

    __asm__ volatile("movq %%gs:0, %0" : "=r"(c));
    return c;
}
#define curproc (this_cpu()->cur)

void cpu_init(void);
void cpu_setup(struct cpu *c);
void proc_init(void);
void proc_cpu_idle_init(struct cpu *c);
void sched_resched(struct trapframe *tf);
struct proc *proc_create_exec(const char *path, char *const argv[], char *const envp[]);
int fd_install(struct proc *p, struct file *f);
struct file *fd_get(int fd);
long sys_mmap(uint64_t addr, uint64_t len, uint64_t prot, uint64_t flags, uint64_t fd, uint64_t off);
long sys_munmap(uint64_t addr, uint64_t len);
long sys_mprotect(uint64_t addr, uint64_t len, uint64_t prot);
int fd_close(int fd);
_Noreturn void proc_exit(int code);
_Noreturn void proc_kill_self(int sig);
long proc_fork(const struct trapframe *tf);
struct proc *proc_find(int pid);
struct proc *proc_slot(int slot);
int proc_signal_pgrp(int pgid, int sig);
int sig_deliver(struct trapframe *tf, long restart_nr);
void sig_post(struct proc *p, int sig);
bool sig_ready(struct proc *p);
bool sig_stop_pending(struct proc *p);
bool proc_pgrp_orphaned(int pgid);
int  proc_tty_access(int fg_pgrp);
void sig_suspend_mask(struct proc *p, uint64_t mask);
long sys_sigsuspend(uint64_t mask_uva, uint64_t size);
long sys_sigpending(uint64_t set_uva, uint64_t size);
long sys_pause(void);
long sys_sigaction(uint64_t sig, uint64_t act, uint64_t old, uint64_t size);
long sys_sigprocmask(uint64_t how, uint64_t set, uint64_t old, uint64_t size);
long sys_sigreturn(struct trapframe *tf);
long sys_setpgid(int64_t pid, int64_t pgid);
long sys_getpgid(int64_t pid);
long sys_getsid(int64_t pid);
long sys_alarm(uint64_t sec);
long sys_setitimer(int which, uint64_t new_uva, uint64_t old_uva);
long sys_times(uint64_t uva);
long proc_brk(struct proc *p, uint64_t addr);
long proc_wait(int pid, int options, int *wstatus);
void proc_sleep_ticks(uint64_t ticks);
void proc_poll_sleep(void);
void proc_wait_on(void *chan);
void proc_wakeup(void *chan);
int  proc_signal(int pid, int sig);
int  proc_kill(int pid, int sig);
int  proc_kill_pgrp(int pgid, int sig);
int  proc_owner(int pid, uint32_t *uid, uint32_t *suid);
int  proc_count(void);
static inline void *proc_fpu(struct proc *p) { return fpu_align(p->fpu_raw); }
void proc_yield(void);
void schedule(void);
void sched_tick(struct trapframe *tf);

void switch_context(uint64_t *old_ksp, uint64_t new_ksp);
extern void isr_return(void);
extern void syscall_entry(void);
void syscall_dispatch(struct trapframe *tf);

#endif
