pkgname=bzip2-bin
handle=bzip2
pkgver=1.0.8
pkgrel=1
pkgdesc="bzip2 compressor and libbz2 (static) built from source (prebuilt)"
depends=""
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-bzip2-1.0.8-1/bzip2-1.0.8-1-x86_64.tar.gz"
sha256="0791121d10d64d9faf1ed35c651a96980ffb167cfb3679f8778ff6eb8e35ade4"

build() {
    :
}

package() {
    cp -R "$srcdir/bzip2-1.0.8-1/." "$pkgdir/"
}
