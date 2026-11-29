#ifndef _SYS_ERRNO_H
#define _SYS_ERRNO_H

#define EPERM    1
#define ENOENT   2
#define ESRCH    3
#define EINTR    4
#define ECHILD  10
#define E2BIG    7
#define ENOEXEC  8
#define EBADF    9
#define ENOMEM  12
#define EFAULT  14
#define EACCES  13
#define ENOTDIR 20
#define EISDIR  21
#define EINVAL  22
#define EMFILE  24
#define ESPIPE  29
#define ENOTTY  25
#define EPIPE   32
#define ERANGE  34
#define EROFS   30
#define ENAMETOOLONG 36
#define ENOSYS  38
#define EIO      5
#define EBUSY   16
#define EEXIST  17
#define EXDEV   18
#define EMLINK  31
#define EDOM    33
#define ELOOP   40
#define ENODEV  19
#define EFBIG   27
#define ENOSPC  28
#define ENOTEMPTY 39
#define EAGAIN  11
#define EAFNOSUPPORT 97
#define EPROTONOSUPPORT 93
#define EADDRINUSE 98
#define ENETUNREACH 101
#define ECONNRESET 104
#define EISCONN 106
#define ENOTCONN 107
#define ETIMEDOUT 110
#define ECONNREFUSED 111
#define EDESTADDRREQ 89

#ifndef ENFILE
#define ENFILE 23
#endif
#ifndef ETXTBSY
#define ETXTBSY 26
#endif
#ifndef ENOLCK
#define ENOLCK 37
#endif
#ifndef ENOTSOCK
#define ENOTSOCK 88
#endif
#ifndef EMSGSIZE
#define EMSGSIZE 90
#endif
#ifndef EPROTOTYPE
#define EPROTOTYPE 91
#endif
#ifndef ENOPROTOOPT
#define ENOPROTOOPT 92
#endif
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#ifndef ENOTSUP
#define ENOTSUP 95
#endif
#ifndef EADDRNOTAVAIL
#define EADDRNOTAVAIL 99
#endif
#ifndef ENETDOWN
#define ENETDOWN 100
#endif
#ifndef ECONNABORTED
#define ECONNABORTED 103
#endif
#ifndef ENOBUFS
#define ENOBUFS 105
#endif
#ifndef EHOSTUNREACH
#define EHOSTUNREACH 113
#endif
#ifndef EALREADY
#define EALREADY 114
#endif
#ifndef EINPROGRESS
#define EINPROGRESS 115
#endif
#ifndef ESTALE
#define ESTALE 116
#endif
#ifndef EDQUOT
#define EDQUOT 122
#endif
#ifndef ECANCELED
#define ECANCELED 125
#endif
#ifndef EOVERFLOW
#define EOVERFLOW 75
#endif
#ifndef EILSEQ
#define EILSEQ 84
#endif
#ifndef EBADMSG
#define EBADMSG 74
#endif
#ifndef EIDRM
#define EIDRM 43
#endif
#ifndef ENOMSG
#define ENOMSG 42
#endif
#ifndef ENOTBLK
#define ENOTBLK 15
#endif
#ifndef ENXIO
#define ENXIO 6
#endif
#ifndef EDEADLK
#define EDEADLK 35
#endif
#ifndef EPROTO
#define EPROTO 71
#endif
#ifndef ENOLINK
#define ENOLINK 67
#endif
#ifndef EHOSTDOWN
#define EHOSTDOWN 112
#endif
#ifndef ENETRESET
#define ENETRESET 102
#endif
#endif
