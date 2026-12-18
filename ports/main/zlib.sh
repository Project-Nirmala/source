pkgname=zlib
pkgver=1.3.1
pkgrel=1
pkgdesc="zlib compression library (static) built from source"
depends="devel"
source="https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz"
sha256="9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/zlib-1.3.1"
    DEFS="-O2 -I. -DZ_HAVE_UNISTD_H -DZ_HAVE_STDARG_H -DHAVE_VSNPRINTF"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in adler32 crc32 deflate infback inffast inflate inftrees trees zutil compress uncompr gzclose gzlib gzread gzwrite; do
        SRCS="$SRCS $f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    rm -f libz.a
    ar rcs libz.a $OBJS
}

package() {
    cd "$srcdir/zlib-1.3.1"
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp libz.a "$pkgdir/usr/lib/libz.a"
    cp zlib.h zconf.h "$pkgdir/usr/include/"
}
