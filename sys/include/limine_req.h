#ifndef _NIRMALA_LIMINE_REQ_H
#define _NIRMALA_LIMINE_REQ_H

#include <limine.h>

extern volatile uint64_t limine_base_revision[3];
extern volatile struct limine_hhdm_request hhdm_req;
extern volatile struct limine_rsdp_request rsdp_req;
extern volatile struct limine_smbios_request smbios_req;
extern volatile struct limine_executable_address_request exec_req;
extern volatile struct limine_memmap_request memmap_req;
extern volatile struct limine_module_request module_req;
extern volatile struct limine_framebuffer_request framebuffer_req;
extern volatile struct limine_executable_cmdline_request cmdline_req;
extern volatile struct limine_mp_request mp_req;
extern volatile struct limine_executable_file_request execfile_req;

#endif
