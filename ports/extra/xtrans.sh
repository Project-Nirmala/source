pkgname=xtrans
pkgver=1.4.0
pkgrel=1
pkgdesc="X transport library sources used by libX11 and the X server"
depends=""
source="http://archive.ubuntu.com/ubuntu/pool/main/x/xtrans/xtrans_1.4.0.orig.tar.gz"
sha256="48ed850ce772fef1b44ca23639b0a57e38884045ed2cbb18ab137ef33ec713f9"

package() {
    cd "$srcdir/xtrans-1.4.0"
    mkdir -p "$pkgdir/usr/include/X11/Xtrans"
    cp *.h *.c "$pkgdir/usr/include/X11/Xtrans/"
}
