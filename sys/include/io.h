#ifndef _NIRMALA_IO_H
#define _NIRMALA_IO_H

#include <types.h>

void outb(uint16_t port, uint8_t v);
uint8_t inb(uint16_t port);
void outw(uint16_t port, uint16_t v);
uint16_t inw(uint16_t port);
void outl(uint16_t port, uint32_t v);
uint32_t inl(uint16_t port);
void insw(uint16_t port, void *buf, unsigned n);
void outsw(uint16_t port, const void *buf, unsigned n);

static inline void io_wait(void)
{
    outb(0x80, 0);
}

#endif
