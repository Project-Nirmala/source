typedef unsigned long u64;
typedef long i64;
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

#define NULL ((void *)0)
#define PT_LOAD 1
#define PT_DYNAMIC 2
#define PT_PHDR 6
#define PF_X 1
#define PF_W 2
#define DT_NULL 0
#define DT_NEEDED 1
#define DT_HASH 4
#define DT_STRTAB 5
#define DT_SYMTAB 6
#define DT_RELA 7
#define DT_RELASZ 8
#define DT_INIT 12
#define DT_JMPREL 23
#define DT_PLTRELSZ 2
#define DT_INIT_ARRAY 25
#define DT_INIT_ARRAYSZ 27
#define DT_RUNPATH 29
#define R_64 1
#define R_COPY 5
#define R_GLOB_DAT 6
#define R_JUMP_SLOT 7
#define R_RELATIVE 8
#define AT_NULL 0
#define AT_PHDR 3
#define AT_PHNUM 5
#define AT_BASE 7
#define SHN_UNDEF 0
#define STB_WEAK 2
#define MAXOBJ 32
#define PAGE 4096UL

struct ehdr {
    u8 ident[16];
    u16 type, machine;
    u32 version;
    u64 entry, phoff, shoff;
    u32 flags;
    u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct phdr {
    u32 type, flags;
    u64 offset, vaddr, paddr, filesz, memsz, align;
};

struct dyn {
    i64 tag;
    u64 val;
};

struct sym {
    u32 name;
    u8 info, other;
    u16 shndx;
    u64 value, size;
};

struct rela {
    u64 offset, info;
    i64 addend;
};

struct obj {
    char name[64];
    u64 base;
    struct dyn *dyn;
    struct sym *symtab;
    const char *strtab;
    u32 *hash;
    struct rela *rela;
    u64 relasz;
    struct rela *jmprel;
    u64 pltrelsz;
    void (*init)(void);
    void (**init_arr)(void);
    u64 init_arrsz;
    const char *runpath;
    int is_main;
};

static struct obj objs[MAXOBJ];
static int nobjs;
static const char *libpath;

static long sc(long n, long a, long b, long c, long d, long e, long f)
{
    long r;
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;

    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return r;
}

static u64 slen(const char *s)
{
    u64 n = 0;

    while (s[n])
        n++;
    return n;
}

static int seq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void *mcpy(void *d, const void *s, u64 n)
{
    u8 *dp = d;
    const u8 *sp = s;

    while (n--)
        *dp++ = *sp++;
    return d;
}

static void mset(void *d, int c, u64 n)
{
    u8 *dp = d;

    while (n--)
        *dp++ = (u8)c;
}

static void die(const char *a, const char *b)
{
    sc(1, 2, (long)"ld.so: ", 7, 0, 0, 0);
    sc(1, 2, (long)a, (long)slen(a), 0, 0, 0);
    if (b) {
        sc(1, 2, (long)": ", 2, 0, 0, 0);
        sc(1, 2, (long)b, (long)slen(b), 0, 0, 0);
    }
    sc(1, 2, (long)"\n", 1, 0, 0, 0);
    for (;;)
        sc(60, 127, 0, 0, 0, 0, 0);
}

static u32 elf_hash(const char *s)
{
    u32 h = 0, g;

    while (*s) {
        h = (h << 4) + (u8)*s++;
        g = h & 0xf0000000u;
        if (g)
            h ^= g >> 24;
        h &= ~g;
    }
    return h;
}

static void parse_dyn(struct obj *o)
{
    struct dyn *d;

    for (d = o->dyn; d->tag != DT_NULL; d++) {
        switch (d->tag) {
        case DT_HASH: o->hash = (u32 *)(o->base + d->val); break;
        case DT_STRTAB: o->strtab = (const char *)(o->base + d->val); break;
        case DT_SYMTAB: o->symtab = (struct sym *)(o->base + d->val); break;
        case DT_RELA: o->rela = (struct rela *)(o->base + d->val); break;
        case DT_RELASZ: o->relasz = d->val; break;
        case DT_JMPREL: o->jmprel = (struct rela *)(o->base + d->val); break;
        case DT_PLTRELSZ: o->pltrelsz = d->val; break;
        case DT_INIT: o->init = (void (*)(void))(o->base + d->val); break;
        case DT_INIT_ARRAY: o->init_arr = (void (**)(void))(o->base + d->val); break;
        case DT_INIT_ARRAYSZ: o->init_arrsz = d->val; break;
        case DT_RUNPATH: o->runpath = (const char *)d->val; break;
        }
    }
    if (o->runpath)
        o->runpath = o->strtab + (u64)o->runpath;
}

static struct sym *find_in(struct obj *o, const char *name, u32 h)
{
    u32 nbucket, i;

