pkgname=bzip2
pkgver=1.0.8
pkgrel=1
pkgdesc="bzip2 compressor and libbz2 (static) built from source"
depends="devel"
source="http://archive.ubuntu.com/ubuntu/pool/main/b/bzip2/bzip2_1.0.8.orig.tar.gz"
sha256="ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/bzip2-1.0.8"
    sed \
    	-e 's/^#   define MY_S_ISREG  S_ISREG$/#   define MY_S_ISREG(x)  S_ISREG(x)/' \
    	-e 's/^#   define MY_S_ISDIR  S_ISDIR$/#   define MY_S_ISDIR(x)  S_ISDIR(x)/' \
    	bzip2.c > bzip2.c.new && mv bzip2.c.new bzip2.c
    DEFS="-O2 -D_FILE_OFFSET_BITS=64 -D_DEFAULT_SOURCE"
    OBJS=
    SRCS=
    for f in blocksort huffman crctable randtable compress decompress bzlib; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS bzip2.c:bzip2.o bzip2recover.c:bzip2recover.o
    rm -f libbz2.a
    ar rcs libbz2.a $OBJS
    cc -o bzip2 bzip2.o -L. -lbz2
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
