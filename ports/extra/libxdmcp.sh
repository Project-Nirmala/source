pkgname=libxdmcp
pkgver=1.1.3
pkgrel=1
pkgdesc="X Display Manager Control Protocol library"
depends="devel xorgproto"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxdmcp/libxdmcp_1.1.3.orig.tar.gz"
sha256="2ef9653d32e09d1bf1b837d0e0311024979653fe755ad3aaada8db1aa6ea180c"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXdmcp-1.1.3"
    printf '#define HAVE_CONFIG_H 1\n#define HASXDMAUTH 1\n#define HAVE_ARC4RANDOM_BUF 1\n' > config.h
    OBJS=
    SRCS=
    for f in Array Fill Flush Key Read Unwrap Wrap Wraphelp Write; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -I. -Iinclude" $SRCS
    ar rcs libXdmcp.a $OBJS
}

package() {
    cd "$srcdir/libXdmcp-1.1.3"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11"
    cp libXdmcp.a "$pkgdir/usr/lib/"
    cp include/X11/Xdmcp.h "$pkgdir/usr/include/X11/"
    cat > "$pkgdir/usr/lib/pkgconfig/xdmcp.pc" <<'EOT'
Name: Xdmcp
Description: X Display Manager Control Protocol library
Version: 1.1.3
Requires: xproto
Libs: -lXdmcp
Cflags:
EOT
}
