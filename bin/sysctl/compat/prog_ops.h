#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>

static int (*const prog_init)(void) = NULL;
#define prog_sysctl sysctl
#define prog_sysctlbyname sysctlbyname
#define prog_sysctlgetmibinfo sysctlgetmibinfo
#define UQUAD_MAX 0xffffffffffffffffULL
#define CP_USER 0
#define CP_NICE 1
#define CP_SYS 2
#define CP_INTR 3
#define CP_IDLE 4
#define CPUSTATES 5
struct kinfo_drivers { int d_cmajor; int d_bmajor; char d_name[24]; };
struct loadavg { uint32_t ldavg[3]; long fscale; };

#define strtouq strtoull
char *devname(dev_t, mode_t);
char *fparseln(FILE *, size_t *, size_t *, const char [3], int);
void *setmode(const char *);
mode_t getmode(const void *, mode_t);
void strmode(mode_t, char *);
