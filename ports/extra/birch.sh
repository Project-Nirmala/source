pkgname=birch
pkgver=0.1
pkgrel=1
pkgdesc="simple TUI IRC client"
depends="devel bearssl"
source="https://github.com/blixsful/cbirch/archive/9d43b8d4d0034547eb402d21015eb7df17f35b14.tar.gz"
sha256="08a0218622d5cca2607e1cd4959bc4f8f1bbf82fb67c41a7fe8f541d5c78d51a"

build() {
    cd "$srcdir/cbirch-9d43b8d4d0034547eb402d21015eb7df17f35b14"
    make noreadline CC=cc CFLAGS="-O2 -Wall -Wextra"
}

package() {
    cd "$srcdir/cbirch-9d43b8d4d0034547eb402d21015eb7df17f35b14"
    mkdir -p "$pkgdir/bin"
    cp birch "$pkgdir/bin/birch"
    chmod 755 "$pkgdir/bin/birch"
}
