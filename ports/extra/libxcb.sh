pkgname=libxcb
pkgver=1.17.0
pkgrel=1
pkgdesc="X protocol C binding"
depends="devel xorgproto libxau libxdmcp"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxcb/libxcb_1.17.0.orig.tar.gz dist/libxcb-gen-nirmala-1.17.0.tar.gz"
sha256="2c69287424c9e2128cb47ffe92171e10417041ec2963bceafb65cb3fcf8f0b85 39721ab9fed8aa137638f583c4bd7adde28bf24bba8e89018793b54234fd853c"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libxcb-1.17.0/src"
    cp "$srcdir"/libxcb-gen/* .
    cat > config.h <<'EOT'
#define XCB_QUEUE_BUFFER_SIZE 16384
#define IOV_MAX 16
#define USE_POLL 1
#define HASXDMAUTH 1
#define HAVE_CONFIG_H 1
EOT
    OBJS=
    SRCS=
    for f in xcb_auth xcb_conn xcb_ext xcb_in xcb_list xcb_out xcb_util xcb_xid xproto bigreq xc_misc ge xinerama shape sync render xfixes randr composite damage xtest shm; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "-O2 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=600 -DHAVE_CONFIG_H -I." $SRCS
    ar rcs libxcb.a $OBJS
}

package() {
    cd "$srcdir/libxcb-1.17.0/src"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/xcb"
    cp libxcb.a "$pkgdir/usr/lib/"
    cp xcb.h xcbext.h xproto.h bigreq.h xc_misc.h ge.h xinerama.h shape.h sync.h render.h xfixes.h randr.h composite.h damage.h xtest.h shm.h "$pkgdir/usr/include/xcb/"
    cat > "$pkgdir/usr/lib/pkgconfig/xcb.pc" <<'EOT'
Name: XCB
Description: X-protocol C Binding
Version: 1.17.0
Requires.private: xau xdmcp
Libs: -lxcb
Cflags:
EOT
}
