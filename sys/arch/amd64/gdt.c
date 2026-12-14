#include <cpu.h>
#include <kern.h>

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

static _Alignas(16) struct {
    struct gdt_entry     e[5];
    struct gdt_tss_entry tss;
} gdt;

static _Alignas(8) struct tss tss;
static _Alignas(16) uint8_t ist1_stack[IST_STACK_SIZE];

extern void gdt_flush(const void *g);

static void tss_put64(int idx, uint64_t v)
{
    tss.w[idx] = (uint32_t)v;
    tss.w[idx + 1] = (uint32_t)(v >> 32);
}

static void set_seg(int i, uint8_t access, uint8_t gran)
{
    gdt.e[i].limit_lo = 0;
    gdt.e[i].base_lo  = 0;
    gdt.e[i].base_mid = 0;
    gdt.e[i].access   = access;
    gdt.e[i].gran     = gran;
    gdt.e[i].base_hi  = 0;
}

void tss_set_rsp0(uint64_t rsp0)
{
    tss_put64(TSS_RSP0, rsp0);
}

void gdt_init(void)
{
    struct dtr g;
    uint64_t tb = (uint64_t)&tss;
    uint32_t tl = sizeof(tss) - 1;

    memset(&gdt, 0, sizeof(gdt));
    memset(&tss, 0, sizeof(tss));

    set_seg(1, 0x9A, 0x20);
    set_seg(2, 0x92, 0x00);
    set_seg(3, 0xF2, 0x00);
    set_seg(4, 0xFA, 0x20);

    gdt.tss.limit_lo   = tl & 0xFFFF;
    gdt.tss.base_lo    = tb & 0xFFFF;
    gdt.tss.base_mid   = (tb >> 16) & 0xFF;
    gdt.tss.access     = 0x89;
    gdt.tss.gran       = (tl >> 16) & 0x0F;
    gdt.tss.base_hi    = (tb >> 24) & 0xFF;
    gdt.tss.base_upper = (uint32_t)(tb >> 32);

    tss_put64(TSS_IST1, (uint64_t)ist1_stack + IST_STACK_SIZE);
    tss.w[TSS_IOMAP] = (uint32_t)sizeof(tss) << 16;

    g.limit = sizeof(gdt) - 1;
    g.base  = (uint64_t)&gdt;
    gdt_flush(&g.limit);
    ltr(SEL_TSS);
}
