pkgname=xorg-server
pkgver=21.1.12
pkgrel=3
pkgdesc="Xnirmala X server (xorg-server 21.1.12 with the Nirmala framebuffer DDX) and xkbcomp"
depends="devel xorgproto xtrans libxau zlib"
source="dist/xorg-nirmala-21.1.12.tar.gz"
sha256="044b9f71ffec82bfdbf45b53a69b9fe126479835e29539b07e3cd058c2d46e10"

build() {
    cd "$srcdir/xorg-nirmala-21.1.12"
    sh nirbuild.sh
}

package() {
    cd "$srcdir/xorg-nirmala-21.1.12"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/share/X11"
    cp out/Xnirmala "$pkgdir/usr/bin/Xnirmala"
    cp out/xkbcomp "$pkgdir/usr/bin/xkbcomp"
    chmod 755 "$pkgdir/usr/bin/Xnirmala" "$pkgdir/usr/bin/xkbcomp"
    cp -r xkb/data "$pkgdir/usr/share/X11/xkb"
}
