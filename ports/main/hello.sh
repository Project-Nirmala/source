pkgname=hello
pkgver=1.0
pkgrel=1
pkgdesc="Prints a greeting"
depends="greetlib"
source="dist/hello-1.0.tar.gz"
sha256="28a225d1bf246b162299210fc32686dddd9d4db00aabc2e999b3cec5786a2f00"

package() {
    cd hello-1.0
    mkdir -p "$pkgdir/usr/bin"
    cp hello "$pkgdir/usr/bin/hello"
    chmod 755 "$pkgdir/usr/bin/hello"
}
