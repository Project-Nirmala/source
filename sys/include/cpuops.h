#ifndef _NIRMALA_CPUOPS_H
#define _NIRMALA_CPUOPS_H

#include <stdint.h>

void cpu_pause(void);
void cpu_mfence(void);
void cpu_sfence(void);
void cpu_barrier(void);
void cpu_int3(void);
void cli(void);
void sti(void);
void hlt(void);

uint64_t read_cr0(void);
uint64_t read_cr2(void);
uint64_t read_cr3(void);
uint64_t read_cr4(void);
void write_cr0(uint64_t v);
void write_cr3(uint64_t v);
void write_cr4(uint64_t v);
void invlpg(uint64_t va);

void lidt(const void *desc);
void ltr(uint16_t sel);

void fninit(void);
void ldmxcsr(const uint32_t *v);
void fxsave(void *area);
void fxrstor(const void *area);

uint64_t cpu_rdtsc(void);
void cpuid(uint32_t leaf, uint32_t sub, uint32_t out[4]);
int cpu_rdrand(uint64_t *v);

#endif
