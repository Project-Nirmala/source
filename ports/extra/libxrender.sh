pkgname=libxrender
pkgver=0.9.10
pkgrel=1
pkgdesc="X Render extension library"
depends="devel xorgproto libx11"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxrender/libxrender_0.9.10.orig.tar.gz"
sha256="770527cce42500790433df84ec3521e8bf095dfe5079454a92236494ab296adf"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXrender-0.9.10"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    SRCS=
    for f in AddTrap Color Composite Cursor FillRect FillRects Filter Glyph Picture Poly Trap Tri Xrender; do
        SRCS="$SRCS src/$f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/extensions -Isrc" $SRCS
    ar rcs libXrender.a $OBJS
}

package() {
    cd "$srcdir/libXrender-0.9.10"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/extensions"
    cp libXrender.a "$pkgdir/usr/lib/"
    cp include/X11/extensions/*.h "$pkgdir/usr/include/X11/extensions/"
    cat > "$pkgdir/usr/lib/pkgconfig/xrender.pc" <<'EOT'
Name: xrender
Description: X Render extension library
Version: 0.9.10
Requires: x11
Libs: -lXrender
Cflags:
EOT
}
