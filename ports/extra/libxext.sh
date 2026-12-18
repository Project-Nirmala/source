pkgname=libxext
pkgver=1.3.4
pkgrel=1
pkgdesc="X11 miscellaneous extension library"
depends="devel xorgproto libx11"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxext/libxext_1.3.4.orig.tar.gz"
sha256="8ef0789f282826661ff40a8eef22430378516ac580167da35cc948be9041aac1"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXext-1.3.4"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    OBJS=
    SRCS=
    for f in DPMS MITMisc XAppgroup XEVI XLbx XMultibuf XSecurity XShape XShm XSync XTestExt1 Xcup Xdbe Xge extutil globals; do
        SRCS="$SRCS src/$f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/extensions -Isrc" $SRCS
    ar rcs libXext.a $OBJS
}

package() {
    cd "$srcdir/libXext-1.3.4"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/extensions"
    cp libXext.a "$pkgdir/usr/lib/"
    cp include/X11/extensions/*.h "$pkgdir/usr/include/X11/extensions/"
    cat > "$pkgdir/usr/lib/pkgconfig/xext.pc" <<'EOT'
Name: xext
Description: X11 miscellaneous extension library
Version: 1.3.4
Requires: x11
Libs: -lXext
Cflags:
EOT
}
