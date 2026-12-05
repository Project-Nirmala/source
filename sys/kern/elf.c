#include <elf.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>

#define SEGMENT_LIMIT (USER_STACK_TOP - 0x1000000UL)

#define PIE_BASE    0x40000000UL
#define INTERP_BASE 0x00007D0000000000UL

static int load_segment(struct vnode *vn, uint64_t pml4, uint64_t base, const struct elf64_phdr *ph)
{
    uint64_t vaddr = ph->p_vaddr + base;
    uint64_t start = PAGE_ALIGN_DOWN(vaddr);
    uint64_t end = PAGE_ALIGN_UP(vaddr + ph->p_memsz);
    uint64_t flags = PTE_US, va, off;

    if (ph->p_memsz == 0)
        return 0;
    if (vaddr < 0x10000 || vaddr + ph->p_memsz < vaddr ||
        end > SEGMENT_LIMIT || ph->p_filesz > ph->p_memsz ||
        ph->p_offset + ph->p_filesz < ph->p_offset ||
        ph->p_offset + ph->p_filesz > vn->size)
        return -ENOEXEC;
    if (ph->p_flags & PF_W)
        flags |= PTE_RW;
    if (!(ph->p_flags & PF_X))
        flags |= PTE_NX;

    for (va = start; va < end; va += PAGE_SIZE) {
        uint64_t *pte = vmm_pte(pml4, va);
        paddr_t pa;

        if (pte && (*pte & PTE_P)) {
            *pte |= flags & (PTE_RW);
            if (flags & PTE_NX)
                continue;
            *pte &= ~PTE_NX;
            continue;
        }
        pa = pmm_alloc_zero();
        if (!pa)
            return -ENOMEM;
        if (vmm_map(pml4, va, pa, flags) < 0) {
            pmm_free(pa);
            return -ENOMEM;
        }
    }

    for (off = 0; off < ph->p_filesz;) {
        uint64_t a = vaddr + off, pa;
        size_t chunk = PAGE_SIZE - (a & (PAGE_SIZE - 1));
        long n;

        if (chunk > ph->p_filesz - off)
            chunk = ph->p_filesz - off;
        if (!vmm_translate(pml4, a, &pa, NULL))
            return -ENOEXEC;
        n = vnode_read(vn, ph->p_offset + off, P2V(pa), chunk);
        if (n != (long)chunk)
            return -ENOEXEC;
        off += chunk;
    }
    return 0;
}

static int load_one(struct vnode *vn, uint64_t pml4, uint64_t dyn_base, int is_interp,
                    struct elf_info *info)
{
    struct elf64_ehdr eh;
    struct elf64_phdr *ph;
    uint64_t base = 0, top = 0;
    size_t bytes;
    int i, r = 0;

    if (vnode_read(vn, 0, &eh, sizeof(eh)) != (long)sizeof(eh))
        return -ENOEXEC;
    if (memcmp(eh.e_ident, "\177ELF", 4) || eh.e_ident[4] != 2 || eh.e_ident[5] != 1 ||
        eh.e_machine != EM_X86_64 ||
        eh.e_phentsize != sizeof(struct elf64_phdr) || eh.e_phnum == 0 || eh.e_phnum > 16)
        return -ENOEXEC;
    if (eh.e_type == ET_DYN)
        base = dyn_base;
    else if (eh.e_type != ET_EXEC || is_interp)
        return -ENOEXEC;
    if (eh.e_entry + base < 0x10000 || eh.e_entry + base >= SEGMENT_LIMIT)
        return -ENOEXEC;

    bytes = (size_t)eh.e_phnum * sizeof(*ph);
    ph = kmalloc(bytes);
    if (!ph)
        return -ENOMEM;
    if (vnode_read(vn, eh.e_phoff, ph, bytes) != (long)bytes) {
        kfree(ph);
        return -ENOEXEC;
    }
    info->phdr = 0;
    info->interp[0] = 0;
    for (i = 0; i < eh.e_phnum && r == 0; i++) {
        if (ph[i].p_type == PT_LOAD) {
            r = load_segment(vn, pml4, base, &ph[i]);
            if (PAGE_ALIGN_UP(ph[i].p_vaddr + base + ph[i].p_memsz) > top)
                top = PAGE_ALIGN_UP(ph[i].p_vaddr + base + ph[i].p_memsz);
            if (!info->phdr && eh.e_phoff >= ph[i].p_offset &&
                eh.e_phoff < ph[i].p_offset + ph[i].p_filesz)
                info->phdr = base + ph[i].p_vaddr + (eh.e_phoff - ph[i].p_offset);
        } else if (ph[i].p_type == PT_INTERP && !is_interp) {
            if (ph[i].p_filesz == 0 || ph[i].p_filesz >= ELF_INTERP_MAX ||
                vnode_read(vn, ph[i].p_offset, info->interp, ph[i].p_filesz) != (long)ph[i].p_filesz)
                r = -ENOEXEC;
            else
                info->interp[ph[i].p_filesz] = 0;
        }
    }
    kfree(ph);
    if (r == 0) {
        info->entry = eh.e_entry + base;
        info->top = top;
        info->phnum = eh.e_phnum;
        info->phent = sizeof(struct elf64_phdr);
    }
    return r;
}

int elf_load(struct vnode *vn, uint64_t pml4, struct vnode *cwd, struct elf_info *info)
{
    struct elf_info ii;
    struct vnode *ivn;
    int r;

    memset(info, 0, sizeof(*info));
    r = load_one(vn, pml4, PIE_BASE, 0, info);
    if (r < 0)
        return r;
    info->run_entry = info->entry;
    if (!info->interp[0])
        return 0;
    r = vfs_lookup(info->interp, cwd, &ivn);
    if (r < 0)
        return r;
    if (ivn->type != VREG || vfs_perm(ivn, VP_X) < 0)
        return -ENOEXEC;
    memset(&ii, 0, sizeof(ii));
    r = load_one(ivn, pml4, INTERP_BASE, 1, &ii);
    if (r < 0)
        return r;
    info->interp_base = INTERP_BASE;
    info->run_entry = ii.entry;
    return 0;
}
