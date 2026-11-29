#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <err.h>

__attribute__((weak)) void vwarn(const char *fmt, va_list ap)
{
    fprintf(stderr, "error: ");
    if (fmt) {
        vfprintf(stderr, fmt, ap);
        fprintf(stderr, ": ");
    }
    fprintf(stderr, "%s\n", strerror(errno));
}

__attribute__((weak)) void vwarnx(const char *fmt, va_list ap)
{
    fprintf(stderr, "error: ");
    if (fmt)
        vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
}

__attribute__((weak)) void verr(int code, const char *fmt, va_list ap)
{
    vwarn(fmt, ap);
    exit(code);
}

__attribute__((weak)) void verrx(int code, const char *fmt, va_list ap)
{
    vwarnx(fmt, ap);
    exit(code);
}

__attribute__((weak)) void warn(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vwarn(fmt, ap);
    va_end(ap);
}

__attribute__((weak)) void warnx(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vwarnx(fmt, ap);
    va_end(ap);
}

__attribute__((weak)) void err(int code, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    verr(code, fmt, ap);
    va_end(ap);
}

__attribute__((weak)) void errx(int code, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    verrx(code, fmt, ap);
    va_end(ap);
}

__attribute__((weak)) void warnc(int code, const char *fmt, ...)
{
    va_list ap;
    int saved = errno;

    errno = code;
    va_start(ap, fmt);
    vwarn(fmt, ap);
    va_end(ap);
    errno = saved;
}

__attribute__((weak)) void errc(int eval, int code, const char *fmt, ...)
{
    va_list ap;

    errno = code;
    va_start(ap, fmt);
    verr(eval, fmt, ap);
    va_end(ap);
}
