pkgname=gzip
pkgver=1.0
pkgrel=1
pkgdesc="gzip, gunzip and zcat built from source against zlib"
depends="devel"
source="https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz dist/gzip-nirmala-1.0.tar.gz"
sha256="9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 19add0529725cd38ea653f5d0d64477b5b2e159980f9b23b3552df7945e44b3e"

build() {
    cd "$srcdir/zlib-1.3.1"
    DEFS="-O2 -I. -D_DEFAULT_SOURCE -DZ_HAVE_UNISTD_H -DHAVE_VSNPRINTF"
    OBJS=
    for f in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
        cc $DEFS -c $f.c -o z_$f.o
        OBJS="$OBJS z_$f.o"
    done
    rm -f libz.a
    ar rcs libz.a $OBJS
    cc $DEFS -c "$srcdir/gzip-nirmala/gzip.c" -o gzip.o
    cc -o gzip gzip.o -L. -lz
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/zlib-1.3.1/gzip" "$pkgdir/bin/gzip"
    chmod 755 "$pkgdir/bin/gzip"
    ln -s gzip "$pkgdir/bin/gunzip"
    ln -s gzip "$pkgdir/bin/zcat"
}
