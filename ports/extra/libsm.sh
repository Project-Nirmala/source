pkgname=libsm
pkgver=1.2.3
pkgrel=2
pkgdesc="X11 SM library"
depends="devel xorgproto xtrans libice"
source="http://archive.ubuntu.com/ubuntu/pool/main/libs/libsm/libsm_1.2.3.orig.tar.gz"
sha256="1e92408417cb6c6c477a8a6104291001a40b3bb56a4a60608fdd9cd2c5a0f320"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libSM-1.2.3"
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
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/SM -Isrc -DICE_t -DTRANS_CLIENT -DUNIXCONN' $SRCS
    ar rcs libSM.a $OBJS
}

package() {
    cd "$srcdir/libSM-1.2.3"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11/SM"
    cp libSM.a "$pkgdir/usr/lib/"
    cp include/X11/SM/*.h "$pkgdir/usr/include/X11/SM/"
    cat > "$pkgdir/usr/lib/pkgconfig/sm.pc" <<'EOT'
Name: sm
Description: X11 SM library
Version: 1.2.3
Libs: -lSM
Cflags:
EOT
}
