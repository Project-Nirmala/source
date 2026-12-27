pkgname=libxt
pkgver=1.2.1
pkgrel=2
pkgdesc="X11 Xt library"
depends="devel xorgproto libx11 libice libsm"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libxt/libxt_1.2.1.orig.tar.gz dist/libxt-generated-1.2.1.tar.gz"
sha256="6da1bfa9dd0ed87430a5ce95b129485086394df308998ebe34d98e378e3dfb33 38e2bb3c6bbd37ca27b89e3769d5b9cad82a27ff7326d11fbdf44d7fc7373c94"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/libXt-1.2.1"
    cp -R "$srcdir/xtgen/." .
    for f in src/Initialize.c src/Intrinsic.c; do
        sed "s/_XGetpw\(uid\|nam\)(\([^,]*\), *pwparams)/getpw\1(\2)/" $f > $f.new
        mv $f.new $f
    done
    printf '#define HAVE_CONFIG_H 1\n' > config.h
    SRCS=
    OBJS=
    for f in src/*.c; do
        o=${f##*/}
        o=${o%.c}.o
        case $o in sharedlib.o|amigax.o|simx.o) continue ;; esac
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc '-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DHAVE_CONFIG_H -I. -Iinclude -Iinclude/X11 -Isrc -DXNO_MTSAFE_API -DXNO_MTSAFE_PWDAPI -DXFILESEARCHPATHDEFAULT="/usr/share/X11/%L/%T/%N%C%S:/usr/share/X11/%T/%N%C%S:/usr/share/X11/%T/%N%S" -DERRORDB="/usr/share/X11/XtErrorDB"' $SRCS
    ar rcs libXt.a $OBJS
}

package() {
    cd "$srcdir/libXt-1.2.1"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11"
    cp libXt.a "$pkgdir/usr/lib/"
    cp include/X11/*.h "$pkgdir/usr/include/X11/"
    cat > "$pkgdir/usr/lib/pkgconfig/xt.pc" <<'EOT'
Name: xt
Description: X11 Xt library
Version: 1.2.1
Libs: -lXt
Cflags:
EOT
}
