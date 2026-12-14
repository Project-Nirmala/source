pkgname=libxau
pkgver=1.0.11
pkgrel=1
pkgdesc="X11 authorization library"
depends="devel xorgproto"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxau/libxau_1.0.11.orig.tar.gz"
sha256="3a321aaceb803577a4776a5efe78836eb095a9e44bbc7a465d29463e1a14f189"

build() {
    cd "$srcdir/libXau-1.0.11"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    for f in AuDispose AuFileName AuGetAddr AuGetBest AuLock AuRead AuUnlock AuWrite; do
        cc -O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -c $f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    ar rcs libXau.a $OBJS
}

package() {
    cd "$srcdir/libXau-1.0.11"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11"
    cp libXau.a "$pkgdir/usr/lib/"
    cp include/X11/Xauth.h "$pkgdir/usr/include/X11/"
    cat > "$pkgdir/usr/lib/pkgconfig/xau.pc" <<'EOT'
Name: Xau
Description: X authorization file management library
Version: 1.0.11
Requires: xproto
Libs: -lXau
Cflags:
EOT
}
