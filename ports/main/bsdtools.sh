pkgname=bsdtools
pkgver=7.6
pkgrel=1
pkgdesc="OpenBSD diff and patch built from source"
depends="devel"
source="dist/bsdtools-nirmala-786cd09.tar.gz"
sha256="2037d0a87e6d8b5f85788db09ae1f855ba1563bfe4c776b272286aa84b097e14"

build() {
    cd "$srcdir/bsdtools-nirmala"
    DEFS="-O2 -D_DEFAULT_SOURCE -I$PWD/compat -include $PWD/compat/bsd.h"
    OBJS=
    for f in patch inp pch util backupfile mkpath ed; do
        cc $DEFS -Ipatch -c patch/$f.c -o p_$f.o
        OBJS="$OBJS p_$f.o"
    done
    cc -o patch.bin $OBJS
    OBJS=
    for f in diff diffdir diffreg xmalloc; do
        cc $DEFS -Idiff -c diff/$f.c -o d_$f.o
        OBJS="$OBJS d_$f.o"
    done
    cc -o diff.bin $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/bsdtools-nirmala/patch.bin" "$pkgdir/bin/patch"
    cp "$srcdir/bsdtools-nirmala/diff.bin" "$pkgdir/bin/diff"
    chmod 755 "$pkgdir/bin/patch" "$pkgdir/bin/diff"
}
