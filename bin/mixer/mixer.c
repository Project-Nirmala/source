#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>

static const struct {
    const char *name;
    int dev;
} controls[] = {
    { "vol", SOUND_MIXER_VOLUME },
    { "pcm", SOUND_MIXER_PCM },
    { "rec", SOUND_MIXER_RECLEV },
};

#define NCONTROLS (sizeof(controls) / sizeof(controls[0]))

static int usage(void)
{
    fprintf(stderr, "usage: mixer [vol|pcm|rec [[+|-]level[:level]]]\n");
    return 1;
}

static int clamp(long v)
{
    return v < 0 ? 0 : v > 100 ? 100 : (int)v;
}

static int show(int fd, unsigned i)
{
    int v;

    if (ioctl(fd, MIXER_READ(controls[i].dev), &v) < 0) {
        perror("mixer");
        return 1;
    }
    printf("%-4s %d:%d\n", controls[i].name, v & 0xff, v >> 8 & 0xff);
    return 0;
}

static int set(int fd, unsigned i, const char *arg)
{
    int v, l, r, relative = arg[0] == '+' || arg[0] == '-';
    long a, b;
    char *end;

    a = b = strtol(arg, &end, 10);
    if (end == arg)
        return usage();
    if (*end == ':') {
        const char *s = end + 1;

        b = strtol(s, &end, 10);
        if (end == s)
            return usage();
    }
    if (*end)
        return usage();
    if (ioctl(fd, MIXER_READ(controls[i].dev), &v) < 0) {
        perror("mixer");
        return 1;
    }
    l = clamp(relative ? (v & 0xff) + a : a);
    r = clamp(relative ? (v >> 8 & 0xff) + b : b);
    v = l | r << 8;
    if (ioctl(fd, MIXER_WRITE(controls[i].dev), &v) < 0) {
        perror("mixer");
        return 1;
    }
    return show(fd, i);
}

int main(int argc, char **argv)
{
    unsigned i;
    int fd, rc = 0;

    if (argc > 3)
        return usage();
    if ((fd = open("/dev/mixer", O_RDWR)) < 0) {
        perror("mixer: /dev/mixer");
        return 1;
    }
    if (argc == 1) {
        for (i = 0; i < NCONTROLS; i++)
            rc |= show(fd, i);
        return rc;
    }
    for (i = 0; i < NCONTROLS; i++)
        if (!strcmp(argv[1], controls[i].name))
            return argc == 2 ? show(fd, i) : set(fd, i, argv[2]);
    return usage();
}
