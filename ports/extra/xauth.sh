pkgname=xauth
pkgver=1.1.2
pkgrel=1
pkgdesc="X authority file utility"
depends="devel xorgproto libx11 libxcb libxau libxdmcp libxext libxmuu"
source="http://archive.ubuntu.com/ubuntu/pool/main/x/xauth/xauth_1.1.2.orig.tar.gz"
sha256="84d27a1023d8da524c134f424b312e53cb96e08871f96868aa20316bfcbbc054"

build() {
    cd "$srcdir/xauth-1.1.2"
    cat > config.h <<'EOT'
#define PACKAGE_VERSION "1.1.2"
#define PACKAGE_STRING "xauth 1.1.2"
#define HAVE_STRLCPY 1
#define HAVE_REALLOCARRAY 1
#define UNIXCONN 1
#define TCPCONN 1
EOT
    OBJS=
    for f in gethost parsedpy process xauth; do
        cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -c $f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    cc -o xauth $OBJS -lXmuu -lXext -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/xauth-1.1.2"
    mkdir -p "$pkgdir/usr/bin"
    cp xauth "$pkgdir/usr/bin/xauth"
    chmod 755 "$pkgdir/usr/bin/xauth"
}
