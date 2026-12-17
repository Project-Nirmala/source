pkgname=birch
pkgver=0.1
pkgrel=1
pkgdesc="simple TUI IRC client"
depends="devel bearssl"
source="https://github.com/blixsful/cbirch/archive/refs/heads/master.tar.gz"
sha256="0f821d12656fbf51d5f02057d86d96447e29263c4decbda38b43efe0ffd98894"

build() {
    cd "$srcdir/cbirch-master"
    make noreadline CC=cc CFLAGS="-O2 -Wall -Wextra"
}

package() {
    cd "$srcdir/cbirch-master"
    mkdir -p "$pkgdir/bin"
    cp birch "$pkgdir/bin/birch"
    chmod 755 "$pkgdir/bin/birch"
}
