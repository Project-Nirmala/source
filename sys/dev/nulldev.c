#include <vfs.h>
#include <kern.h>

extern struct vnode console_vnode;
extern void devfs_add_chr(struct vnode *vn);

static uint32_t rng_key[8];
static uint64_t rng_count;

static uint64_t rdtsc64(void)
{
    return cpu_rdtsc();
}

static int have_rdrand(void)
{
    uint32_t r[4];

    cpuid(1, 0, r);
    return (r[2] >> 30) & 1;
}

static uint64_t hw_random(void)
{
    uint64_t v = 0;
    int ok = 0, i;

    if (!have_rdrand())
        return 0;
    for (i = 0; i < 10 && !ok; i++)
        ok = cpu_rdrand(&v);
    return ok ? v : 0;
}

#define ROTL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))
#define QR(a, b, c, d) \
    (a += b, d = ROTL(d ^ a, 16), c += d, b = ROTL(b ^ c, 12), \
     a += b, d = ROTL(d ^ a, 8), c += d, b = ROTL(b ^ c, 7))

static void chacha_block(const uint32_t in[16], uint32_t out[16])
{
    int i;

    for (i = 0; i < 16; i++)
        out[i] = in[i];
    for (i = 0; i < 10; i++) {
        QR(out[0], out[4], out[8], out[12]);
        QR(out[1], out[5], out[9], out[13]);
        QR(out[2], out[6], out[10], out[14]);
        QR(out[3], out[7], out[11], out[15]);
        QR(out[0], out[5], out[10], out[15]);
        QR(out[1], out[6], out[11], out[12]);
        QR(out[2], out[7], out[8], out[13]);
        QR(out[3], out[4], out[9], out[14]);
    }
    for (i = 0; i < 16; i++)
        out[i] += in[i];
}

static void rng_stir(void)
{
    int i;

    for (i = 0; i < 8; i++) {
        uint64_t hw = hw_random();

        rng_key[i] ^= (uint32_t)rdtsc64() ^ (uint32_t)hw ^ (uint32_t)(hw >> 32);
    }
}

void random_fill(void *buf, size_t n)
{
    uint32_t in[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
    uint32_t out[16];
    uint8_t *p = buf;
    size_t i, take;

    rng_stir();
    for (i = 0; i < 8; i++)
        in[4 + i] = rng_key[i];
    in[14] = (uint32_t)rng_count;
    in[15] = (uint32_t)(rng_count >> 32);
    rng_count++;
    chacha_block(in, out);
    for (i = 0; i < 8; i++)
        rng_key[i] = out[i];
    while (n) {
        in[12]++;
        chacha_block(in, out);
        take = n < sizeof(out) ? n : sizeof(out);
        memcpy(p, out, take);
        p += take;
        n -= take;
    }
    memset(in, 0, sizeof(in));
    memset(out, 0, sizeof(out));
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
    (void)vn;
    (void)off;
    random_fill(buf, n);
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
