#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/vt.h>

int main(int argc, char **argv)
{
    int fd;
    int n = 0;
    int failed = 0;

    fd = open("/dev/tty", O_RDWR);
    if (argc == 2) {
        n = atoi(argv[1]);
    }

    if (n < 1) {
        fprintf(stderr, "usage: chvt N\n");
        return 2;
    }
    if (fd < 0) {
        failed = 1;
    } else if (ioctl(fd, VT_ACTIVATE, n) < 0) {
        failed = 1;
    } else if (ioctl(fd, VT_WAITACTIVE, n) < 0) {
        failed = 1;
    }

    if (failed) {
        perror("chvt");
        return 1;
    }
    return 0;
}
