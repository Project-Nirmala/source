pkgname=links-bin
handle=links
pkgver=2.8
pkgrel=5
pkgdesc="Links, web browser accessible from terminal (prebuilt)"
depends="zlib bzip2 bearssl"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-links-2.8-5/links-2.8-5-x86_64.tar.gz"
sha256="6d5227fafd52e5f9dd8de4fedac3eaf649ca7fd38586e3e7ae0b6148d3a9bec2"

build() {
    :
}

package() {
    cp -R "$srcdir/links-2.8-5/." "$pkgdir/"
}
