pkgname=guest-shim
pkgver=0.3
pkgrel=1
pkgdesc="Time sync and clipboard for VirtualBox and VMware guests"
depends="devel"
source=""
sha256=""

build() {
    cd "$srcdir"
    cat > guest-shim.c <<'EOT'
#include <fcntl.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define INTERVAL 150
#define MAX_DRIFT 2
#define CLIPIOC_POLL 0x4301

static long long host_seconds(void)
{
    char text[32];
    long n;
    int fd = open("/dev/hosttime", O_RDONLY);

    if (fd < 0)
        return -1;
    n = read(fd, text, sizeof(text) - 1);
    close(fd);
    if (n <= 0)
        return -1;
    text[n] = 0;
    return (long long)strtoull(text, 0, 10);
}

static void sync_clock(void)
{
    long long host = host_seconds(), drift;
    struct timespec ts = { 0 };

    if (host < 0)
        return;
    drift = host - (long long)time(0);
    if (drift < MAX_DRIFT && drift > -MAX_DRIFT)
        return;
    ts.tv_sec = host;
    clock_settime(CLOCK_REALTIME, &ts);
}

int main(void)
{
    int clip = open("/dev/clipboard", O_RDWR);
    unsigned ticks = 0;

    if (host_seconds() < 0)
        return 0;
    for (;;) {
        if (clip >= 0)
            ioctl(clip, CLIPIOC_POLL, 0);
        if (ticks++ % INTERVAL == 0)
            sync_clock();
        usleep(200000);
    }
}
EOT
    cc -O2 -o guest-shim guest-shim.c
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/guest-shim" "$pkgdir/bin/guest-shim"
    chmod 755 "$pkgdir/bin/guest-shim"
}
