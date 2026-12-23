#ifndef _NIRMALA_SMP_H
#define _NIRMALA_SMP_H

#include <types.h>
#include <cpu.h>

/*
 * Locking model: one big kernel lock (BKL). Every entry into the kernel
 * (syscall, exception or interrupt from user mode, interrupt while idle)
 * takes it before touching kernel state, and isr_return drops it again
 * just before returning. User code therefore runs on all CPUs in parallel
 * while kernel code is serialized, exactly as it was on a single CPU.
 *
 * Ownership follows the CPU, not the process: a context switch inside the
 * kernel keeps the lock held and the incoming context drops it when it
 * returns to user mode (or to the idle loop). Exceptions raised by kernel
 * code itself (e.g. a swapped-out user page touched by copy_to_user) run
 * under the already-held lock and neither take nor drop it.
 */
void bkl_lock(void);
void bkl_unlock(void);
bool bkl_frame_needs_lock(const struct trapframe *tf);
void bkl_release_frame(const struct trapframe *tf);

void smp_init(void);
int  smp_cpu_count(void);
void smp_kick(void);           /* wake idle CPUs: a process became runnable */
void smp_tick_others(void);    /* BSP: forward the timer tick to the APs */
void smp_halt_others(void);    /* panic: stop every other CPU */

bool panic_active(void);
bool panic_begin(void);

#endif
