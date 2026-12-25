#ifndef _LIBC_FNMATCH_H
#define _LIBC_FNMATCH_H

#define FNM_PATHNAME 1
#define FNM_NOESCAPE 2
#define FNM_PERIOD   4
#define FNM_CASEFOLD 16
#define FNM_NOMATCH  1

int fnmatch(const char *pattern, const char *string, int flags);

#endif
