#ifndef _LIBC_WCTYPE_H
#define _LIBC_WCTYPE_H

#include <wchar.h>

typedef unsigned long wctype_t;

wctype_t wctype(const char *name);
int     iswctype(wint_t c, wctype_t type);

int     iswalpha(wint_t c);
int     iswalnum(wint_t c);
int     iswdigit(wint_t c);
int     iswspace(wint_t c);
int     iswupper(wint_t c);
int     iswlower(wint_t c);
int     iswpunct(wint_t c);
int     iswprint(wint_t c);
wint_t  towupper(wint_t c);
wint_t  towlower(wint_t c);

int iswblank(wint_t c);
#endif
