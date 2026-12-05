#include <vfs.h>
#include <kern.h>

extern struct vnode console_vnode;
extern void devfs_add_chr(struct vnode *vn);

static uint64_t rng_state;

static uint64_t rdtsc64(void)
{
    uint32_t lo, hi;

    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static int have_rdrand(void)
{
    uint32_t a = 1, b, c = 0, d;

    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (c >> 30) & 1;
}

static uint64_t hw_random(void)
{
    uint64_t v = 0;
    unsigned char ok = 0;
    int i;

    if (!have_rdrand())
        return 0;
    for (i = 0; i < 10 && !ok; i++)
        __asm__ volatile("rdrand %0; setc %1" : "=r"(v), "=qm"(ok) : : "cc");
    return ok ? v : 0;
}

static uint64_t mix64(uint64_t z)
{
    z += 0x9E3779B97F4A7C15UL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9UL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBUL;
    return z ^ (z >> 31);
}

static uint64_t rng_next(void)
{
    rng_state = mix64(rng_state ^ rdtsc64() ^ hw_random());
    return rng_state;
}

static long null_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    (void)vn;
    (void)off;
    (void)buf;
    (void)n;
    return 0;
}

static long null_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)vn;
    (void)off;
    (void)buf;
    return (long)n;
}

static long zero_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    (void)vn;
    (void)off;
    memset(buf, 0, n);
    return (long)n;
}

static long full_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)vn;
    (void)off;
    (void)buf;
    (void)n;
    return -28;
}

static long random_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    uint8_t *p = buf;
    size_t i = 0;

    (void)vn;
    (void)off;
    while (i < n) {
        uint64_t v = rng_next();
        size_t k;

        for (k = 0; k < 8 && i < n; k++, i++)
            p[i] = (uint8_t)(v >> (k * 8));
    }
    return (long)n;
}

static const struct vnops null_ops = { .read = null_read, .write = null_write };
static const struct vnops zero_ops = { .read = zero_read, .write = null_write };
static const struct vnops full_ops = { .read = zero_read, .write = full_write };
static const struct vnops random_ops = { .read = random_read, .write = null_write };

static struct vnode null_vnode = { .type = VCHR, .ops = &null_ops, .name = "null", .mode = 020666 };
static struct vnode zero_vnode = { .type = VCHR, .ops = &zero_ops, .name = "zero", .mode = 020666 };
static struct vnode full_vnode = { .type = VCHR, .ops = &full_ops, .name = "full", .mode = 020666 };
static struct vnode random_vnode = { .type = VCHR, .ops = &random_ops, .name = "random", .mode = 020666 };
static struct vnode urandom_vnode = { .type = VCHR, .ops = &random_ops, .name = "urandom", .mode = 020666 };

void nulldev_init(void)
{
    devfs_add_chr(&null_vnode);
    devfs_add_chr(&zero_vnode);
    devfs_add_chr(&full_vnode);
    devfs_add_chr(&random_vnode);
    devfs_add_chr(&urandom_vnode);
}
