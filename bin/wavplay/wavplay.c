#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>

static uint32_t le(const unsigned char *p, int n)
{
    uint32_t v = 0;

    while (n--)
        v = v << 8 | p[n];
    return v;
}

static void die(const char *msg)
{
    fprintf(stderr, "wavplay: %s\n", msg);
    exit(1);
}

static int read_full(int fd, void *buf, size_t n)
{
    unsigned char *p = buf;
    ssize_t r;

    while (n) {
        r = read(fd, p, n);
        if (r <= 0)
            return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

static void set(int fd, unsigned long req, int want, const char *what)
{
    int v = want;

    if (ioctl(fd, req, &v) < 0 || v != want)
        die(what);
}

int main(int argc, char **argv)
{
    unsigned char hdr[16], buf[4096];
    int in = 0, out, channels = 0, bits = 0, rate = 0;
    uint32_t len;

    if (argc > 2)
        die("usage: wavplay [file.wav]");
    if (argc == 2 && (in = open(argv[1], O_RDONLY)) < 0)
        die("cannot open file");
    if (read_full(in, hdr, 12) < 0 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4))
        die("not a WAV file");

    for (;;) {
        if (read_full(in, hdr, 8) < 0)
            die("no data chunk");
        len = le(hdr + 4, 4);
        if (!memcmp(hdr, "data", 4))
            break;
        if (!memcmp(hdr, "fmt ", 4)) {
            if (len < 16 || read_full(in, hdr, 16) < 0 || le(hdr, 2) != 1)
                die("only PCM is supported");
            channels = (int)le(hdr + 2, 2);
            rate = (int)le(hdr + 4, 4);
            bits = (int)le(hdr + 14, 2);
            len -= 16;
        } else {
            len += len & 1;
        }
        while (len) {
            size_t n = len < sizeof(buf) ? len : sizeof(buf);

            if (read_full(in, buf, n) < 0)
                die("truncated file");
            len -= (uint32_t)n;
        }
    }
    if ((channels != 1 && channels != 2) || (bits != 8 && bits != 16))
        die("unsupported channel count or sample size");

    out = open("/dev/dsp", O_WRONLY);
    if (out < 0) {
        perror("wavplay: /dev/dsp");
        return 1;
    }
    set(out, SNDCTL_DSP_SETFMT, bits == 8 ? AFMT_U8 : AFMT_S16_LE, "cannot set format");
    set(out, SNDCTL_DSP_CHANNELS, channels, "cannot set channels");
    set(out, SNDCTL_DSP_SPEED, rate, "sample rate not supported");

    while (len) {
        ssize_t r = read(in, buf, len < sizeof(buf) ? len : sizeof(buf)), w, off;

        if (r <= 0)
            break;
        for (off = 0; off < r; off += w)
            if ((w = write(out, buf + off, (size_t)(r - off))) <= 0)
                die("write failed");
        len -= (uint32_t)r;
    }
    ioctl(out, SNDCTL_DSP_SYNC, 0);
    return 0;
}
