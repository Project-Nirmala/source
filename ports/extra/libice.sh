pkgname=libice
pkgver=1.0.10
pkgrel=2
pkgdesc="X11 ICE library"
depends="devel xorgproto xtrans"
source="http://archive.ubuntu.com/ubuntu/pool/main/libi/libice/libice_1.0.10.orig.tar.gz"
sha256="1116bc64c772fd127a0d0c0ffa2833479905e3d3d8197740b3abd5f292f22d2d"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libICE-1.0.10"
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
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/ICE -Isrc -DICE_t -DTRANS_SERVER -DTRANS_CLIENT -DUNIXCONN' $SRCS
    ar rcs libICE.a $OBJS
}

package() {
    cd "$srcdir/libICE-1.0.10"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/ICE"
    cp libICE.a "$pkgdir/usr/lib/"
    cp include/X11/ICE/*.h "$pkgdir/usr/include/X11/ICE/"
    cat > "$pkgdir/usr/lib/pkgconfig/ice.pc" <<'EOT'
Name: ice
Description: X11 ICE library
Version: 1.0.10
Libs: -lICE
Cflags:
EOT
}
