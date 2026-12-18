pkgname=libxinerama
pkgver=1.1.4
pkgrel=1
pkgdesc="Xinerama extension library"
depends="devel xorgproto libx11 libxext"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxinerama/libxinerama_1.1.4.orig.tar.gz"
sha256="64de45e18cc76b8e703cb09b3c9d28bd16e3d05d5cd99f2d630de2d62c3acc18"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXinerama-1.1.4"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    SRCS=
    for f in Xinerama; do
        SRCS="$SRCS src/$f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/extensions -Isrc" $SRCS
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
