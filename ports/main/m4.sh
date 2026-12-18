pkgname=m4
pkgver=6.7
pkgrel=1
pkgdesc="OpenBSD m4 (om4) built from source"
depends="devel"
source="https://github.com/ibara/m4/archive/refs/tags/om4-6.7.tar.gz dist/m4-nirmala-6.7.tar.gz"
sha256="569faec9990384a5f5e800d92321dbbf013a951ee59f832147298217ac5f1f39 0c6496f695d83121a8314a129b462175b1d7bcfd360b9faad53e3626dc3b4556"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/m4-om4-6.7"
    B="$srcdir/m4-nirmala"
    cp "$B/config.h" "$B/parser.c" "$B/parser.h" "$B/tokenizer.c" "$B/progname.c" .
    DEFS="-O2 -D_DEFAULT_SOURCE -D__dead= -D__unused= -DEXTENDED -I."
    OBJS=
    SRCS=
    for f in eval expr look main misc gnum4 trace tokenizer parser ohash reallocarray strlcpy strtonum progname; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o m4 $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/m4-om4-6.7/m4" "$pkgdir/bin/m4"
    chmod 755 "$pkgdir/bin/m4"
}
