pkgname=libcurl-bin
handle=libcurl
pkgver=8.11.1
pkgrel=1
pkgdesc="libcurl (http, https, file) with LibreSSL, library and headers built from source (prebuilt)"
depends="libressl"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-libcurl-8.11.1-1/libcurl-8.11.1-1-x86_64.tar.gz"
sha256="7f89a42b661d5deaf7119ad806885f6138d8551615ca81f8957b0cbb42b55ae0"

build() {
    :
}

package() {
    cp -R "$srcdir/libcurl-8.11.1-1/." "$pkgdir/"
}
