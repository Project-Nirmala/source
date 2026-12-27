pkgname=mpg123
pkgver=1.32.5
pkgrel=1
pkgdesc="MPEG audio player with OSS output"
depends="devel"
source="dist/mpg123-1.32.5.tar.gz"
sha256="705e46cbaf2c731437789e780f62034f3b6cb45c4b734ddf1d6615a8af55da34"

build() {
    cd "$srcdir/mpg123-1.32.5"
    CC=cc ./configure --build=x86_64-unknown-elf --prefix=/usr --with-audio=oss \
        --with-default-audio=oss --with-cpu=generic_fpu --disable-shared --enable-static \
        --disable-modules --disable-components --enable-libmpg123 --enable-libout123 \
        --enable-libsyn123 --enable-programs
    nirmake
}

package() {
    cd "$srcdir/mpg123-1.32.5"
    mkdir -p "$pkgdir/bin"
    cp src/mpg123 "$pkgdir/bin/mpg123"
    chmod 755 "$pkgdir/bin/mpg123"
}
