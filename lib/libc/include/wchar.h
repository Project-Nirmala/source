#ifndef _LIBC_WCHAR_H
#define _LIBC_WCHAR_H

#include <stddef.h>
#include <stdio.h>

#ifndef _LIBC_WINT_T
#define _LIBC_WINT_T
typedef unsigned int wint_t;
#endif

#define WEOF ((wint_t)-1)

wint_t btowc(int c);
size_t  wcslen(const wchar_t *s);
size_t  wcsnlen(const wchar_t *s, size_t n);
int     wcscmp(const wchar_t *a, const wchar_t *b);
int     wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wcscpy(wchar_t *d, const wchar_t *s);
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wcscat(wchar_t *d, const wchar_t *s);
wchar_t *wcschr(const wchar_t *s, wchar_t c);
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n);
int     wmemcmp(const wchar_t *a, const wchar_t *b, size_t n);
int     wcwidth(wchar_t c);
int     wcswidth(const wchar_t *s, size_t n);

typedef struct { int __state; } mbstate_t;
size_t  mbrtowc(wchar_t *pwc, const char *s, size_t n, mbstate_t *ps);
size_t  mbrlen(const char *s, size_t n, mbstate_t *ps);
size_t  wcrtomb(char *s, wchar_t wc, mbstate_t *ps);
wint_t  fputwc(wchar_t wc, FILE *f);
wint_t  putwc(wchar_t wc, FILE *f);
wint_t  putwchar(wchar_t wc);
unsigned long long wcstoull(const wchar_t *s, wchar_t **end, int base);
wint_t  fgetwc(FILE *f);
wchar_t *fgetwln(FILE *f, size_t *len);
int     fwprintf(FILE *f, const wchar_t *fmt, ...);
int     wcscoll(const wchar_t *a, const wchar_t *b);
wchar_t *wcsstr(const wchar_t *h, const wchar_t *n);
double  wcstod(const wchar_t *s, wchar_t **end);
#endif
