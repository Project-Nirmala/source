pkgname=libxinerama
pkgver=1.1.4
pkgrel=1
pkgdesc="Xinerama extension library"
depends="devel xorgproto libx11 libxext"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxinerama/libxinerama_1.1.4.orig.tar.gz"
sha256="64de45e18cc76b8e703cb09b3c9d28bd16e3d05d5cd99f2d630de2d62c3acc18"

build() {
    cd "$srcdir/libXinerama-1.1.4"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    for f in Xinerama; do
        cc -O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/extensions -Isrc -c src/$f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    ar rcs libXinerama.a $OBJS
}

package() {
    cd "$srcdir/libXinerama-1.1.4"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/extensions"
    cp libXinerama.a "$pkgdir/usr/lib/"
    cp include/X11/extensions/*.h "$pkgdir/usr/include/X11/extensions/"
    cat > "$pkgdir/usr/lib/pkgconfig/xinerama.pc" <<'EOT'
Name: xinerama
Description: Xinerama extension library
Version: 1.1.4
Requires: x11 xext
Libs: -lXinerama
Cflags:
EOT
}
