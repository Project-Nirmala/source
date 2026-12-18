pkgname=pkgconf
pkgver=2.3.0
pkgrel=1
pkgdesc="pkgconf (lite) pkg-config implementation built from source"
depends="devel"
source="https://github.com/pkgconf/pkgconf/archive/refs/tags/pkgconf-2.3.0.tar.gz"
sha256="0ee103cd390c3ee0e77a7a1c71dcb79a50a426fa2a648f6d07f2678c23adc5e3"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/pkgconf-pkgconf-2.3.0"
    printf '#define PACKAGE_NAME "pkgconf"\n#define PACKAGE_BUGREPORT "https://github.com/pkgconf/pkgconf/issues"\n#define PACKAGE_VERSION "2.3.0"\n#define PACKAGE PACKAGE_NAME " " PACKAGE_VERSION\n#define HAVE_STRLCPY 1\n#define HAVE_STRLCAT 1\n#define HAVE_STRNDUP 1\n#define HAVE_DECL_STRLCPY 1\n#define HAVE_DECL_STRLCAT 1\n#define HAVE_DECL_STRNDUP 1\n' > libpkgconf/config.h
    DEFS="-O2 -D_DEFAULT_SOURCE -DPKGCONF_LITE -I. -Ilibpkgconf -Icli -DSYSTEM_LIBDIR=\"/usr/lib\" -DSYSTEM_INCLUDEDIR=\"/usr/include\" -DPKG_DEFAULT_PATH=\"/usr/lib/pkgconfig:/usr/share/pkgconfig\""
    mkdir -p obj
    OBJS=
    SRCS=
    for f in argvsplit audit bsdstubs cache client dependency fileio fragment parser path personality pkg queue tuple; do
        SRCS="$SRCS libpkgconf/$f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    cc $DEFS -c cli/getopt_long.c -o obj/getopt_long.o
    cc $DEFS -c cli/main.c -o obj/main.o
    cc -o pkgconf $OBJS obj/getopt_long.o obj/main.o
}

package() {
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/share/pkgconfig"
    cp "$srcdir/pkgconf-pkgconf-2.3.0/pkgconf" "$pkgdir/bin/pkgconf"
    chmod 755 "$pkgdir/bin/pkgconf"
    ln -s pkgconf "$pkgdir/bin/pkg-config"
    : > "$pkgdir/usr/lib/pkgconfig/.keep"
    : > "$pkgdir/usr/share/pkgconfig/.keep"
}
