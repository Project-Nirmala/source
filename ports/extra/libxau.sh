pkgname=libxau
pkgver=1.0.11
pkgrel=1
pkgdesc="X11 authorization library"
depends="devel xorgproto"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxau/libxau_1.0.11.orig.tar.gz"
sha256="3a321aaceb803577a4776a5efe78836eb095a9e44bbc7a465d29463e1a14f189"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXau-1.0.11"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    SRCS=
    for f in AuDispose AuFileName AuGetAddr AuGetBest AuLock AuRead AuUnlock AuWrite; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude" $SRCS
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
