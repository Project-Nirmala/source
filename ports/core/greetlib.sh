pkgname=greetlib
pkgver=1.0
pkgrel=1
pkgdesc="Greeting data used by hello"
depends=""
source="dist/greetlib-1.0.tar.gz"
sha256="731b2dd0ba94bd24bb8aa730b610f8ce35ef3a4baebddcfbaac064187a59a61c"

package() {
    cd greetlib-1.0
    mkdir -p "$pkgdir/usr/share/greetlib"
    cp share/greeting.txt "$pkgdir/usr/share/greetlib/greeting.txt"
}
