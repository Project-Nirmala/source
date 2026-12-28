#ifndef _NIRMALA_VMWARE_H
#define _NIRMALA_VMWARE_H

#include <types.h>

bool vmware_present(void);
uint32_t vmware_call(uint32_t cmd, uint32_t *b);

#endif
