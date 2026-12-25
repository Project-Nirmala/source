#ifndef _LIBC_SYS_MTIO_H
#define _LIBC_SYS_MTIO_H

#include <sys/ioctl.h>

struct mtop {
    short mt_op;
    int mt_count;
};

struct mtget {
    long mt_type, mt_resid, mt_dsreg, mt_gstat, mt_erreg;
    int mt_fileno, mt_blkno;
};

#define MTFSF  1
#define MTBSF  2
#define MTFSR  3
#define MTBSR  4
#define MTWEOF 5
#define MTREW  6
#define MTEOM  12

#define MTIOCTOP 0x40086d01UL
#define MTIOCGET 0x80306d02UL

#endif
