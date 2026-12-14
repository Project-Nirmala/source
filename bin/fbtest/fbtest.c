#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/ioctl.h>

struct bf {
    unsigned offset, length, msb_right;
};

struct var {
    unsigned xres, yres, xv, yv, xo, yo, bpp, gray;
    struct bf r, g, b, t;
    unsigned rest[16];
};

struct fix {
    char id[16];
    unsigned long smem_start;
    unsigned smem_len, type, type_aux, visual;
    unsigned short xp, yp, yw;
    unsigned line_length;
    unsigned long mmio_start;
    unsigned mmio_len, accel;
    unsigned short caps, res[2];
};

int main(int argc, char **argv)
{
    struct var v;
    struct fix f;
    unsigned *px;
    int fd, x, y, hold = argc > 1 ? 5 : 0;
    unsigned stride;

    fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) {
        printf("fbtest: open failed errno=%d\n", errno);
        return 1;
    }
    if (ioctl(fd, 0x4600, &v) < 0 || ioctl(fd, 0x4602, &f) < 0) {
        printf("fbtest: ioctl failed errno=%d\n", errno);
        return 1;
    }
    printf("fbtest: %ux%u bpp=%u pitch=%u len=%u r=%u/%u g=%u/%u b=%u/%u\n", v.xres, v.yres, v.bpp, f.line_length,
           f.smem_len, v.r.offset, v.r.length, v.g.offset, v.g.length, v.b.offset, v.b.length);
    px = mmap(0, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (px == (unsigned *)-1) {
        printf("fbtest: mmap failed errno=%d\n", errno);
        return 1;
    }
    stride = f.line_length / 4;
    for (y = 0; y < (int)v.yres; y++)
        for (x = 0; x < (int)v.xres; x++)
            px[y * stride + x] = 0x000000FF;
    for (y = 100; y < 150; y++)
        for (x = 100; x < 150; x++)
            px[y * stride + x] = 0x00FF0000;
    printf("fbtest: drawn\n");
    sleep(hold);
    munmap(px, f.smem_len);
    close(fd);
    printf("fbtest: done\n");
    return 0;
}
