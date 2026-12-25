pkgname=libx11-bin
handle=libx11
pkgver=1.8.7
pkgrel=1
pkgdesc="Xlib, the X11 client library (prebuilt)"
depends="xorgproto xtrans libxcb"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-libx11-1.8.7-1/libx11-1.8.7-1-x86_64.tar.gz"
sha256="553c040e3ce6e5bb438a9fbaebb81c59fd1cb201a9f5b84ab501c426f10a9185"

build() {
    :
}

package() {
    cp -R "$srcdir/libx11-1.8.7-1/." "$pkgdir/"
}
