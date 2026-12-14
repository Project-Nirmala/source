pkgname=lz4
pkgver=1.10.0
pkgrel=1
pkgdesc="lz4 compressor and liblz4 (static) built from source"
depends="devel"
source="https://github.com/lz4/lz4/releases/download/v1.10.0/lz4-1.10.0.tar.gz"
sha256="537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b"

build() {
    cd "$srcdir/lz4-1.10.0"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -Ilib -Iprograms"
    mkdir -p obj
    OBJS=
    for f in lz4 lz4hc lz4frame xxhash; do
        cc $DEFS -c lib/$f.c -o obj/$f.o
        OBJS="$OBJS obj/$f.o"
    done
    rm -f liblz4.a
    ar rcs liblz4.a $OBJS
    PO=
    for f in lz4cli lz4io bench util timefn lorem threadpool; do
        cc $DEFS -c programs/$f.c -o obj/p_$f.o
        PO="$PO obj/p_$f.o"
    done
    cc -o lz4 $PO liblz4.a
}

package() {
    cd "$srcdir/lz4-1.10.0"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp lz4 "$pkgdir/bin/lz4"
    chmod 755 "$pkgdir/bin/lz4"
    ln -s lz4 "$pkgdir/bin/unlz4"
    ln -s lz4 "$pkgdir/bin/lz4cat"
    cp liblz4.a "$pkgdir/usr/lib/liblz4.a"
    cp lib/lz4.h lib/lz4hc.h lib/lz4frame.h "$pkgdir/usr/include/"
}
