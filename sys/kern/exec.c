#include <exec.h>
#include <elf.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>

static int user_write(uint64_t pml4, uint64_t va, const void *src, size_t len)
{
    const uint8_t *s = src;

    while (len) {
        uint64_t pa;
        size_t chunk = PAGE_SIZE - (va & (PAGE_SIZE - 1));

        if (chunk > len)
            chunk = len;
        if (!vmm_translate(pml4, va, &pa, NULL))
            return -EFAULT;
        memcpy(P2V(pa), s, chunk);
        va += chunk;
        s += chunk;
        len -= chunk;
    }
    return 0;
}

static int stack_setup(uint64_t pml4, char *const argv[], char *const envp[],
                       const struct elf_info *ei, uint64_t *rsp_out)
{
    uint64_t sp = USER_STACK_TOP, *ptrs, *frame;
    size_t strbytes = 0, words;
    int argc = 0, envc = 0, i, r = 0;

    for (i = 0; i < USER_STACK_PAGES; i++) {
        paddr_t pa = pmm_alloc_zero();
        if (!pa || vmm_map(pml4, USER_STACK_TOP - (uint64_t)(i + 1) * PAGE_SIZE, pa,
                           PTE_RW | PTE_US | PTE_NX) < 0)
            return -ENOMEM;
    }

    while (argv && argv[argc])
        strbytes += strlen(argv[argc++]) + 1;
    while (envp && envp[envc])
        strbytes += strlen(envp[envc++]) + 1;
    if (argc > EXEC_MAX_ARGS || envc > EXEC_MAX_ARGS || strbytes > EXEC_MAX_STRBYTES)
        return -E2BIG;

    ptrs = kmalloc((size_t)(argc + envc + 2) * sizeof(uint64_t));
    if (!ptrs)
        return -ENOMEM;

    for (i = envc - 1; i >= 0 && r == 0; i--) {
        size_t len = strlen(envp[i]) + 1;
        sp -= len;
        ptrs[argc + 1 + i] = sp;
        r = user_write(pml4, sp, envp[i], len);
    }
    for (i = argc - 1; i >= 0 && r == 0; i--) {
        size_t len = strlen(argv[i]) + 1;
        sp -= len;
        ptrs[i] = sp;
        r = user_write(pml4, sp, argv[i], len);
    }
    if (r < 0) {
        kfree(ptrs);
        return r;
    }

    sp &= ~15UL;
    words = 1 + (size_t)(argc + 1) + (size_t)(envc + 1) + 14;
    if (words & 1)
        sp -= 8;
    sp -= words * 8;

    frame = kzalloc(words * sizeof(uint64_t));
    if (!frame) {
        kfree(ptrs);
        return -ENOMEM;
    }
    frame[0] = (uint64_t)argc;
    for (i = 0; i < argc; i++)
        frame[1 + i] = ptrs[i];
    for (i = 0; i < envc; i++)
        frame[1 + argc + 1 + i] = ptrs[argc + 1 + i];
    {
        uint64_t *av = &frame[1 + argc + 1 + envc + 1];

        av[0] = 3;  av[1] = ei->phdr;
        av[2] = 4;  av[3] = ei->phent;
        av[4] = 5;  av[5] = ei->phnum;
        av[6] = 6;  av[7] = PAGE_SIZE;
        av[8] = 7;  av[9] = ei->interp_base;
        av[10] = 9; av[11] = ei->entry;
    }

    r = user_write(pml4, sp, frame, words * sizeof(uint64_t));
    kfree(frame);
    kfree(ptrs);
    if (r < 0)
        return r;
    *rsp_out = sp;
    return 0;
}

#define SHEBANG_DEPTH 4

static int exec_prepare_depth(const char *path, struct vnode *cwd, char *const argv[],
                              char *const envp[], struct exec_image *img, int depth)
{
    struct vnode *vn;
    uint64_t pml4;
    char line[ELF_INTERP_MAX + 2];
    int r;

    r = vfs_lookup(path, cwd, &vn);
    if (r < 0)
        return r;
    if (vn->type != VREG || vfs_perm(vn, VP_X) < 0)
        return -EACCES;
    r = (int)vnode_read(vn, 0, line, sizeof(line) - 1);
    if (r >= 2 && line[0] == '#' && line[1] == '!') {
        char *interp, *arg = NULL, *nl, *p;
        char **nargv;
        int argc = 0, k = 0, i;

        if (depth >= SHEBANG_DEPTH)
            return -ELOOP;
        line[r] = 0;
        for (nl = line + 2; *nl && *nl != '\n'; nl++)
            ;
        if (!*nl && r == (int)sizeof(line) - 1)
            return -ENOEXEC;
        *nl = 0;
        for (p = line + 2; *p == ' ' || *p == '\t'; p++)
            ;
        interp = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (*p) {
            *p++ = 0;
            while (*p == ' ' || *p == '\t')
                p++;
            if (*p)
                arg = p;
        }
        if (!*interp)
            return -ENOEXEC;
        while (argv && argv[argc])
            argc++;
        nargv = kmalloc((size_t)(argc + 4) * sizeof(char *));
        if (!nargv)
            return -ENOMEM;
        nargv[k++] = interp;
        if (arg)
            nargv[k++] = arg;
        nargv[k++] = (char *)path;
        for (i = 1; i < argc; i++)
            nargv[k++] = argv[i];
        nargv[k] = NULL;
        r = exec_prepare_depth(interp, cwd, nargv, envp, img, depth + 1);
        kfree(nargv);
        return r;
    }
    pml4 = vmm_new_user();
    if (!pml4)
        return -ENOMEM;
    r = elf_load(vn, pml4, cwd, &img->elf);
    if (r == 0) {
        img->entry = img->elf.run_entry;
        img->brk = img->elf.top;
        r = stack_setup(pml4, argv, envp, &img->elf, &img->rsp);
    }
    if (r < 0) {
        vmm_destroy_user(pml4);
        return r;
    }
    img->pml4 = pml4;
    img->mode = vn->mode;
    img->uid = vn->uid;
    img->gid = vn->gid;
    return 0;
}

int exec_prepare(const char *path, struct vnode *cwd, char *const argv[],
                 char *const envp[], struct exec_image *img)
{
    return exec_prepare_depth(path, cwd, argv, envp, img, 0);
}

void exec_commit(struct proc *p, const struct exec_image *img, struct trapframe *tf)
{
    uint64_t old = p->pml4;

    p->pml4 = img->pml4;
    if (img->mode & 04000)
        p->euid = img->uid;
    if (img->mode & 02000)
        p->egid = img->gid;
    p->suid = p->euid;
    p->sgid = p->egid;
    p->brk_start = p->brk = img->brk;
    for (int i = 0; i < 32; i++)
        if (p->sig_handler[i] > 1)
            p->sig_handler[i] = 0;
    p->sig_restorer = 0;
    for (int i = 0; i < NOFILE; i++) {
        if (p->fds[i] && (p->fdflags[i] & 1)) {
            struct file *cf = p->fds[i];

            p->fds[i] = NULL;
            file_unref(cf);
        }
        p->fdflags[i] = 0;
    }
    fpu_reset(proc_fpu(p));
    fpu_restore(proc_fpu(p));
    vmm_switch(img->pml4);
    if (old != kernel_pml4)
        vmm_destroy_user(old);
    memset(tf, 0, sizeof(*tf));
    tf->rip = img->entry;
    tf->cs = SEL_UCODE;
    tf->ss = SEL_UDATA;
    tf->rflags = 0x202;
    tf->rsp = img->rsp;
}
