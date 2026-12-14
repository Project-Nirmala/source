pkgname=yacc
pkgver=6.6
pkgrel=1
pkgdesc="OpenBSD yacc (oyacc) built from source"
depends="devel"
source="https://github.com/ibara/yacc/archive/refs/tags/oyacc-6.6.tar.gz"
sha256="0e5aac29c393ee451da7cbcd8448017b86c0bacd19e5094efdc8ea65eb9f859d"

build() {
    cd "$srcdir/yacc-oyacc-6.6"
    printf '#define HAVE_ASPRINTF 1\n#define HAVE_REALLOCARRAY 1\n#define HAVE_STRLCPY 1\n' > config.h
    printf 'char *__progname;\n' > progname.c
    DEFS="-O2 -D_DEFAULT_SOURCE -D__dead= -D__unused= -I."
    OBJS=
    for f in closure error lalr lr0 main mkpar output portable reader skeleton symtab verbose warshall progname; do
        cc $DEFS -c $f.c -o $f.o
        OBJS="$OBJS $f.o"
    done
    cc -o yacc $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/yacc-oyacc-6.6/yacc" "$pkgdir/bin/yacc"
    chmod 755 "$pkgdir/bin/yacc"
}
