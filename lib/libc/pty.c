#include <fcntl.h>
#include <pty.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int openpty(int *amaster, int *aslave, char *name,
            const struct termios *termp, const struct winsize *winp)
{
    char path[32];
    int master, slave, unlock = 0;
    unsigned int number;

    master = open("/dev/ptmx", O_RDWR | O_NOCTTY);
    if (master < 0)
        return -1;
    if (ioctl(master, TIOCSPTLCK, &unlock) < 0 || ioctl(master, TIOCGPTN, &number) < 0)
        goto fail;
    snprintf(path, sizeof(path), "/dev/pts/%u", number);
    slave = open(path, O_RDWR | O_NOCTTY);
    if (slave < 0)
        goto fail;
    if (termp)
        tcsetattr(slave, TCSAFLUSH, termp);
    if (winp)
        ioctl(slave, TIOCSWINSZ, winp);
    if (name)
        strcpy(name, path);
    *amaster = master;
    *aslave = slave;
    return 0;
fail:
    close(master);
    return -1;
}
