pkgname=bzip2
pkgver=1.0.8
pkgrel=1
pkgdesc="bzip2 compressor and libbz2 (static) built from source"
depends="devel"
source="http://archive.ubuntu.com/ubuntu/pool/main/b/bzip2/bzip2_1.0.8.orig.tar.gz"
sha256="ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269"

build() {
    cd "$srcdir/bzip2-1.0.8"
    DEFS="-O2 -D_FILE_OFFSET_BITS=64 -D_DEFAULT_SOURCE"
    OBJS=
    for f in blocksort huffman crctable randtable compress decompress bzlib; do
        cc $DEFS -c $f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    rm -f libbz2.a
    ar rcs libbz2.a $OBJS
    cc $DEFS -c bzip2.c -o bzip2.o
    cc -o bzip2 bzip2.o -L. -lbz2
    cc $DEFS -c bzip2recover.c -o bzip2recover.o
    cc -o bzip2recover bzip2recover.o
}

package() {
    cd "$srcdir/bzip2-1.0.8"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp bzip2 "$pkgdir/bin/bzip2"
    cp bzip2recover "$pkgdir/bin/bzip2recover"
    chmod 755 "$pkgdir/bin/bzip2" "$pkgdir/bin/bzip2recover"
    ln -s bzip2 "$pkgdir/bin/bunzip2"
    ln -s bzip2 "$pkgdir/bin/bzcat"
    cp libbz2.a "$pkgdir/usr/lib/libbz2.a"
    cp bzlib.h "$pkgdir/usr/include/bzlib.h"
}
