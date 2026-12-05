#include <vfs.h>
#include <kern.h>

extern struct vnode console_vnode;
extern void devfs_add_chr(struct vnode *vn);

static uint64_t rng_state;

static uint64_t rng_next(void)
{
    uint32_t lo, hi;

    if (!rng_state) {
        __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
        rng_state = (((uint64_t)hi << 32) | lo) ^ 0x9E3779B97F4A7C15UL;
        if (!rng_state)
            rng_state = 0x9E3779B97F4A7C15UL;
    }
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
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
