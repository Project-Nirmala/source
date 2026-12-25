#ifndef _LIBC_INTTYPES_H
#define _LIBC_INTTYPES_H

#include <stdint.h>

#define PRIu32 "u"
#define PRId32 "d"
#define PRIi32 "i"
#define PRIi64 "li"
#define PRIx32 "x"
#define PRIu64 "lu"
#define PRId64 "ld"
#define PRIx64 "lx"
#define PRIdMAX "ld"
#define PRIoMAX "lo"
#define SCNuMAX "lu"
#define PRIuMAX "lu"
#define PRIdPTR "ld"
#define PRIxMAX "lx"

intmax_t strtoimax(const char *s, char **end, int base);

uintmax_t strtoumax(const char *s, char **end, int base);

#endif
