pkgname=birch
pkgver=0.1
pkgrel=1
pkgdesc="simple TUI IRC client"
depends="devel bearssl"
source="https://github.com/blixsful/cbirch/archive/57b9e8577eb71241a173722e84fe23167ccf127c.tar.gz"
sha256="38fb5ec70ce902e620263528b1bf1662d57ff9ee7c513620fb4605e06c12f881"

build() {
    cd "$srcdir/cbirch-57b9e8577eb71241a173722e84fe23167ccf127c"
    make noreadline CC=cc CFLAGS="-O2 -Wall -Wextra"
}

package() {
    cd "$srcdir/cbirch-57b9e8577eb71241a173722e84fe23167ccf127c"
    mkdir -p "$pkgdir/bin"
    cp birch "$pkgdir/bin/birch"
    chmod 755 "$pkgdir/bin/birch"
}
