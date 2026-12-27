pkgname=xtapps
pkgver=1.0
pkgrel=2
pkgdesc="Xt apps: xeyes, xclock, xmessage"
depends="devel xorgproto libx11 libxcb libxau libxdmcp libxext libice libsm libxt libxmu libxpm libxaw"
source="dist/xtapps-nirmala-1.0.tar.gz"
sha256="27d660e3be792a2889ac5a834abe597d230c06df7462bbe1c0296253eb4e6aad"

build() {
    for app in xeyes xclock xmessage; do
        cd "$srcdir/xtapps/$app"
        OBJS=
        for f in *.c; do
            echo "  CC $app/$f"
            cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DPACKAGE_STRING='"xtapps 1.0"' -Dfabsf=fabs -I. -c $f -o ${f%.c}.o
            OBJS="$OBJS ${f%.c}.o"
        done
        cc -o $app $OBJS -lXaw -lXmu -lXt -lSM -lICE -lXpm -lXext -lX11 -lxcb -lXau -lXdmcp -lm
    done
}

package() {
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/share/X11/app-defaults"
    cp "$srcdir"/xtapps/*/app-defaults/X* "$pkgdir/usr/share/X11/app-defaults/"
    for app in xeyes xclock xmessage; do
        cp "$srcdir/xtapps/$app/$app" "$pkgdir/usr/bin/"
        chmod 755 "$pkgdir/usr/bin/$app"
    done
}
