pkgname=xorg-server-bin
handle=xorg-server
pkgver=21.1.12
pkgrel=3
pkgdesc="Xnirmala X server (xorg-server 21.1.12 with the Nirmala framebuffer DDX) and xkbcomp (prebuilt)"
depends="xorgproto xtrans libxau zlib"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-xorg-server-21.1.12-3/xorg-server-21.1.12-3-x86_64.tar.gz"
sha256="0eaaf6396645bdfba8173e353d600259c875f74906b3d5ed34a5cefe5379feed"

build() {
    :
}

package() {
    cp -R "$srcdir/xorg-server-21.1.12-3/." "$pkgdir/"
}
