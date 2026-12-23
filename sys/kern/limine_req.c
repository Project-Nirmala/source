#include <limine_req.h>

volatile uint64_t limine_base_revision[3] = LIMINE_BASE_REVISION(5);

volatile struct limine_hhdm_request hhdm_req = {
    .id = LIMINE_HHDM_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_rsdp_request rsdp_req = {
    .id = LIMINE_RSDP_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_smbios_request smbios_req = {
    .id = LIMINE_SMBIOS_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_executable_address_request exec_req = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_memmap_request memmap_req = {
    .id = LIMINE_MEMMAP_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_module_request module_req = {
    .id = LIMINE_MODULE_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_framebuffer_request framebuffer_req = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_executable_cmdline_request cmdline_req = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID, .revision = 0, .response = 0
};

volatile struct limine_mp_request mp_req = {
    .id = LIMINE_MP_REQUEST_ID, .revision = 0, .response = 0, .flags = 0
};

volatile struct limine_executable_file_request execfile_req = {
    .id = LIMINE_EXECUTABLE_FILE_REQUEST_ID, .revision = 0, .response = 0
};
