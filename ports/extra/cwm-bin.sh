pkgname=cwm-bin
handle=cwm
pkgver=7.4
pkgrel=1
pkgdesc="OpenBSD calm window manager using X core fonts (prebuilt)"
depends="yacc xorgproto libx11 libxcb libxau libxdmcp st xorg-server"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-cwm-7.4-1/cwm-7.4-1-x86_64.tar.gz"
sha256="a3f725a257a25f6b27387d35911a72c08d59a680da0ace3c694b71d93ac43cca"

build() {
    :
}

package() {
    cp -R "$srcdir/cwm-7.4-1/." "$pkgdir/"
}
