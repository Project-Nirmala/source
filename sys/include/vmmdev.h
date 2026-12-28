#ifndef _NIRMALA_VMMDEV_H
#define _NIRMALA_VMMDEV_H

#include <types.h>

void vmmdev_init(void);
bool vmmdev_pointer(uint32_t *x, uint32_t *y);
bool vmmdev_time(uint64_t *sec);
bool vmmdev_submit(paddr_t page);
bool vmmdev_present(void);

#endif
