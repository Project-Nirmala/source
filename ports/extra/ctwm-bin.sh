pkgname=ctwm-bin
handle=ctwm
pkgver=4.1.0
pkgrel=2
pkgdesc="Claude's tab window manager, an extended twm (prebuilt)"
depends="xz yacc xorgproto libx11 libxcb libxau libxdmcp libxext libice libsm libxt libxmu libxpm st xorg-server"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-ctwm-4.1.0-2/ctwm-4.1.0-2-x86_64.tar.gz"
sha256="bf6746cec6ce11553f7ca2ef860a3daabb9f3690b2eecdaeb4b2ed7953db8ee1"

build() {
    :
}

package() {
    cp -R "$srcdir/ctwm-4.1.0-2/." "$pkgdir/"
}
