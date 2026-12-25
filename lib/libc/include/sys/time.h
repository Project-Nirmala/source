#ifndef _LIBC_SYS_TIME_H
#define _LIBC_SYS_TIME_H

#include <time.h>

#define ITIMER_REAL 0
struct itimerval {
    struct timeval it_interval;
    struct timeval it_value;
};
int setitimer(int which, const struct itimerval *new_value, struct itimerval *old_value);

#define timersub(a, b, r)                                     \
    do {                                                      \
        (r)->tv_sec = (a)->tv_sec - (b)->tv_sec;              \
        (r)->tv_usec = (a)->tv_usec - (b)->tv_usec;           \
        if ((r)->tv_usec < 0) {                               \
            --(r)->tv_sec;                                    \
            (r)->tv_usec += 1000000;                          \
        }                                                     \
    } while (0)
#define timespecclear(t) ((t)->tv_sec = (t)->tv_nsec = 0)
#define timespecisset(t) ((t)->tv_sec || (t)->tv_nsec)
#define timespeccmp(a, b, op) \
    (((a)->tv_sec == (b)->tv_sec) ? ((a)->tv_nsec op (b)->tv_nsec) : ((a)->tv_sec op (b)->tv_sec))
#define timespecadd(a, b, r)                                  \
    do {                                                      \
        (r)->tv_sec = (a)->tv_sec + (b)->tv_sec;              \
        (r)->tv_nsec = (a)->tv_nsec + (b)->tv_nsec;           \
        if ((r)->tv_nsec >= 1000000000L) {                    \
            ++(r)->tv_sec;                                    \
            (r)->tv_nsec -= 1000000000L;                      \
        }                                                     \
    } while (0)
#define timespecsub(a, b, r)                                  \
    do {                                                      \
        (r)->tv_sec = (a)->tv_sec - (b)->tv_sec;              \
        (r)->tv_nsec = (a)->tv_nsec - (b)->tv_nsec;           \
        if ((r)->tv_nsec < 0) {                               \
            --(r)->tv_sec;                                    \
            (r)->tv_nsec += 1000000000L;                      \
        }                                                     \
    } while (0)

int settimeofday(const struct timeval *tv, const void *tz);
int adjtime(const struct timeval *delta, struct timeval *old);
int utimes(const char *path, const struct timeval tv[2]);

#endif
