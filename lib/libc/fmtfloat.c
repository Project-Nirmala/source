#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define NLIMB 100
#define BASE  1000000000u

static void mul_small(uint32_t *l, int *n, uint32_t m)
{
    uint64_t carry = 0;
    int i;

    for (i = 0; i < *n; i++) {
        uint64_t t = (uint64_t)l[i] * m + carry;

        l[i] = (uint32_t)(t % BASE);
        carry = t / BASE;
    }
    while (carry && *n < NLIMB) {
        l[(*n)++] = (uint32_t)(carry % BASE);
        carry /= BASE;
    }
}

static int limbs_to_str(const uint32_t *l, int n, char *s)
{
    int i, len = 0, j;
    char tmp[10];

    while (n > 1 && l[n - 1] == 0)
        n--;
    for (i = n - 1; i >= 0; i--) {
        uint32_t v = l[i];

        for (j = 8; j >= 0; j--) {
            tmp[j] = (char)('0' + v % 10);
            v /= 10;
        }
        if (i == n - 1) {
            for (j = 0; j < 8 && tmp[j] == '0'; j++)
                ;
        } else {
            j = 0;
        }
        for (; j < 9; j++)
            s[len++] = tmp[j];
    }
    s[len] = 0;
    return len;
}

static int exact_digits(double v, char *s, int *dp)
{
    uint64_t u, mant;
    int ex, e2, n = 0, len;
    uint32_t l[NLIMB];

    memcpy(&u, &v, sizeof(u));
    ex = (int)((u >> 52) & 0x7ff);
    mant = u & ((1ULL << 52) - 1);
    if (ex) {
        mant |= 1ULL << 52;
        e2 = ex - 1075;
    } else {
        e2 = -1074;
    }
    if (mant == 0) {
        s[0] = '0';
        s[1] = 0;
        *dp = 1;
        return 1;
    }
    memset(l, 0, sizeof(l));
    l[n++] = (uint32_t)(mant % BASE);
    if (mant / BASE)
        l[n++] = (uint32_t)((mant / BASE) % BASE);
    if (mant / BASE / BASE)
        l[n++] = (uint32_t)(mant / BASE / BASE);
    if (e2 >= 0) {
        while (e2 > 0) {
            int k = e2 > 29 ? 29 : e2;

            mul_small(l, &n, 1u << k);
            e2 -= k;
        }
        len = limbs_to_str(l, n, s);
        *dp = len;
    } else {
        int k = -e2;

        while (k >= 13) {
            mul_small(l, &n, 1220703125u);
            k -= 13;
        }
        while (k > 0) {
            mul_small(l, &n, 5);
            k--;
        }
        len = limbs_to_str(l, n, s);
        *dp = len + e2;
    }
    while (len > 1 && s[len - 1] == '0')
        s[--len] = 0;
    return len;
}

static int round_digits(char *s, int n, int *dp, int keep)
{
    int up = 0, i;

    if (keep >= n)
        return n;
    if (keep < 0) {
        s[0] = 0;
        return 0;
    }
    if (s[keep] > '5') {
        up = 1;
    } else if (s[keep] == '5') {
        for (i = keep + 1; i < n; i++)
            if (s[i] != '0') {
                up = 1;
                break;
            }
        if (!up)
            up = keep > 0 && ((s[keep - 1] - '0') & 1);
    }
    n = keep;
    if (up) {
        for (i = n - 1; i >= 0; i--) {
            if (s[i] == '9') {
                s[i] = '0';
            } else {
                s[i]++;
                break;
            }
        }
        if (i < 0) {
            memmove(s + 1, s, (size_t)n);
            s[0] = '1';
            (*dp)++;
            if (keep > 0)
                n = keep;
            else
                n = 1;
        }
    }
    s[n] = 0;
    return n;
}

static int put_f(char *out, const char *s, int n, int dp, int prec, int alt)
{
    int len = 0, i;

    if (n == 0 || dp <= 0) {
        out[len++] = '0';
    } else {
        for (i = 0; i < dp; i++)
            out[len++] = i < n ? s[i] : '0';
    }
    if (prec > 0 || alt)
        out[len++] = '.';
    for (i = 0; i < prec; i++) {
        int idx = dp + i;

        out[len++] = (n && idx >= 0 && idx < n) ? s[idx] : '0';
    }
    return len;
}

static int put_e(char *out, const char *s, int n, int dp, int prec, int alt, int upper)
{
    int len = 0, i, e = n ? dp - 1 : 0;

    out[len++] = n ? s[0] : '0';
    if (prec > 0 || alt)
        out[len++] = '.';
    for (i = 1; i <= prec; i++)
        out[len++] = (n && i < n) ? s[i] : '0';
    out[len++] = upper ? 'E' : 'e';
    out[len++] = e < 0 ? '-' : '+';
    if (e < 0)
        e = -e;
    if (e >= 100)
        out[len++] = (char)('0' + e / 100);
    out[len++] = (char)('0' + (e / 10) % 10);
    out[len++] = (char)('0' + e % 10);
    return len;
}

static int strip_zeros(char *out, int len)
{
    int i, epos = len;

    for (i = 0; i < len; i++)
        if (out[i] == 'e' || out[i] == 'E') {
            epos = i;
            break;
        }
    if (!memchr(out, '.', (size_t)epos))
        return len;
    i = epos;
    while (i > 0 && out[i - 1] == '0')
        i--;
    if (i > 0 && out[i - 1] == '.')
        i--;
    memmove(out + i, out + epos, (size_t)(len - epos));
    return i + len - epos;
}

int __fmt_double(char *out, double v, int conv, int prec, int alt)
{
    char s[1200], t[1200];
    int n, dp, upper = conv == 'F' || conv == 'E' || conv == 'G', len;
    uint64_t u;

    memcpy(&u, &v, sizeof(u));
    u &= ~(1ULL << 63);
    if ((u >> 52) == 0x7ff) {
        const char *w = (u & ((1ULL << 52) - 1)) ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");

        memcpy(out, w, 4);
        return 3;
    }
    memcpy(&v, &u, sizeof(v));
    if (prec < 0)
        prec = 6;
    if (prec > 450)
        prec = 450;
    n = exact_digits(v, s, &dp);
    if (v == 0.0) {
        n = 0;
        dp = 1;
    }
    switch (conv | 32) {
    case 'f':
        n = round_digits(s, n, &dp, dp + prec);
        len = put_f(out, s, n, dp, prec, alt);
        break;
    case 'e':
        n = round_digits(s, n, &dp, prec + 1);
        len = put_e(out, s, n, dp, prec, alt, upper);
        break;
    default: {
        int p = prec == 0 ? 1 : prec, x, tdp = dp;

        memcpy(t, s, (size_t)n + 1);
        round_digits(t, n, &tdp, p);
        x = v == 0.0 ? 0 : tdp - 1;
        if (x < -4 || x >= p) {
            n = round_digits(s, n, &dp, p);
            len = put_e(out, s, n, dp, p - 1, alt, upper);
        } else {
            n = round_digits(s, n, &dp, dp + p - 1 - x);
            len = put_f(out, s, n, dp, p - 1 - x, alt);
        }
        if (!alt)
            len = strip_zeros(out, len);
        break;
    }
    }
    out[len] = 0;
    return len;
}
