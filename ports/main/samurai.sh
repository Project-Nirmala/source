pkgname=samurai
pkgver=1.2
pkgrel=1
pkgdesc="samurai, a ninja-compatible build tool, built from source"
depends="devel"
source="https://github.com/michaelforney/samurai/releases/download/1.2/samurai-1.2.tar.gz"
sha256="3b8cf51548dfc49b7efe035e191ff5e1963ebc4fe8f6064a5eefc5343eaf78a5"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/samurai-1.2"
    printf '#include <stdlib.h>\n#define reallocarray samu_reallocarray\n' > nirfix.h
    DEFS="-O2 -std=c99 -D_DEFAULT_SOURCE -include ./nirfix.h -I."
    OBJS=
    SRCS=
    for f in build deps env graph htab log parse samu scan tool tree util; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o samu $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/samurai-1.2/samu" "$pkgdir/bin/samu"
    chmod 755 "$pkgdir/bin/samu"
    ln -s samu "$pkgdir/bin/ninja"
}
