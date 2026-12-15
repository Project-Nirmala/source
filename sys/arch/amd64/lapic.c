#include <cpu.h>
#include <mm.h>
#include <msr.h>
#include <kern.h>

#define LAPIC_PHYS      0xFEE00000UL
#define LAPIC_ID        0x020
#define LAPIC_TPR       0x080
#define LAPIC_EOI       0x0B0
#define LAPIC_SVR       0x0F0
#define LAPIC_ICR_LO    0x300
#define LAPIC_ICR_HI    0x310
#define LAPIC_LVT_LINT0 0x350
#define LAPIC_LVT_LINT1 0x360

#define SVR_ENABLE   0x100
#define SPURIOUS_VEC 0x2F

#define LVT_EXTINT   0x700
#define LVT_NMI      0x400
#define LVT_MASKED   0x10000

#define ICR_BUSY       (1u << 12)
#define ICR_ASSERT     (1u << 14)
#define ICR_NMI        (4u << 8)
#define ICR_ALL_BUT_ME (3u << 18)

static volatile uint32_t *lapic;
static bool x2apic;

static inline uint32_t rd(uint32_t reg) { return lapic[reg / 4]; }
static inline void     wr(uint32_t reg, uint32_t v) { lapic[reg / 4] = v; }

void lapic_init(void)
{
    uint64_t base = rdmsr(0x1B);

    if (!(base & (1UL << 11)))
        panic("LAPIC is disabled");
    if ((base & 0xFFFFF000UL) != LAPIC_PHYS)
        panic("unexpected LAPIC base: %lx", base);
    x2apic = (base & (1UL << 10)) != 0;

    lapic = vmm_map_mmio(LAPIC_PHYS, PAGE_SIZE);
    if (x2apic)
        return;     /* registers are MSRs now; we stay uniprocessor */

    wr(LAPIC_SVR, SVR_ENABLE | SPURIOUS_VEC);
    wr(LAPIC_LVT_LINT0, LVT_EXTINT);
    wr(LAPIC_LVT_LINT1, LVT_NMI);
}

/*
 * Application processors: the 8259 PIC is wired to the BSP only, so keep
 * LINT0 masked here. Interrupts reach us as IPIs from the BSP.
 */
void lapic_init_ap(void)
{
    wr(LAPIC_TPR, 0);
    wr(LAPIC_SVR, SVR_ENABLE | SPURIOUS_VEC);
    wr(LAPIC_LVT_LINT0, LVT_MASKED);
    wr(LAPIC_LVT_LINT1, LVT_MASKED);
}

bool lapic_ready(void)
{
    return lapic && !x2apic;
}

uint32_t lapic_id(void)
{
    return rd(LAPIC_ID) >> 24;
}

void lapic_eoi(void)
{
    wr(LAPIC_EOI, 0);
}

static void icr_wait(void)
{
    while (rd(LAPIC_ICR_LO) & ICR_BUSY)
        cpu_pause();
}

void lapic_ipi(uint32_t dest, int vector)
{
    icr_wait();
    wr(LAPIC_ICR_HI, dest << 24);
    wr(LAPIC_ICR_LO, (uint32_t)vector | ICR_ASSERT);
}

void lapic_nmi_others(void)
{
    icr_wait();
    wr(LAPIC_ICR_HI, 0);
    wr(LAPIC_ICR_LO, ICR_NMI | ICR_ASSERT | ICR_ALL_BUT_ME);
}
