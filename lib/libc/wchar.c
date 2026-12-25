#include <stdarg.h>
#include <wchar.h>
#include <stdio.h>

wint_t fputwc(wchar_t wc, FILE *f)
{
    unsigned char b[4];
    unsigned long c = (unsigned long)(unsigned int)wc;
    size_t n;

    if (c < 0x80) {
        b[0] = (unsigned char)c;
        n = 1;
    } else if (c < 0x800) {
        b[0] = 0xc0 | (c >> 6);
        b[1] = 0x80 | (c & 0x3f);
        n = 2;
    } else if (c < 0x10000) {
        b[0] = 0xe0 | (c >> 12);
        b[1] = 0x80 | ((c >> 6) & 0x3f);
        b[2] = 0x80 | (c & 0x3f);
        n = 3;
    } else if (c < 0x110000) {
        b[0] = 0xf0 | (c >> 18);
        b[1] = 0x80 | ((c >> 12) & 0x3f);
        b[2] = 0x80 | ((c >> 6) & 0x3f);
        b[3] = 0x80 | (c & 0x3f);
        n = 4;
    } else {
        return WEOF;
    }
    return fwrite(b, 1, n, f) == n ? (wint_t)wc : WEOF;
}

wint_t putwc(wchar_t wc, FILE *f)
{
    return fputwc(wc, f);
}

wint_t putwchar(wchar_t wc)
{
    return fputwc(wc, stdout);
}

#include <stdlib.h>
#include <errno.h>

size_t mbrtowc(wchar_t *pwc, const char *s, size_t n, mbstate_t *ps)
{
    (void)ps;
    int r;

    if (!s)
        return 0;
    r = mbtowc(pwc, s, n);
    if (r < 0) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    return (size_t)r;
}

size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps)
{
    (void)ps;
    int r;

    if (!s)
        return 1;
    r = wctomb(s, wc);
    if (r < 0) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    return (size_t)r;
}

int wcswidth(const wchar_t *s, size_t n)
{
    int w = 0, c;

    while (n-- && *s) {
        c = wcwidth(*s++);
        if (c < 0)
            return -1;
        w += c;
    }
    return w;
}

size_t mbrlen(const char *s, size_t n, mbstate_t *ps)
{
    return mbrtowc(NULL, s, n, ps);
}

unsigned long long wcstoull(const wchar_t *s, wchar_t **end, int base)
{
    char buf[96], *stop;
    unsigned long long v;
    size_t i;

    for (i = 0; i + 1 < sizeof(buf) && s[i] && (unsigned long)s[i] < 128; i++)
        buf[i] = (char)s[i];
    buf[i] = 0;
    v = strtoull(buf, &stop, base);
    if (end)
        *end = (wchar_t *)s + (stop - buf);
    return v;
}

wint_t fgetwc(FILE *f)
{
    int c = getc(f);

    return c == EOF ? (wint_t)-1 : (wint_t)c;
}

wchar_t *fgetwln(FILE *f, size_t *len)
{
    static wchar_t *buf;
    static size_t cap;
    size_t n = 0;
    int c;

    while ((c = getc(f)) != EOF) {
        if (n == cap) {
            wchar_t *p = realloc(buf, (cap + 128) * sizeof(*buf));

            if (!p)
                return NULL;
            buf = p;
            cap += 128;
        }
        buf[n++] = (wchar_t)(unsigned char)c;
        if (c == '\n')
            break;
    }
    *len = n;
    return n ? buf : NULL;
}

int fwprintf(FILE *f, const wchar_t *fmt, ...)
{
    char buf[256];
    va_list ap;
    size_t i;
    int r;

    for (i = 0; i + 1 < sizeof(buf) && fmt[i]; i++)
        buf[i] = (char)fmt[i];
    buf[i] = 0;
    va_start(ap, fmt);
    r = vfprintf(f, buf, ap);
    va_end(ap);
    return r;
}

int wcscoll(const wchar_t *a, const wchar_t *b)
{
    return wcscmp(a, b);
}

wchar_t *wcsstr(const wchar_t *h, const wchar_t *n)
{
    size_t i;

    if (!*n)
        return (wchar_t *)h;
    for (; *h; h++) {
        for (i = 0; n[i] && h[i] == n[i]; i++)
            ;
        if (!n[i])
            return (wchar_t *)h;
    }
    return NULL;
}

double wcstod(const wchar_t *s, wchar_t **end)
{
    char buf[128], *stop;
    double v;
    size_t i;

    for (i = 0; i + 1 < sizeof(buf) && s[i] && (unsigned long)s[i] < 128; i++)
        buf[i] = (char)s[i];
    buf[i] = 0;
    v = strtod(buf, &stop);
    if (end)
        *end = (wchar_t *)s + (stop - buf);
    return v;
}
