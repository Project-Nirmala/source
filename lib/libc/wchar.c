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
