pkgname=yacc
pkgver=6.6
pkgrel=1
pkgdesc="OpenBSD yacc (oyacc) built from source"
depends="devel"
source="https://github.com/ibara/yacc/archive/refs/tags/oyacc-6.6.tar.gz"
sha256="0e5aac29c393ee451da7cbcd8448017b86c0bacd19e5094efdc8ea65eb9f859d"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/yacc-oyacc-6.6"
    printf '#define HAVE_ASPRINTF 1\n#define HAVE_REALLOCARRAY 1\n#define HAVE_STRLCPY 1\n' > config.h
    printf 'char *__progname;\n' > progname.c
    DEFS="-O2 -D_DEFAULT_SOURCE -D__dead= -D__unused= -I."
    OBJS=
    SRCS=
    for f in closure error lalr lr0 main mkpar output portable reader skeleton symtab verbose warshall progname; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o yacc $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/yacc-oyacc-6.6/yacc" "$pkgdir/bin/yacc"
    chmod 755 "$pkgdir/bin/yacc"
}
