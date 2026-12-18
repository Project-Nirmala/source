pkgname=expat
pkgver=2.6.4
pkgrel=1
pkgdesc="Expat XML parser (static) and xmlwf built from source"
depends="devel"
source="https://github.com/libexpat/libexpat/releases/download/R_2_6_4/expat-2.6.4.tar.gz"
sha256="fd03b7172b3bd7427a3e7a812063f74754f24542429b634e0db6511b53fb2278"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/expat-2.6.4"
    printf '#define BYTEORDER 1234\n#define HAVE_MEMMOVE 1\n#define HAVE_FCNTL_H 1\n#define HAVE_UNISTD_H 1\n#define HAVE_SYS_STAT_H 1\n#define XML_CONTEXT_BYTES 1024\n#define XML_DTD 1\n#define XML_GE 1\n#define XML_NS 1\n#define XML_DEV_URANDOM 1\n#define PACKAGE_NAME "expat"\n#define PACKAGE_VERSION "2.6.4"\n' > lib/expat_config.h
    DEFS="-O2 -D_DEFAULT_SOURCE -DHAVE_EXPAT_CONFIG_H -DXML_STATIC -Ilib -Ixmlwf"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in xmlparse xmlrole xmltok; do
        SRCS="$SRCS lib/$f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    rm -f libexpat.a
    ar rcs libexpat.a $OBJS
    PO=
    SRCS=
    for f in xmlwf xmlfile codepage unixfilemap xmlmime; do
        SRCS="$SRCS xmlwf/$f.c:obj/w_$f.o"
        PO="$PO obj/w_$f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o xmlwf.bin $PO libexpat.a
}

package() {
    cd "$srcdir/expat-2.6.4"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp xmlwf.bin "$pkgdir/bin/xmlwf"
    chmod 755 "$pkgdir/bin/xmlwf"
    cp libexpat.a "$pkgdir/usr/lib/libexpat.a"
    cp lib/expat.h lib/expat_external.h "$pkgdir/usr/include/"
}
