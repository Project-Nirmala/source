pkgname=curl
pkgver=8.11.1
pkgrel=1
pkgdesc="curl (http, https, file) with BearSSL built from source"
depends="devel bearssl"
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
    cp "$B/curl_config.h" lib/curl_config.h
    CF="-O2 -Iinclude -Ilib -Isrc -I$B/shim -D_DEFAULT_SOURCE -include sys/types.h -include sys/select.h -include sys/socket.h -include fcntl.h -include unistd.h -DHAVE_CONFIG_H -DCURL_STATICLIB"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in $(cat "$B/lib.txt"); do
        o=obj/$(echo ${f%.c} | tr / _).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$CF -DBUILDING_LIBCURL" $SRCS
    SRCS=
    for f in $(cat "$B/tool.txt"); do
        o=obj/$(echo ${f%.c} | tr / _).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$CF" $SRCS
    SRCS=
    for f in $(cat "$B/x.txt"); do
        o=obj/x_$(basename $f .c).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$CF" $SRCS
    cc -O2 -c "$B/compat.c" -o obj/compat.o
    cc -o curl $OBJS obj/compat.o --allow-multiple-definition -lbearssl
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/curl-8.11.1/curl" "$pkgdir/bin/curl"
    chmod 755 "$pkgdir/bin/curl"
}
