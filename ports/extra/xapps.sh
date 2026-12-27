pkgname=xapps
pkgver=1.0
pkgrel=1
pkgdesc="Small X apps: xprop, xkill, xsetroot"
depends="devel xorgproto libx11 libxcb libxau libxdmcp libxmuu"
source="dist/xapps-nirmala-1.0.tar.gz"
sha256="77a88d14ba5a1dfdd773fcc0c78aff3fbaa9c23ace5fd02a53bb32baa76e437a"

build() {
    cd "$srcdir/xapps"
    sed 's,"X11/bitmaps/gray","gray.xbm",' xsetroot.c > xsetroot.c.new
    mv xsetroot.c.new xsetroot.c
    for f in clientwin dsimple xprop xkill xsetroot; do
        echo "  CC $f.c"
        cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DPACKAGE_STRING='"xapps 1.0"' -I. -c $f.c -o $f.o
    done
    cc -o xprop xprop.o dsimple.o clientwin.o -lXmuu -lX11 -lxcb -lXau -lXdmcp
    cc -o xkill xkill.o -lXmuu -lX11 -lxcb -lXau -lXdmcp
    cc -o xsetroot xsetroot.o -lXmuu -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/xapps"
    mkdir -p "$pkgdir/usr/bin"
    cp xprop xkill xsetroot "$pkgdir/usr/bin/"
    chmod 755 "$pkgdir/usr/bin/xprop" "$pkgdir/usr/bin/xkill" "$pkgdir/usr/bin/xsetroot"
}
