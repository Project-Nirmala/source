#include <fpu.h>
#include <kern.h>

struct fpu_state {
    _Alignas(16) uint8_t b[FPU_AREA_SIZE];
};

static struct fpu_state template_state;

void fpu_init_cpu(void)
{
    uint64_t cr0, cr4;
    uint32_t mxcsr = 0x1F80;

    cr0 = read_cr0();
    cr0 &= ~(1UL << 2);
    cr0 |= 1UL << 1;
    write_cr0(cr0);
    cr4 = read_cr4();
    cr4 |= (1UL << 9) | (1UL << 10);
    write_cr4(cr4);
    fninit();
    ldmxcsr(&mxcsr);
}

void fpu_init(void)
{
    fpu_init_cpu();
    fxsave(&template_state);
}

void *fpu_align(void *raw)
{
    return (void *)(((uintptr_t)raw + 15) & ~(uintptr_t)15);
}

void fpu_save(void *area)
{
    fxsave(area);
}

void fpu_restore(const void *area)
{
    fxrstor(area);
}

void fpu_reset(void *area)
{
    memcpy(area, &template_state, FPU_AREA_SIZE);
}
