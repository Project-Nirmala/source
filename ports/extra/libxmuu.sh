pkgname=libxmuu
pkgver=1.1.3
pkgrel=1
pkgdesc="X11 miscellaneous micro-utility library"
depends="devel xorgproto libx11"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxmu/libxmu_1.1.3.orig.tar.gz"
sha256="5bd9d4ed1ceaac9ea023d86bf1c1632cd3b172dce4a193a72a94e1d9df87a62e"

build() {
    cd "$srcdir/libXmu-1.1.3"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    for f in ClientWin CursorName DefErrMsg GetHost Lower; do
        cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/Xmu -c src/$f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    ar rcs libXmuu.a $OBJS
}

package() {
    cd "$srcdir/libXmu-1.1.3"
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include/X11/Xmu"
    cp libXmuu.a "$pkgdir/usr/lib/"
    cp include/X11/Xmu/*.h "$pkgdir/usr/include/X11/Xmu/"
}
