pkgname=libxaw
pkgver=1.0.14
pkgrel=2
pkgdesc="X11 Xaw library"
depends="devel xorgproto libx11 libxext libxt libxmu libxpm"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxaw/libxaw_1.0.14.orig.tar.gz"
sha256="59cfed2712cc80bbfe62dd1aacf24f58d74a76dd08329a922077b134a8d8048f"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXaw-1.0.14"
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
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/Xaw -Isrc -Dwint_t=int -DMB_LEN_MAX=4 -include sys/select.h' $SRCS
    ar rcs libXaw.a $OBJS
}

package() {
    cd "$srcdir/libXaw-1.0.14"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/Xaw"
    cp libXaw.a "$pkgdir/usr/lib/"
    cp include/X11/Xaw/*.h "$pkgdir/usr/include/X11/Xaw/"
    cat > "$pkgdir/usr/lib/pkgconfig/xaw7.pc" <<'EOT'
Name: xaw7
Description: X11 Xaw library
Version: 1.0.14
Libs: -lXaw
Cflags:
EOT
}
