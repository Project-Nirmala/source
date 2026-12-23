#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "prog_ops.h"

char *devname(dev_t dev, mode_t type)
{
    (void)dev;
    (void)type;
    return NULL;
}

char *fparseln(FILE *fp, size_t *size, size_t *lineno, const char delim[3], int flags)
{
    char buf[1024];
    size_t n;

    (void)delim;
    (void)flags;
    if (!fgets(buf, sizeof(buf), fp))
        return NULL;
    if (lineno)
        (*lineno)++;
    buf[strcspn(buf, "#\n")] = '\0';
    n = strlen(buf);
    if (size)
        *size = n;
    return strdup(buf);
}

void *setmode(const char *text)
{
    mode_t *mode = malloc(sizeof(*mode));

    if (mode)
        *mode = (mode_t)strtoul(text, NULL, 8);
    return mode;
}

mode_t getmode(const void *set, mode_t base)
{
    (void)base;
    return *(const mode_t *)set;
}

void strmode(mode_t mode, char *out)
{
    const char *bits = "rwxrwxrwx";
    int i;

    out[0] = S_ISDIR(mode) ? 'd' : S_ISCHR(mode) ? 'c' : S_ISBLK(mode) ? 'b' : '-';
    for (i = 0; i < 9; i++)
        out[i + 1] = mode & (0400 >> i) ? bits[i] : '-';
    out[10] = ' ';
    out[11] = '\0';
}
