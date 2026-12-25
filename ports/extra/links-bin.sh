pkgname=links-bin
handle=links
pkgver=2.8
pkgrel=4
pkgdesc="Links, web browser accessible from terminal (prebuilt)"
depends="zlib bzip2 bearssl"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-links-2.8-4/links-2.8-4-x86_64.tar.gz"
sha256="8b89bbac1188890cb35891ec5583813777e2ddd2af7e69a47e5462f1f6bcf9d5"

build() {
    :
}

package() {
    cp -R "$srcdir/links-2.8-4/." "$pkgdir/"
}
