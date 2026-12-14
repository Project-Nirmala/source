pkgname=dmenu
pkgver=5.3
pkgrel=1
pkgdesc="dmenu dynamic menu built from source"
depends="devel pkgconf libx11 libxinerama libxft fontconfig freetype"
source="git+https://git.suckless.org/dmenu#5.3"
sha256=""

build() {
    cd "$srcdir/dmenu"
    PKGS="x11 xinerama xft fontconfig freetype2"
    CF="$(pkgconf --cflags $PKGS)"
    LF="$(pkgconf --static --libs $PKGS)"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L -DVERSION=\"5.3\" -DXINERAMA $CF"
    for f in dmenu drw util; do
        cc $DEFS -c $f.c -o $f.o
    done
    cc -o dmenu dmenu.o drw.o util.o $LF
    cc $DEFS -c stest.c -o stest.o
    cc -o stest stest.o $LF
}

package() {
    cd "$srcdir/dmenu"
    mkdir -p "$pkgdir/bin"
    cp dmenu dmenu_path dmenu_run stest "$pkgdir/bin/"
    chmod 755 "$pkgdir/bin/dmenu" "$pkgdir/bin/dmenu_path" "$pkgdir/bin/dmenu_run" "$pkgdir/bin/stest"
}
