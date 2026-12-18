pkgname=bearssl
pkgver=0.6
pkgrel=1
pkgdesc="BearSSL TLS library (static) built from source"
depends="devel"
source="https://github.com/unkaktus/bearssl/archive/6a1dab03beac9a324fdaed36ffdeb5081ac64b9a.tar.gz dist/bearssl-nirmala-6a1dab0.tar.gz"
sha256="36b94932abd0acbd6100174afbd2ce9df89d92efc56767d9eae8ac5d770d5b8b 66121035351529e012d30b34b1e1dba13cb5a6901d98d221b35ac1927c6af0e5"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/bearssl-6a1dab03beac9a324fdaed36ffdeb5081ac64b9a"
    patch -s -p1 < "$srcdir/bearssl-nirmala/bearssl.patch"
    DEFS="-O2 -Iinc -Isrc -D_DEFAULT_SOURCE -DBR_USE_UNIX_TIME=1 -DBR_USE_URANDOM=1 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_RDRAND=0 -DBR_POWER8=0 -DBR_ARMEL_CORTEXM_GCC=0 -DBR_INT128=0 -DBR_LE_UNALIGNED=1"
    printf 'int main(void)\n{\n    volatile unsigned int q = 6;\n    return ((q | -q) >> 31) == 1 ? 0 : 1;\n}\n' > nirchk.c
    cc -o nirchk nirchk.c
    ./nirchk || { echo "bearssl: nircc miscompiles unsigned negation, apply nircc-unary-normalize.patch" >&2; exit 1; }
    mkdir -p obj
    OBJS=
    SRCS=
    for f in $(cat "$srcdir/bearssl-nirmala/srcs.txt"); do
        o=obj/$(basename $f .c).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$DEFS" $SRCS
    rm -f libbearssl.a
    echo "  AR libbearssl.a"
    ar rcs libbearssl.a $OBJS
}

package() {
    cd "$srcdir/bearssl-6a1dab03beac9a324fdaed36ffdeb5081ac64b9a"
    mkdir -p "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp libbearssl.a "$pkgdir/usr/lib/libbearssl.a"
    cp inc/*.h "$pkgdir/usr/include/"
}
