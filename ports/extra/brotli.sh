pkgname=brotli
pkgver=1.1.0
pkgrel=1
pkgdesc="brotli compressor and libbrotli (static) built from source"
depends="devel"
source="https://github.com/google/brotli/archive/refs/tags/v1.1.0.tar.gz"
sha256="e720a6ca29428b803f4ad165371771f5398faba397edf6778837a18599ea13ff"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/brotli-1.1.0"
    DEFS="-O2 -D_DEFAULT_SOURCE -Ic/include"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in c/common/*.c c/dec/*.c c/enc/*.c; do
        o=obj/$(echo ${f%.c} | tr / _).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$DEFS" $SRCS
    rm -f libbrotli.a
    ar rcs libbrotli.a $OBJS
    cc $DEFS -c c/tools/brotli.c -o obj/brotli_tool.o
    cc -o brotli obj/brotli_tool.o libbrotli.a
}

package() {
    cd "$srcdir/brotli-1.1.0"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include/brotli"
    cp brotli "$pkgdir/bin/brotli"
    chmod 755 "$pkgdir/bin/brotli"
    cp libbrotli.a "$pkgdir/usr/lib/libbrotli.a"
    cp c/include/brotli/*.h "$pkgdir/usr/include/brotli/"
}
