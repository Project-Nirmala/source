#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>

static void put(unsigned char *p, uint32_t v, int n)
{
    while (n--) {
        *p++ = (unsigned char)v;
        v >>= 8;
    }
}

static int fail(const char *what)
{
    perror(what);
    return 1;
}

int main(int argc, char **argv)
{
    unsigned char hdr[44], buf[4096];
    int in, out, fmt = AFMT_S16_LE, channels = 2, rate = 48000, seconds;
    uint32_t total, left;

    if (argc != 3 || (seconds = atoi(argv[1])) < 1 || seconds > 3600) {
        fprintf(stderr, "usage: wavrec seconds file.wav\n");
        return 1;
    }
    if ((in = open("/dev/dsp", O_RDONLY)) < 0)
        return fail("wavrec: /dev/dsp");
    if (ioctl(in, SNDCTL_DSP_SETFMT, &fmt) < 0 || ioctl(in, SNDCTL_DSP_CHANNELS, &channels) < 0 ||
        ioctl(in, SNDCTL_DSP_SPEED, &rate) < 0)
        return fail("wavrec: ioctl");
    if ((out = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
        return fail(argv[2]);
    total = left = (uint32_t)seconds * (uint32_t)rate * 4;
    memcpy(hdr, "RIFF....WAVEfmt ", 16);
    put(hdr + 4, total + 36, 4);
    put(hdr + 16, 16, 4);
    put(hdr + 20, 1, 2);
    put(hdr + 22, 2, 2);
    put(hdr + 24, (uint32_t)rate, 4);
    put(hdr + 28, (uint32_t)rate * 4, 4);
    put(hdr + 32, 4, 2);
    put(hdr + 34, 16, 2);
    memcpy(hdr + 36, "data", 4);
    put(hdr + 40, total, 4);
    if (write(out, hdr, sizeof(hdr)) != sizeof(hdr))
        return fail(argv[2]);
    while (left) {
        ssize_t r = read(in, buf, left < sizeof(buf) ? left : sizeof(buf));

        if (r <= 0)
            return fail("wavrec: read");
        if (write(out, buf, (size_t)r) != r)
            return fail(argv[2]);
        left -= (uint32_t)r;
    }
    return 0;
}
