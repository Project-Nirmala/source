pkgname=st
pkgver=0.9.2
pkgrel=3
pkgdesc="st simple terminal using X core fonts"
depends="devel libx11 libxcb libxau libxdmcp"
source="dist/st-nirmala-0.9.2.tar.gz"
sha256="889af14b3b0576992c3df90b2aba0e582350e002b62040c02e0b7c0f2d614ac2"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/st"
    cp config.def.h config.h
    SRCS=
    for f in st x; do
        SRCS="$SRCS $f.c:$f.o"
    done
    pcc "-O2 -D_XOPEN_SOURCE=600 -DVERSION=\"0.9.2\"" $SRCS
    cc -o st st.o x.o -lX11 -lxcb -lXau -lXdmcp
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/st/st" "$pkgdir/bin/st"
    chmod 755 "$pkgdir/bin/st"
}
