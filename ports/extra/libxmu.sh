pkgname=libxmu
pkgver=1.1.3
pkgrel=3
pkgdesc="X11 Xmu library"
depends="devel xorgproto libxmuu libx11 libxext libxt"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxmu/libxmu_1.1.3.orig.tar.gz"
sha256="5bd9d4ed1ceaac9ea023d86bf1c1632cd3b172dce4a193a72a94e1d9df87a62e"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXmu-1.1.3"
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
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11/Xmu -Isrc ' $SRCS
    ar rcs libXmu.a $OBJS
}

package() {
    cd "$srcdir/libXmu-1.1.3"
    mkdir -p "$pkgdir/usr/lib/pkgconfig"
    cp libXmu.a "$pkgdir/usr/lib/"
    cat > "$pkgdir/usr/lib/pkgconfig/xmu.pc" <<'EOT'
Name: xmu
Description: X11 Xmu library
Version: 1.1.3
Libs: -lXmu
Cflags:
EOT
}