    if (!o->hash || !o->symtab)
        return NULL;
    nbucket = o->hash[0];
    for (i = o->hash[2 + h % nbucket]; i; i = o->hash[2 + nbucket + i]) {
        struct sym *s = &o->symtab[i];

        if (s->shndx != SHN_UNDEF && seq(o->strtab + s->name, name))
            return s;
    }
    return NULL;
}

static u64 lookup(const char *name, int skip_main, struct sym **out)
{
    u32 h = elf_hash(name);
    int i;

    for (i = skip_main ? 1 : 0; i < nobjs; i++) {
        struct sym *s = find_in(&objs[i], name, h);

        if (s) {
            if (out)
                *out = s;
            return objs[i].base + s->value;
        }
    }
    return 0;
}

static int exists_open(const char *dir, u64 dl, const char *name, char *out)
{
    u64 nl = slen(name);

    if (dl + nl + 2 > 256)
        return -1;
    mcpy(out, dir, dl);
    out[dl] = '/';
    mcpy(out + dl + 1, name, nl + 1);
    return (int)sc(2, (long)out, 0, 0, 0, 0, 0);
}

static int open_lib(const char *name, struct obj *main)
{
    char path[256];
    const char *dirs[3];
    int fd, i, k;

    if (name[0] == '/')
        return (int)sc(2, (long)name, 0, 0, 0, 0, 0);
    if (libpath) {
        const char *p = libpath;

        while (*p) {
            const char *e = p;

            while (*e && *e != ':')
                e++;
            fd = exists_open(p, (u64)(e - p), name, path);
            if (fd >= 0)
                return fd;
            p = *e ? e + 1 : e;
        }
    }
    dirs[0] = main->runpath;
    dirs[1] = "/lib";
    dirs[2] = "/usr/lib";
    for (k = 0; k < 3; k++) {
        if (!dirs[k])
            continue;
        i = (int)slen(dirs[k]);
        fd = exists_open(dirs[k], (u64)i, name, path);
        if (fd >= 0)
            return fd;
    }
    return -1;
}

static struct obj *load_lib(const char *name, struct obj *main)
{
    struct ehdr eh;
    struct phdr ph[16];
    struct obj *o;
    u64 lo = ~0UL, hi = 0, base;
    long res;
    int fd, i;

