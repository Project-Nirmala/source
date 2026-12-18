pkgname=tree
pkgver=2.1.1
pkgrel=1
pkgdesc="Directory listing as a tree built from source"
depends="devel"
source="http://archive.ubuntu.com/ubuntu/pool/universe/t/tree/tree_2.1.1.orig.tar.gz"
sha256="d3c3d55f403af7c76556546325aa1eca90b918cbaaf6d3ab60a49d8367ab90d5"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/tree-2.1.1"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_LARGEFILE64_SOURCE -D_FILE_OFFSET_BITS=64"
    OBJS=
    SRCS=
    for f in tree list hash color file filter info unix xml json html strverscmp; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o tree $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/tree-2.1.1/tree" "$pkgdir/bin/tree"
    chmod 755 "$pkgdir/bin/tree"
}
