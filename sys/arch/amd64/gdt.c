#include <cpu.h>
#include <kern.h>
#include <proc.h>

struct gdt_entry {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_hi;
};

struct gdt_tss_entry {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_hi;
    uint32_t base_upper;
    uint32_t reserved;
};

struct tss {
    uint32_t w[26];
};

_Static_assert(sizeof(struct gdt_entry) == 8, "gdt_entry size");
_Static_assert(sizeof(struct gdt_tss_entry) == 16, "gdt_tss_entry size");
_Static_assert(sizeof(struct tss) == 104, "tss size");

#define TSS_RSP0  1
#define TSS_IST1  9
#define TSS_IOMAP 25

#define IST_STACK_SIZE 16384

struct gdt_img {
    struct gdt_entry     e[5];
    struct gdt_tss_entry tss;
};

static _Alignas(16) struct gdt_img gdts[MAXCPU];
static _Alignas(8)  struct tss     tsses[MAXCPU];
static _Alignas(16) uint8_t        ist1_stacks[MAXCPU][IST_STACK_SIZE];

extern void gdt_flush(const void *g);

static void tss_put64(struct tss *t, int idx, uint64_t v)
{
    t->w[idx] = (uint32_t)v;
    t->w[idx + 1] = (uint32_t)(v >> 32);
}

static void set_seg(struct gdt_img *g, int i, uint8_t access, uint8_t gran)
{
    g->e[i].limit_lo = 0;
    g->e[i].base_lo  = 0;
    g->e[i].base_mid = 0;
    g->e[i].access   = access;
    g->e[i].gran     = gran;
    g->e[i].base_hi  = 0;
}

/* Sets the ring-0 stack of the TSS of the CPU we are running on. */
void tss_set_rsp0(uint64_t rsp0)
{
    tss_put64(&tsses[this_cpu()->id], TSS_RSP0, rsp0);
}

/*
 * Every CPU gets its own GDT and TSS: a TSS descriptor is marked busy by
 * ltr, so it cannot be shared, and rsp0/IST1 are per-CPU anyway. The
 * caller must set the GS base afterwards: reloading %gs here clears it.
 */
void gdt_init_cpu(int id)
{
    struct dtr g;
    struct gdt_img *gd = &gdts[id];
    struct tss *t = &tsses[id];
    uint64_t tb = (uint64_t)t;
    uint32_t tl = sizeof(*t) - 1;

    memset(gd, 0, sizeof(*gd));
    memset(t, 0, sizeof(*t));

    set_seg(gd, 1, 0x9A, 0x20);
    set_seg(gd, 2, 0x92, 0x00);
    set_seg(gd, 3, 0xF2, 0x00);
    set_seg(gd, 4, 0xFA, 0x20);

    gd->tss.limit_lo   = tl & 0xFFFF;
    gd->tss.base_lo    = tb & 0xFFFF;
    gd->tss.base_mid   = (tb >> 16) & 0xFF;
    gd->tss.access     = 0x89;
    gd->tss.gran       = (tl >> 16) & 0x0F;
    gd->tss.base_hi    = (tb >> 24) & 0xFF;
    gd->tss.base_upper = (uint32_t)(tb >> 32);

    tss_put64(t, TSS_IST1, (uint64_t)ist1_stacks[id] + IST_STACK_SIZE);
    t->w[TSS_IOMAP] = (uint32_t)sizeof(*t) << 16;

    g.limit = sizeof(*gd) - 1;
    g.base  = (uint64_t)gd;
    gdt_flush(&g.limit);
    ltr(SEL_TSS);
}

void gdt_init(void)
{
    gdt_init_cpu(0);
}
