pkgname=zlib-bin
handle=zlib
pkgver=1.3.1
pkgrel=1
pkgdesc="zlib compression library (static) built from source (prebuilt)"
depends=""
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-zlib-1.3.1-1/zlib-1.3.1-1-x86_64.tar.gz"
sha256="bdb6866e09fd40a8bb7edfae780dd7289bf851b2f83a484ae570fe4769fcd0ea"

build() {
    :
}

package() {
    cp -R "$srcdir/zlib-1.3.1-1/." "$pkgdir/"
}
