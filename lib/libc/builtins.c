#include <stddef.h>
#include <stdint.h>
#include <string.h>

uint16_t nir_bswap16(uint16_t v) __asm__("__builtin_bswap16");
uint32_t nir_bswap32(uint32_t v) __asm__("__builtin_bswap32");
uint64_t nir_bswap64(uint64_t v) __asm__("__builtin_bswap64");
long nir_expect(long v, long expected) __asm__("__builtin_expect");
size_t nir_strlen(const char *s) __asm__("__builtin_strlen");

uint16_t nir_bswap16(uint16_t v)
{
    return (uint16_t)((v >> 8) | (v << 8));
}

uint32_t nir_bswap32(uint32_t v)
{
    return ((uint32_t)nir_bswap16((uint16_t)v) << 16) | nir_bswap16((uint16_t)(v >> 16));
}

uint64_t nir_bswap64(uint64_t v)
{
    return ((uint64_t)nir_bswap32((uint32_t)v) << 32) | nir_bswap32((uint32_t)(v >> 32));
}

long nir_expect(long v, long expected)
{
    (void)expected;
    return v;
}

size_t nir_strlen(const char *s)
{
    return strlen(s);
}

int nir_clz(unsigned int v) __asm__("__builtin_clz");
int nir_clzl(unsigned long v) __asm__("__builtin_clzl");
int nir_clzll(unsigned long long v) __asm__("__builtin_clzll");
int nir_ctz(unsigned int v) __asm__("__builtin_ctz");
int nir_ctzl(unsigned long v) __asm__("__builtin_ctzl");
int nir_ctzll(unsigned long long v) __asm__("__builtin_ctzll");
int nir_popcount(unsigned int v) __asm__("__builtin_popcount");
int nir_popcountl(unsigned long v) __asm__("__builtin_popcountl");
double nir_huge_val(void) __asm__("__builtin_huge_val");
double nir_inf(void) __asm__("__builtin_inf");
int nir_isnan(double v) __asm__("__builtin_isnan");
int nir_isinf(double v) __asm__("__builtin_isinf");
int nir_isfinite(double v) __asm__("__builtin_isfinite");
double nir_fabs(double v) __asm__("__builtin_fabs");

static int count_leading(unsigned long long v, int bits)
{
    int n = 0;

    if (v == 0)
        return bits;
    while (!(v & (1ULL << (bits - 1)))) {
        v <<= 1;
        n++;
    }
    return n;
}

static int count_trailing(unsigned long long v, int bits)
{
    int n = 0;

    if (v == 0)
        return bits;
    while (!(v & 1)) {
        v >>= 1;
        n++;
    }
    return n;
}

static int count_ones(unsigned long long v)
{
    int n = 0;

    for (; v; v &= v - 1)
        n++;
    return n;
}

int nir_clz(unsigned int v) { return count_leading(v, 32); }
int nir_clzl(unsigned long v) { return count_leading(v, 64); }
int nir_clzll(unsigned long long v) { return count_leading(v, 64); }
int nir_ctz(unsigned int v) { return count_trailing(v, 32); }
int nir_ctzl(unsigned long v) { return count_trailing(v, 64); }
int nir_ctzll(unsigned long long v) { return count_trailing(v, 64); }
int nir_popcount(unsigned int v) { return count_ones(v); }
int nir_popcountl(unsigned long v) { return count_ones(v); }
double nir_huge_val(void) { return 1.0 / 0.0; }
double nir_inf(void) { return 1.0 / 0.0; }
int nir_isnan(double v) { return v != v; }
int nir_isinf(double v) { return v == 1.0 / 0.0 || v == -1.0 / 0.0; }
int nir_isfinite(double v) { return v == v && !nir_isinf(v); }
double nir_fabs(double v) { return v < 0 ? -v : v; }

void *nir_memcpy(void *d, const void *s, size_t n) __asm__("__builtin_memcpy");
void *nir_memmove(void *d, const void *s, size_t n) __asm__("__builtin_memmove");
void *nir_memset(void *d, int c, size_t n) __asm__("__builtin_memset");
int nir_memcmp(const void *a, const void *b, size_t n) __asm__("__builtin_memcmp");
int nir_strcmp(const char *a, const char *b) __asm__("__builtin_strcmp");
int nir_strncmp(const char *a, const char *b, size_t n) __asm__("__builtin_strncmp");
char *nir_strcpy(char *d, const char *s) __asm__("__builtin_strcpy");
int nir_abs(int v) __asm__("__builtin_abs");

void *nir_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
void *nir_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }
void *nir_memset(void *d, int c, size_t n) { return memset(d, c, n); }
int nir_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
int nir_strcmp(const char *a, const char *b) { return strcmp(a, b); }
int nir_strncmp(const char *a, const char *b, size_t n) { return strncmp(a, b, n); }
char *nir_strcpy(char *d, const char *s) { return strcpy(d, s); }
int nir_abs(int v) { return v < 0 ? -v : v; }
