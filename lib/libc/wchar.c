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
