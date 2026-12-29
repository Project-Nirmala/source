pkgname=libpng
pkgver=1.6.59
pkgrel=1
pkgdesc="PNG image library"
depends="devel zlib"
source="https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.59.tar.gz"
sha256="2540302a1844ad2b2b501977abecfa850f265f97b78f065a712ab4074a89f5b5"

build() {
    cd "$srcdir/libpng-1.6.59"
    cp scripts/pnglibconf.h.prebuilt pnglibconf.h
    OBJS=
    for n in png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil; do
        echo "  CC $n.c"
        cc -O2 -I. -c "$n.c" -o "$n.o"
        OBJS="$OBJS $n.o"
    done
    ar rcs libpng.a $OBJS
}

package() {
    cd "$srcdir/libpng-1.6.59"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include"
    cp libpng.a "$pkgdir/usr/lib/"
    cp png.h pngconf.h pnglibconf.h "$pkgdir/usr/include/"
    cat > "$pkgdir/usr/lib/pkgconfig/libpng.pc" <<'EOT'
Name: libpng
Description: PNG image library
Version: 1.6.59
Libs: -lpng -lz -lm
Cflags:
EOT
}
