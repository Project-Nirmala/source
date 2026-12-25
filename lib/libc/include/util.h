#ifndef _LIBC_UTIL_H
#define _LIBC_UTIL_H

#include <sys/types.h>

#define FMT_SCALED_STRSIZE 7

int scan_scaled(char *scaled, long long *result);
int fmt_scaled(long long number, char *result);

#endif
