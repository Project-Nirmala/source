pkgname=twm-bin
handle=twm
pkgver=1.0.10
pkgrel=1
pkgdesc="X.Org tab window manager (prebuilt)"
depends="xorgproto libx11 libxcb libxau libxdmcp libxext libice libsm libxt libxmu st xorg-server"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-twm-1.0.10-1/twm-1.0.10-1-x86_64.tar.gz"
sha256="958a8d02b52779d168e9190b6d3545612a0666875d7c4392c07d79fc5162d8c5"

build() {
    :
}

package() {
    cp -R "$srcdir/twm-1.0.10-1/." "$pkgdir/"
}
