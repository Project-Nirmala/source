pkgname=jwm
pkgver=2.4.6
pkgrel=1
pkgdesc="Joe's Window Manager using X core fonts"
depends="devel xorgproto libx11 libxcb libxau libxdmcp libxext libxinerama st xorg-server"
source="dist/jwm-nirmala-2.4.6.tar.gz"
sha256="4cb25da3d5d49457603aa4de13de6493ee1a458616740db126fb6a31638e627a"

build() {
    cd "$srcdir/jwm"
    for h in ALLOCA_H CTYPE_H LOCALE_H SETLOCALE PUTENV UNSETENV SIGNAL_H STDARG_H STDINT_H STDIO_H STDLIB_H STRING_H SYS_SELECT_H SYS_STAT_H SYS_TIME_H SYS_TYPES_H SYS_WAIT_H TIME_H UNISTD_H X11_CURSORFONT_H X11_KEYSYM_H X11_XATOM_H X11_XLIB_H X11_XPROTO_H X11_XRESOURCE_H X11_XUTIL_H; do
        echo "#define HAVE_$h 1"
    done > config.h
    cat >> config.h <<'EOT'
#define PACKAGE "jwm"
#define PACKAGE_NAME "jwm"
#define PACKAGE_VERSION "2.4.6"
#define VERSION "2.4.6"
#define SYSTEM_CONFIG "/etc/system.jwmrc"
#define USE_SHAPE 1
#define USE_XINERAMA 1
#define USE_XBM 1
EOT
    sed "/^ *tzset();$/d" timing.c > timing.c.new
    mv timing.c.new timing.c
    for f in *.[ch]; do
        sed 's|"\.\./config\.h"|"config.h"|' "$f" > "$f.new"
        mv "$f.new" "$f"
    done
    OBJS=
    for f in *.c; do
        echo "  CC $f"
        cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L -I. -c "$f" -o "${f%.c}.o"
        OBJS="$OBJS ${f%.c}.o"
    done
    cc -o jwm $OBJS -lXinerama -lXext -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/jwm"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/etc"
    cp jwm "$pkgdir/usr/bin/jwm"
    chmod 755 "$pkgdir/usr/bin/jwm"
    cp system.jwmrc "$pkgdir/etc/system.jwmrc"
}
