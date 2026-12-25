#ifndef _LIBC_LIMITS_H
#define _LIBC_LIMITS_H

#define CHAR_BIT   8
#define LOGIN_NAME_MAX 256
#define LINE_MAX 2048
#define NGROUPS_MAX 16
#define SCHAR_MIN  (-128)
#define SCHAR_MAX  127
#define UCHAR_MAX  255
#define CHAR_MIN   SCHAR_MIN
#define CHAR_MAX   SCHAR_MAX
#define SHRT_MIN   (-32768)
#define SHRT_MAX   32767
#define USHRT_MAX  65535
#define INT_MAX    2147483647
#define INT_MIN    (-INT_MAX - 1)
#define UINT_MAX   4294967295U
#define FILENAME_MAX 4096
#define NZERO 20
#define _POSIX2_LINE_MAX 2048
#define HOST_NAME_MAX 64
#define NL_TEXTMAX 255
#define _POSIX_ARG_MAX 4096
#define _POSIX_PATH_MAX 256
#define _POSIX_NAME_MAX 14
#define _POSIX_HOST_NAME_MAX 255
#define LONG_MAX   9223372036854775807L
#define LONG_MIN   (-LONG_MAX - 1L)
#define ULONG_MAX  18446744073709551615UL
#define PATH_MAX   1024
#define MB_LEN_MAX 1
#define NAME_MAX   255

#define SSIZE_MAX 0x7fffffffffffffffL

#ifndef LLONG_MAX
#define LLONG_MAX 9223372036854775807LL
#endif
#ifndef LLONG_MIN
#define LLONG_MIN (-LLONG_MAX - 1LL)
#endif
#ifndef ULLONG_MAX
#define ULLONG_MAX 18446744073709551615ULL
#endif
#ifndef WORD_BIT
#define WORD_BIT 32
#endif
#ifndef IOV_MAX
#define IOV_MAX 16
#endif
#ifndef LONG_BIT
#define LONG_BIT 64
#endif
#endif
