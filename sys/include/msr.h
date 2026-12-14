#ifndef _NIRMALA_MSR_H
#define _NIRMALA_MSR_H

#include <types.h>

#define MSR_EFER            0xC0000080
#define MSR_STAR            0xC0000081
#define MSR_LSTAR           0xC0000082
#define MSR_SFMASK          0xC0000084
#define MSR_GS_BASE         0xC0000101
#define MSR_KERNEL_GS_BASE  0xC0000102
#define MSR_PAT             0x277

#define EFER_SCE (1UL << 0)
#define EFER_NXE (1UL << 11)

uint64_t rdmsr(uint32_t msr);
void wrmsr(uint32_t msr, uint64_t v);

#endif
