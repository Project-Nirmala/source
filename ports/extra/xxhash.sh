pkgname=xxhash
pkgver=0.8.3
pkgrel=1
pkgdesc="xxHash library (static) and xxhsum built from source"
depends="devel"
source="https://github.com/Cyan4973/xxHash/archive/refs/tags/v0.8.3.tar.gz"
sha256="aae608dfe8213dfd05d909a57718ef82f30722c392344583d3f39050c7f29a80"

build() {
    cd "$srcdir/xxHash-0.8.3"
    DEFS="-O2 -D_DEFAULT_SOURCE -I. -Icli"
    mkdir -p obj
    cc $DEFS -c xxhash.c -o obj/xxhash.o
    rm -f libxxhash.a
    ar rcs libxxhash.a obj/xxhash.o
    PO=
    for f in xxhsum xsum_os_specific xsum_output xsum_sanity_check xsum_bench; do
        cc $DEFS -c cli/$f.c -o obj/c_$f.o
        PO="$PO obj/c_$f.o"
    done
    cc -o xxhsum $PO libxxhash.a
}

package() {
    cd "$srcdir/xxHash-0.8.3"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp xxhsum "$pkgdir/bin/xxhsum"
    chmod 755 "$pkgdir/bin/xxhsum"
    ln -s xxhsum "$pkgdir/bin/xxh32sum"
    ln -s xxhsum "$pkgdir/bin/xxh64sum"
    ln -s xxhsum "$pkgdir/bin/xxh128sum"
    cp libxxhash.a "$pkgdir/usr/lib/libxxhash.a"
    cp xxhash.h xxh3.h "$pkgdir/usr/include/"
}
