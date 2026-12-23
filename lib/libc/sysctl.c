#include <errno.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>

long __syscall6(long n, long a, long b, long c, long d, long e, long f);

int sysctl(const int *name, unsigned int namelen, void *oldp, size_t *oldlenp,
           const void *newp, size_t newlen)
{
    long r = __syscall6(SYS___sysctl, (long)name, (long)namelen, (long)oldp,
                        (long)oldlenp, (long)newp, (long)newlen);

    if (r < 0) {
        errno = (int)-r;
        return -1;
    }
    return 0;
}
