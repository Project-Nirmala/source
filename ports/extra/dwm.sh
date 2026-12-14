pkgname=dwm
pkgver=6.4
pkgrel=2
pkgdesc="dwm dynamic window manager using X core fonts"
depends="devel libx11 libxinerama libxext libxcb libxau libxdmcp st xorg-server"
source="dist/dwm-nirmala-6.4.tar.gz"
sha256="6951ec64a76e9c2d4de814f80bb8eac3ded486830f465b28933541931ac00445"
choices="
MODKEY|menu|1|Window manager modifier key|Alt (Mod1),Super (Mod4)
CONFIGURE|yn|0|Edit config.h before building?
"

build() {
    cd "$srcdir/dwm"
    saved=${NIRPKG_ROOT:-}/var/db/nirpkg/config/dwm.h
    cp config.def.h config.h
    if [ "${MODKEY:-1}" = 2 ]; then
        sed "s/#define MODKEY Mod1Mask/#define MODKEY Mod4Mask/" config.h > config.h.new
        mv config.h.new config.h
    fi
    if [ "${CONFIGURE:-0}" = 1 ]; then
        if [ -f "$saved" ]; then
            cp "$saved" config.h
        fi
        ${EDITOR:-vi} config.h < /dev/tty > /dev/tty 2>&1
        mkdir -p "${saved%/*}"
        cp config.h "$saved"
    fi
    for f in drw dwm util; do
        cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L -DVERSION=\"6.4\" -DXINERAMA -c $f.c -o $f.o
    done
    cc -o dwm drw.o dwm.o util.o -lXinerama -lXext -lX11 -lxcb -lXau -lXdmcp
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/dwm/dwm" "$pkgdir/bin/dwm"
    chmod 755 "$pkgdir/bin/dwm"
}
