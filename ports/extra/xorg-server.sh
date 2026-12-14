pkgname=xorg-server
pkgver=21.1.12
pkgrel=1
pkgdesc="Xnirmala X server (xorg-server 21.1.12 with the Nirmala framebuffer DDX) and xkbcomp"
depends="devel xorgproto xtrans libxau zlib"
source="dist/xorg-nirmala-21.1.12.tar.gz"
sha256="a7a7e3f037c65d67b893a23ccaf73727f84fe4b946bcbcf575fe2eacb84525b1"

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
