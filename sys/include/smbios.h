#ifndef _NIRMALA_SMBIOS_H
#define _NIRMALA_SMBIOS_H

#include <stdint.h>

extern char smbios_vendor[64];
extern char smbios_product[64];
extern char smbios_version[64];

void smbios_init(uint64_t entry32_pa, uint64_t entry64_pa);

#endif
