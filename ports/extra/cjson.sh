pkgname=cjson
pkgver=1.7.18
pkgrel=1
pkgdesc="cJSON library (static) built from source"
depends="devel"
source="https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.18.tar.gz"
sha256="3aa806844a03442c00769b83e99970be70fbef03735ff898f4811dd03b9f5ee5"

build() {
    cd "$srcdir/cJSON-1.7.18"
    DEFS="-O2 -D_DEFAULT_SOURCE -I."
    rm -f libcjson.a
    cc $DEFS -c cJSON.c -o cJSON.o
    cc $DEFS -c cJSON_Utils.c -o cJSON_Utils.o
    ar rcs libcjson.a cJSON.o cJSON_Utils.o
}

package() {
    cd "$srcdir/cJSON-1.7.18"
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp libcjson.a "$pkgdir/usr/lib/libcjson.a"
    cp cJSON.h cJSON_Utils.h "$pkgdir/usr/include/"
}
