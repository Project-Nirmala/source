pkgname=lz4
pkgver=1.10.0
pkgrel=1
pkgdesc="lz4 compressor and liblz4 (static) built from source"
depends="devel"
source="https://github.com/lz4/lz4/releases/download/v1.10.0/lz4-1.10.0.tar.gz"
sha256="537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/lz4-1.10.0"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -Ilib -Iprograms"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in lz4 lz4hc lz4frame xxhash; do
        SRCS="$SRCS lib/$f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    rm -f liblz4.a
    ar rcs liblz4.a $OBJS
    PO=
    SRCS=
    for f in lz4cli lz4io bench util timefn lorem threadpool; do
        SRCS="$SRCS programs/$f.c:obj/p_$f.o"
        PO="$PO obj/p_$f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o lz4 $PO liblz4.a
}

package() {
    cd "$srcdir/lz4-1.10.0"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp lz4 "$pkgdir/bin/lz4"
    chmod 755 "$pkgdir/bin/lz4"
    ln -s lz4 "$pkgdir/bin/unlz4"
    ln -s lz4 "$pkgdir/bin/lz4cat"
    cp liblz4.a "$pkgdir/usr/lib/liblz4.a"
    cp lib/lz4.h lib/lz4hc.h lib/lz4frame.h "$pkgdir/usr/include/"
}
