pkgname=jwm-bin
handle=jwm
pkgver=2.4.6
pkgrel=1
pkgdesc="Joe's Window Manager using X core fonts (prebuilt)"
depends="xorgproto libx11 libxcb libxau libxdmcp libxext libxinerama st xorg-server"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-jwm-2.4.6-1/jwm-2.4.6-1-x86_64.tar.gz"
sha256="c1ee6e0d753f98beb6f19a6e8e7611d8b6fc9d9538b4b15eee6247ae70032e74"

build() {
    :
}

package() {
    cp -R "$srcdir/jwm-2.4.6-1/." "$pkgdir/"
}
