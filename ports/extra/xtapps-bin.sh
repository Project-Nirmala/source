pkgname=xtapps-bin
handle=xtapps
pkgver=1.0
pkgrel=2
pkgdesc="Xt apps: xeyes, xclock, xmessage (prebuilt)"
depends="xorgproto libx11 libxcb libxau libxdmcp libxext libice libsm libxt libxmu libxpm libxaw"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-xtapps-1.0-2/xtapps-1.0-2-x86_64.tar.gz"
sha256="e8aafb7a02dbfadf4da2e1fcde2fb0708f2b97f8d5a22fdd9767cdceebf2d412"

build() {
    :
}

package() {
    cp -R "$srcdir/xtapps-1.0-2/." "$pkgdir/"
}
