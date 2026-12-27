#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <file.h>
#include <vfs.h>
#include <sys/fcntl.h>
#include <sys/errno.h>

#define PROT_READ_BIT  1
#define PROT_WRITE_BIT 2
#define PROT_EXEC_BIT  4
#define MAP_SHARED_BIT 1
#define MAP_FIXED_BIT  0x10
#define MAP_ANON_BIT   0x20

#define MMAP_BASE  0x0000100000000000UL
#define MMAP_LIMIT 0x00007C0000000000UL

static uint64_t prot_flags(uint64_t prot)
{
    uint64_t f = 0;

    if (prot & (PROT_READ_BIT | PROT_WRITE_BIT | PROT_EXEC_BIT))
        f |= PTE_US;
    if (prot & PROT_WRITE_BIT)
        f |= PTE_RW;
    if (!(prot & PROT_EXEC_BIT))
        f |= PTE_NX;
    return f;
}

static void unmap_range(uint64_t pml4, uint64_t va, uint64_t len)
{
    uint64_t end = va + len;

    for (; va < end; va += PAGE_SIZE) {
        uint64_t pa = vmm_unmap(pml4, va);

        if (pa)
            pmm_free(pa);
    }
}

long sys_mmap(uint64_t addr, uint64_t len, uint64_t prot, uint64_t flags, uint64_t fd, uint64_t off)
{
    struct proc *p = curproc;
    struct file *f = NULL;
    uint64_t va, v, pflags;
    int devmap = 0;

    if (!len || (off & (PAGE_SIZE - 1)) || len > (1UL << 40))
        return -EINVAL;
    len = PAGE_ALIGN_UP(len);
    if (!(flags & MAP_ANON_BIT)) {
        f = fd_get((int)fd);
        if (!f)
            return -EBADF;
        if (f->vn->type == VCHR && f->vn->ops && f->vn->ops->mmap)
            devmap = 1;
        else if (f->vn->type != VREG)
            return -ENODEV;
        /* a mapping reads the file, so the descriptor must be readable */
        if ((f->flags & O_ACCMODE) == O_WRONLY)
            return -EACCES;
        if (!devmap && (flags & MAP_SHARED_BIT) && (prot & PROT_WRITE_BIT))
            return -ENOSYS;
    }
    if (flags & MAP_FIXED_BIT) {
        va = addr;
        if ((va & (PAGE_SIZE - 1)) || va < MMAP_BASE || va + len > MMAP_LIMIT || va + len < va)
            return -EINVAL;
        unmap_range(p->pml4, va, len);
    } else {
        va = p->mmap_next ? p->mmap_next : MMAP_BASE;
        if (va + len > MMAP_LIMIT)
            return -ENOMEM;
        p->mmap_next = va + len;
    }
    pflags = prot_flags(prot);
    if (devmap) {
        long pa = f->vn->ops->mmap(f->vn, off, len);

        if (pa < 0)
            return pa;
        for (v = va; v < va + len; v += PAGE_SIZE) {
            if (vmm_map(p->pml4, v, (uint64_t)pa + (v - va), pflags | PTE_PAT | PTE_PCD | PTE_DEV) < 0) {
                unmap_range(p->pml4, va, v - va);
                return -ENOMEM;
            }
        }
        return (long)va;
    }
    for (v = va; v < va + len; v += PAGE_SIZE) {
        paddr_t pa = pmm_alloc_zero();

        if (!pa || vmm_map(p->pml4, v, pa, pflags) < 0) {
            if (pa)
                pmm_free(pa);
            unmap_range(p->pml4, va, v - va);
            return -ENOMEM;
        }
        if (f) {
            vnode_read(f->vn, off + (v - va), P2V(pa), PAGE_SIZE);
        }
    }
    return (long)va;
}

long sys_munmap(uint64_t addr, uint64_t len)
{
    if ((addr & (PAGE_SIZE - 1)) || !len || addr + len < addr || addr + len > USER_TOP)
        return -EINVAL;
    len = PAGE_ALIGN_UP(len);
    unmap_range(curproc->pml4, addr, len);
    if (addr >= MMAP_BASE && addr + len == curproc->mmap_next)
        curproc->mmap_next = addr;
    return 0;
}

long sys_mprotect(uint64_t addr, uint64_t len, uint64_t prot)
{
    uint64_t va, nf = prot_flags(prot);

    if ((addr & (PAGE_SIZE - 1)) || addr + len < addr || addr + len > USER_TOP)
        return -EINVAL;
    len = PAGE_ALIGN_UP(len);
    for (va = addr; va < addr + len; va += PAGE_SIZE) {
        uint64_t *pte = vmm_pte(curproc->pml4, va);

        if (!pte || (!(*pte & PTE_P) && !PTE_IS_SWAPPED(*pte)))
            continue;
        *pte = (*pte & ~(PTE_US | PTE_RW | PTE_NX)) | nf;
        vmm_flush_va(curproc->pml4, va);
    }
    return 0;
}
