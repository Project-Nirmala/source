pkgname=libxpm
pkgver=3.5.17
pkgrel=2
pkgdesc="X11 Xpm library"
depends="devel xorgproto libx11"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxpm/libxpm_3.5.17.orig.tar.gz"
sha256="959466c7dfcfcaa8a65055bfc311f74d4c43d9257900f85ab042604d286df0c6"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXpm-3.5.17"
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    SRCS=
    OBJS=
    for f in src/*.c; do
        o=${f##*/}
        o=${o%.c}.o
        case $o in sharedlib.o|amigax.o|simx.o) continue ;; esac
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11 -Isrc -DNO_ZPIPE' $SRCS
    ar rcs libXpm.a $OBJS
}

package() {
    cd "$srcdir/libXpm-3.5.17"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11"
    cp libXpm.a "$pkgdir/usr/lib/"
    cp include/X11/*.h "$pkgdir/usr/include/X11/"
    cat > "$pkgdir/usr/lib/pkgconfig/xpm.pc" <<'EOT'
Name: xpm
Description: X11 Xpm library
Version: 3.5.17
Libs: -lXpm
Cflags:
EOT
}
