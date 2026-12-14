pkgname=xorgproto
pkgver=2023.2
pkgrel=1
pkgdesc="X.Org protocol headers"
depends=""
source="http://archive.ubuntu.com/ubuntu/pool/main/x/xorgproto/xorgproto_2023.2.orig.tar.gz"
sha256="c791aad9b5847781175388ebe2de85cb5f024f8dabf526d5d699c4f942660cc3"

build() {
    cd "$srcdir/xorgproto-2023.2/include/X11"
    sed "s/@USE_FDS_BITS@/fds_bits/" Xpoll.h.in > Xpoll.h
}

package() {
    cd "$srcdir/xorgproto-2023.2/include"
    mkdir -p "$pkgdir/usr/include"
    cp -R X11 GL "$pkgdir/usr/include/"
    rm -f "$pkgdir/usr/include/X11/Xpoll.h.in"
}
