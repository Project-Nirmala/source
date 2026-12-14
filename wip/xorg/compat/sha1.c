#include <string.h>
#include "sha1.h"

#define ROL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))

static void block(uint32_t st[5], const unsigned char *p)
{
    uint32_t w[80], a, b, c, d, e, t;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (; i < 80; i++)
        w[i] = ROL(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    a = st[0]; b = st[1]; c = st[2]; d = st[3]; e = st[4];
    for (i = 0; i < 80; i++) {
        uint32_t f, k;

        if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6; }
        t = ROL(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROL(b, 30); b = a; a = t;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d; st[4] += e;
}

void SHA1Init(SHA1_CTX *c)
{
    c->state[0] = 0x67452301; c->state[1] = 0xEFCDAB89; c->state[2] = 0x98BADCFE;
    c->state[3] = 0x10325476; c->state[4] = 0xC3D2E1F0;
    c->count = 0;
}

void SHA1Update(SHA1_CTX *c, const void *data, size_t len)
{
    const unsigned char *p = data;
    size_t have = (size_t)(c->count & 63);

    c->count += len;
    if (have) {
        size_t n = 64 - have;

        if (n > len) n = len;
        memcpy(c->buf + have, p, n);
        p += n; len -= n; have += n;
        if (have < 64) return;
        block(c->state, c->buf);
    }
    while (len >= 64) { block(c->state, p); p += 64; len -= 64; }
    memcpy(c->buf, p, len);
}

void SHA1Final(unsigned char digest[20], SHA1_CTX *c)
{
    uint64_t bits = c->count * 8;
    unsigned char pad = 0x80, z = 0, lenb[8];
    int i;

    SHA1Update(c, &pad, 1);
    while ((c->count & 63) != 56)
        SHA1Update(c, &z, 1);
    for (i = 0; i < 8; i++)
        lenb[i] = (unsigned char)(bits >> (56 - 8 * i));
    SHA1Update(c, lenb, 8);
    for (i = 0; i < 20; i++)
        digest[i] = (unsigned char)(c->state[i / 4] >> (24 - 8 * (i % 4)));
}
