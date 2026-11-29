#ifndef NIRMALA_BSD_COMPAT_H
#define NIRMALA_BSD_COMPAT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>

#define __dead __attribute__((noreturn))
#define __unused __attribute__((unused))
#define d_fileno d_ino

static inline int pledge(const char *promises, const char *execpromises)
{
    (void)promises;
    (void)execpromises;
    return 0;
}

static inline int unveil(const char *path, const char *perms)
{
    (void)path;
    (void)perms;
    return 0;
}

#endif
