#ifndef _LIBC_SYS_SELECT_H
#define _LIBC_SYS_SELECT_H

#include <sys/types.h>
#include <sys/time.h>
#include <signal.h>
#include <time.h>

#define FD_SETSIZE 1024

typedef struct {
    unsigned long fds_bits[FD_SETSIZE / (8 * sizeof(unsigned long))];
} fd_set;

#define FD_ZERO(s)   do { unsigned _i; for (_i = 0; _i < sizeof((s)->fds_bits) / sizeof(unsigned long); _i++) (s)->fds_bits[_i] = 0; } while (0)
#define FD_SET(n, s) ((s)->fds_bits[(n) / (8 * sizeof(unsigned long))] |= 1ul << ((n) % (8 * sizeof(unsigned long))))
#define FD_CLR(n, s) ((s)->fds_bits[(n) / (8 * sizeof(unsigned long))] &= ~(1ul << ((n) % (8 * sizeof(unsigned long)))))
#define FD_ISSET(n, s) (((s)->fds_bits[(n) / (8 * sizeof(unsigned long))] >> ((n) % (8 * sizeof(unsigned long)))) & 1ul)

int select(int nfds, fd_set *rd, fd_set *wr, fd_set *ex, struct timeval *tv);
int pselect(int nfds, fd_set *rd, fd_set *wr, fd_set *ex,
            const struct timespec *ts, const sigset_t *mask);

#endif
