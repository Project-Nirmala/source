pkgname=tree
pkgver=2.1.1
pkgrel=1
pkgdesc="Directory listing as a tree built from source"
depends="devel"
source="http://archive.ubuntu.com/ubuntu/pool/universe/t/tree/tree_2.1.1.orig.tar.gz"
sha256="d3c3d55f403af7c76556546325aa1eca90b918cbaaf6d3ab60a49d8367ab90d5"

build() {
    cd "$srcdir/tree-2.1.1"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_LARGEFILE64_SOURCE -D_FILE_OFFSET_BITS=64"
    OBJS=
    for f in tree list hash color file filter info unix xml json html strverscmp; do
        cc $DEFS -c $f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    cc -o tree $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/tree-2.1.1/tree" "$pkgdir/bin/tree"
    chmod 755 "$pkgdir/bin/tree"
}
