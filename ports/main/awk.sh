pkgname=awk
pkgver=20261106
pkgrel=1
pkgdesc="The one true awk built from source"
depends="devel"
source="https://github.com/onetrueawk/awk/archive/72e9b56caddb4a6f8d1405315a5183c26b8650a4.tar.gz dist/awk-nirmala-20261106.tar.gz"
sha256="b59f2ec3f40e7446d2ca3793c829800834faf95d929eafb623c5331238eb8c9e cf6c9b256a5ea7eefc8a5ef0acc5490a91262167995b0dbd3df240090eab27d6"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/awk-72e9b56caddb4a6f8d1405315a5183c26b8650a4"
    cp "$srcdir/awk-nirmala/awkgram.tab.c" "$srcdir/awk-nirmala/awkgram.tab.h" "$srcdir/awk-nirmala/proctab.c" .
    DEFS="-O2 -I. -I$srcdir/awk-nirmala/include -D_DEFAULT_SOURCE"
    OBJS=
    SRCS=
    for f in awkgram.tab b lex lib main parse proctab run tran math; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc $DEFS -c "$srcdir/awk-nirmala/compat.c" -o compat.o
    cc -o awk $OBJS compat.o
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/awk-72e9b56caddb4a6f8d1405315a5183c26b8650a4/awk" "$pkgdir/bin/awk"
    chmod 755 "$pkgdir/bin/awk"
}
