pkgname=lua
pkgver=5.4.7
pkgrel=1
pkgdesc="The Lua language and liblua (static) built from source"
depends="devel"
source="https://github.com/lua/lua/archive/refs/tags/v5.4.7.tar.gz"
sha256="5c39111b3fc4c1c9e56671008955a1730f54a15b95e1f1bd0752b868b929d8e3"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/lua-5.4.7"
    DEFS="-O2 -D_DEFAULT_SOURCE -DLUA_USE_POSIX -I."
    OBJS=
    SRCS=
    for f in lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib lcorolib ldblib liolib lmathlib loadlib loslib lstrlib ltablib lutf8lib linit; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    rm -f liblua.a
    ar rcs liblua.a $OBJS
    cc $DEFS -c lua.c -o lua.o
    cc -o lua lua.o liblua.a
}

package() {
    cd "$srcdir/lua-5.4.7"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp lua "$pkgdir/bin/lua"
    chmod 755 "$pkgdir/bin/lua"
    cp liblua.a "$pkgdir/usr/lib/liblua.a"
    cp lua.h luaconf.h lualib.h lauxlib.h "$pkgdir/usr/include/"
}
