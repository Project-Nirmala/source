pkgname=zstd
pkgver=1.5.6
pkgrel=1
pkgdesc="zstd compressor and libzstd (static, single thread) built from source"
depends="devel"
source="https://github.com/facebook/zstd/releases/download/v1.5.6/zstd-1.5.6.tar.gz"
sha256="8c29e06cf42aacc1eafc4077ae2ec6c6fcb96a626157e0593d5e82a34fd403c1"

build() {
    cd "$srcdir/zstd-1.5.6"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -DZSTD_DISABLE_ASM=1 -DZSTD_LEGACY_SUPPORT=0 -DXXH_NAMESPACE=ZSTD_ -Ilib -Ilib/common -Ilib/compress -Ilib/decompress -Ilib/dictBuilder -Iprograms"
    mkdir -p obj
    OBJS=
    for f in lib/common/*.c lib/compress/*.c lib/decompress/*.c lib/dictBuilder/*.c; do
        o=obj/$(basename $f .c).o
        cc $DEFS -c $f -o $o
        OBJS="$OBJS $o"
    done
    rm -f libzstd.a
    ar rcs libzstd.a $OBJS
    PO=
    for f in zstdcli zstdcli_trace util timefn fileio fileio_asyncio benchfn benchzstd datagen dibio lorem; do
        cc $DEFS -c programs/$f.c -o obj/p_$f.o
        PO="$PO obj/p_$f.o"
    done
    cc -o zstd $PO libzstd.a
}

package() {
    cd "$srcdir/zstd-1.5.6"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp zstd "$pkgdir/bin/zstd"
    chmod 755 "$pkgdir/bin/zstd"
    ln -s zstd "$pkgdir/bin/unzstd"
    ln -s zstd "$pkgdir/bin/zstdcat"
    cp libzstd.a "$pkgdir/usr/lib/libzstd.a"
    cp lib/zstd.h lib/zdict.h lib/zstd_errors.h "$pkgdir/usr/include/"
}
