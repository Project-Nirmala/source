#include <cpu.h>
#include <proc.h>
#include <msr.h>
#include <cpuops.h>
#include <kern.h>

struct cpu cpus[MAXCPU];
int        ncpus = 1;

#define RFLAGS_MASK 0x44700UL

/*
 * Reprogram PAT entry 6 (selected by a PTE with PAT=1, PCD=1, PWT=0) from
 * its power-on default of UC- to Write-Combining (type 1). Nothing else
 * uses that (PAT,PCD,PWT) combination, so every other uncached mapping
 * (PWT=1, PCD=1 -> entry 3, strict UC) is unaffected. This must run before
 * any vmm_map_mmio_wc() mapping is created, and on every CPU: the PAT MSR
 * is per-CPU and the mapping must mean the same thing wherever it is used.
 */
static void pat_init(void)
{
    uint64_t pat = rdmsr(MSR_PAT);

    pat &= ~(0xFFUL << (6 * 8));
    pat |= (1UL << (6 * 8));
    wrmsr(MSR_PAT, pat);
}

static void smep_init(void)
{
    uint32_t r[4];

    cpuid(0, 0, r);
    if (r[0] < 7)
        return;
    cpuid(7, 0, r);
    if (r[1] & (1U << 7))
        write_cr4(read_cr4() | (1UL << 20));
}

/* Per-CPU MSR setup. Runs on the CPU being initialised, after gdt_init_cpu(). */
void cpu_setup(struct cpu *c)
{
    pat_init();
    smep_init();

    wrmsr(MSR_GS_BASE, (uint64_t)c);
    wrmsr(MSR_KERNEL_GS_BASE, 0);

    wrmsr(MSR_EFER, rdmsr(MSR_EFER) | EFER_SCE | EFER_NXE);
    wrmsr(MSR_STAR, ((uint64_t)0x10 << 48) | ((uint64_t)SEL_KCODE << 32));
    wrmsr(MSR_LSTAR, (uint64_t)syscall_entry);
    wrmsr(MSR_SFMASK, RFLAGS_MASK);
}

void cpu_init(void)
{
    cpus[0].self = &cpus[0];
    cpus[0].id   = 0;

    cpu_setup(&cpus[0]);
}
