pkgname=cjson
pkgver=1.7.18
pkgrel=1
pkgdesc="cJSON library (static) built from source"
depends="devel"
source="https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.18.tar.gz"
sha256="3aa806844a03442c00769b83e99970be70fbef03735ff898f4811dd03b9f5ee5"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/cJSON-1.7.18"
    DEFS="-O2 -D_DEFAULT_SOURCE -I."
    rm -f libcjson.a
    pcc "$DEFS" cJSON.c:cJSON.o cJSON_Utils.c:cJSON_Utils.o
    ar rcs libcjson.a cJSON.o cJSON_Utils.o
}

package() {
    cd "$srcdir/cJSON-1.7.18"
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp libcjson.a "$pkgdir/usr/lib/libcjson.a"
    cp cJSON.h cJSON_Utils.h "$pkgdir/usr/include/"
}