    for (i = 0; i < nobjs; i++)
        if (seq(objs[i].name, name))
            return &objs[i];
    if (nobjs == MAXOBJ)
        die("too many libraries", name);
    fd = open_lib(name, main);
    if (fd < 0)
        die("cannot find library", name);
    if (sc(0, fd, (long)&eh, sizeof(eh), 0, 0, 0) != (long)sizeof(eh) ||
        eh.ident[0] != 0x7f || eh.phnum > 16 || eh.phnum == 0)
        die("bad library", name);
    sc(8, fd, (long)eh.phoff, 0, 0, 0, 0);
    if (sc(0, fd, (long)ph, (long)eh.phnum * (long)sizeof(struct phdr), 0, 0, 0) !=
        (long)eh.phnum * (long)sizeof(struct phdr))
        die("bad library", name);
    for (i = 0; i < eh.phnum; i++) {
        if (ph[i].type != PT_LOAD)
            continue;
        if ((ph[i].vaddr & ~(PAGE - 1)) < lo)
            lo = ph[i].vaddr & ~(PAGE - 1);
        if (((ph[i].vaddr + ph[i].memsz + PAGE - 1) & ~(PAGE - 1)) > hi)
            hi = (ph[i].vaddr + ph[i].memsz + PAGE - 1) & ~(PAGE - 1);
    }
    if (hi <= lo)
        die("empty library", name);
    res = sc(9, 0, (long)(hi - lo), 3, 0x22, -1, 0);
    if (res < 0 && res > -4096)
        die("out of memory", name);
    base = (u64)res - lo;
    for (i = 0; i < eh.phnum; i++) {
        u64 va, fend, mend, off;
        int prot;

        if (ph[i].type != PT_LOAD)
            continue;
        va = (base + ph[i].vaddr) & ~(PAGE - 1);
        off = ph[i].offset & ~(PAGE - 1);
        fend = (base + ph[i].vaddr + ph[i].filesz + PAGE - 1) & ~(PAGE - 1);
        mend = (base + ph[i].vaddr + ph[i].memsz + PAGE - 1) & ~(PAGE - 1);
        prot = 1 | ((ph[i].flags & PF_W) ? 2 : 0) | ((ph[i].flags & PF_X) ? 4 : 0);
        if (fend > va) {
            res = sc(9, (long)va, (long)(fend - va), prot, 0x12, fd, (long)off);
            if (res < 0 && res > -4096)
                die("cannot map library", name);
        }
        if (ph[i].memsz > ph[i].filesz && (ph[i].flags & PF_W)) {
            u64 z = base + ph[i].vaddr + ph[i].filesz;

            if (fend > z)
                mset((void *)z, 0, fend - z);
            if (mend > fend) {
                res = sc(9, (long)fend, (long)(mend - fend), 3, 0x32, -1, 0);
                if (res < 0 && res > -4096)
                    die("cannot map bss", name);
            }
        }
    }
    sc(3, fd, 0, 0, 0, 0, 0);
    o = &objs[nobjs++];
    mset(o, 0, sizeof(*o));
    for (i = 0; name[i] && i < 63; i++)
        o->name[i] = name[i];
    o->base = base;
    for (i = 0; i < eh.phnum; i++)
        if (ph[i].type == PT_DYNAMIC)
            o->dyn = (struct dyn *)(base + ph[i].vaddr);
    if (!o->dyn)
        die("library has no dynamic section", name);
    parse_dyn(o);
    return o;
}

static void load_needed(void)
{
    int i;

    for (i = 0; i < nobjs; i++) {
        struct dyn *d;

        for (d = objs[i].dyn; d->tag != DT_NULL; d++)
            if (d->tag == DT_NEEDED)
                load_lib(objs[i].strtab + d->val, &objs[0]);
    }
}

static void do_relocs(struct obj *o, struct rela *r, u64 size)
{
    u64 n = size / sizeof(struct rela), i;

    for (i = 0; i < n; i++) {
        u64 type = r[i].info & 0xffffffffUL, si = r[i].info >> 32;
        u64 *where = (u64 *)(o->base + r[i].offset);
        u64 s = 0;
        struct sym *sy = NULL, *def = NULL;

        if (type == R_RELATIVE) {
            *where = o->base + (u64)r[i].addend;
            continue;
        }
        if (si) {
            sy = &o->symtab[si];
            s = lookup(o->strtab + sy->name, type == R_COPY, &def);
            if (!s && (sy->info >> 4) != STB_WEAK && sy->shndx == SHN_UNDEF)
                die("undefined symbol", o->strtab + sy->name);
        }
        switch (type) {
        case R_64: *where = s + (u64)r[i].addend; break;
        case R_GLOB_DAT:
        case R_JUMP_SLOT: *where = s; break;
        case R_COPY:
            if (s && def)
                mcpy(where, (void *)s, def->size);
            break;
        default:
            die("unsupported relocation", o->name);
        }
    }
}

static void self_relocate(u64 base)
{
    struct ehdr *eh = (struct ehdr *)base;
    struct phdr *ph = (struct phdr *)(base + eh->phoff);
    struct dyn *d = NULL;
    struct rela *r = NULL;
    u64 sz = 0, i;

    for (i = 0; i < eh->phnum; i++)
        if (ph[i].type == PT_DYNAMIC)
            d = (struct dyn *)(base + ph[i].vaddr);
    if (!d)
        return;
    for (; d->tag != DT_NULL; d++) {
        if (d->tag == DT_RELA)
            r = (struct rela *)(base + d->val);
        else if (d->tag == DT_RELASZ)
            sz = d->val;
    }
    for (i = 0; r && i < sz / sizeof(*r); i++)
        if ((r[i].info & 0xffffffffUL) == R_RELATIVE)
            *(u64 *)(base + r[i].offset) = base + (u64)r[i].addend;
}

static void run_init(struct obj *o)
{
    u64 i;

    if (o->init)
        o->init();
    for (i = 0; o->init_arr && i < o->init_arrsz / sizeof(void *); i++)
        if (o->init_arr[i] && o->init_arr[i] != (void (*)(void))~0UL)
            o->init_arr[i]();
}

u64 ld_main(u64 *sp)
{
    u64 argc = sp[0], *p = sp + argc + 2, *av;
    u64 at_phdr = 0, at_phnum = 0, at_base = 0, at_entry = 0, i;
    char **envp = (char **)(sp + argc + 2);
    struct phdr *ph;
    struct obj *m;

    while (*p)
        p++;
    for (av = p + 1; av[0] != AT_NULL; av += 2) {
        if (av[0] == AT_PHDR) at_phdr = av[1];
        else if (av[0] == AT_PHNUM) at_phnum = av[1];
        else if (av[0] == AT_BASE) at_base = av[1];
        else if (av[0] == 9) at_entry = av[1];
    }
    self_relocate(at_base);
    for (; *envp; envp++) {
        const char *e = *envp;

        if (e[0] == 'L' && e[1] == 'D' && e[2] == '_' && e[3] == 'L' && e[4] == 'I' &&
            e[5] == 'B' && e[6] == 'R' && e[7] == 'A' && e[8] == 'R' && e[9] == 'Y' &&
            e[10] == '_' && e[11] == 'P' && e[12] == 'A' && e[13] == 'T' && e[14] == 'H' &&
            e[15] == '=')
            libpath = e + 16;
    }
    m = &objs[nobjs++];
    m->is_main = 1;
    m->name[0] = 0;
    ph = (struct phdr *)at_phdr;
    for (i = 0; i < at_phnum; i++)
        if (ph[i].type == PT_PHDR)
            m->base = at_phdr - ph[i].vaddr;
    for (i = 0; i < at_phnum; i++)
        if (ph[i].type == PT_DYNAMIC)
            m->dyn = (struct dyn *)(m->base + ph[i].vaddr);
    if (!m->dyn)
        return at_entry;
    parse_dyn(m);
    load_needed();
    for (i = (u64)nobjs; i-- > 0;) {
        do_relocs(&objs[i], objs[i].rela, objs[i].relasz);
        do_relocs(&objs[i], objs[i].jmprel, objs[i].pltrelsz);
    }
    for (i = (u64)nobjs; i-- > 1;)
        run_init(&objs[i]);
    return at_entry;
}

__asm__(".text\n.global _start\n_start:\n"
        "xorl %ebp, %ebp\n"
        "movq %rsp, %r12\n"
        "movq %rsp, %rdi\n"
        "andq $-16, %rsp\n"
        "call ld_main\n"
        "movq %r12, %rsp\n"
        "xorl %edx, %edx\n"
        "jmp *%rax\n");
