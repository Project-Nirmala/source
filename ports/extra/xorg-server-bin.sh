pkgname=xorg-server-bin
handle=xorg-server
pkgver=21.1.12
pkgrel=4
pkgdesc="Xnirmala X server (xorg-server 21.1.12 with the Nirmala framebuffer DDX) and xkbcomp (prebuilt)"
depends="xorgproto xtrans libxau zlib"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-xorg-server-21.1.12-4/xorg-server-21.1.12-4-x86_64.tar.gz"
sha256="8d2569a95d5832091400bf276c6f17c7bb32421b17b940c135b34c163395480c"

build() {
    :
}

package() {
    cp -R "$srcdir/xorg-server-21.1.12-4/." "$pkgdir/"
}
