pkgname=libcurl
pkgver=8.11.1
pkgrel=1
pkgdesc="libcurl (http, https, file) with LibreSSL, library and headers built from source"
depends="devel libressl"
source="https://github.com/curl/curl/releases/download/curl-8_11_1/curl-8.11.1.tar.gz dist/curl-nirmala-8.11.1.tar.gz"
sha256="a889ac9dbba3644271bd9d1302b5c22a088893719b72be3487bc3d401e5c4e80 49c966b0c7bc41fa8fa63ab33641c400ae934739ce7e9d85c554b5348c79dc9f"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/curl-8.11.1"
    B="$srcdir/curl-nirmala"
    patch -p1 < "$B/curl.patch"
    sed 's/define USE_BEARSSL 1/define USE_OPENSSL 1/' "$B/curl_config.h" > lib/curl_config.h
    sed 's|^lib/vtls/bearssl.c$|lib/vtls/openssl.c|; s|^lib/vtls/cipher_suite.c$|lib/vtls/hostcheck.c\
lib/vtls/keylog.c|' "$B/lib.txt" > lib.txt
    echo lib/curl_memrchr.c >> lib.txt
    CF="-O2 -Iinclude -Ilib -Isrc -I$B/shim -D_DEFAULT_SOURCE -include sys/types.h -include sys/select.h -include sys/socket.h -include fcntl.h -include unistd.h -DHAVE_CONFIG_H -DCURL_STATICLIB"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in $(cat lib.txt); do
        o=obj/$(echo ${f%.c} | tr / _).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$CF -DBUILDING_LIBCURL" $SRCS
    rm -f libcurl.a
    ar rcs libcurl.a $OBJS
}

package() {
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include/curl"
    cp "$srcdir/curl-8.11.1/libcurl.a" "$pkgdir/usr/lib/"
    cp "$srcdir"/curl-8.11.1/include/curl/*.h "$pkgdir/usr/include/curl/"
}
