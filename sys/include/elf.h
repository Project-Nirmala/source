#ifndef _NIRMALA_ELF_H
#define _NIRMALA_ELF_H

#include <types.h>
#include <vfs.h>

#define ET_EXEC    2
#define ET_DYN     3
#define PT_INTERP  3
#define PT_PHDR    6
#define ELF_INTERP_MAX 128
#define EM_X86_64  62
#define PT_LOAD    1
#define PF_X       1
#define PF_W       2
#define PF_R       4

struct elf64_ehdr {
    uint8_t  e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
};

struct elf64_phdr {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
};

struct elf_info {
    uint64_t entry;
    uint64_t run_entry;
    uint64_t top;
    uint64_t phdr;
    uint64_t phnum;
    uint64_t phent;
    uint64_t interp_base;
    char     interp[ELF_INTERP_MAX];
};

int elf_load(struct vnode *vn, uint64_t pml4, struct vnode *cwd, struct elf_info *info);

#endif
