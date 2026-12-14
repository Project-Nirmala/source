#ifndef _LIBC_WCHAR_H
#define _LIBC_WCHAR_H

#include <stddef.h>

#ifndef _LIBC_WINT_T
#define _LIBC_WINT_T
typedef unsigned int wint_t;
#endif

#define WEOF ((wint_t)-1)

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
#endif
