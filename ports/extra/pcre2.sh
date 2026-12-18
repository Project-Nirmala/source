pkgname=pcre2
pkgver=10.44
pkgrel=1
pkgdesc="PCRE2 library (static, 8-bit) and pcre2grep built from source"
depends="devel"
source="https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.44/pcre2-10.44.tar.gz"
sha256="86b9cb0aa3bcb7994faa88018292bc704cdbb708e785f7c74352ff6ea7d3175b"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/pcre2-10.44/src"
    cp config.h.generic config.h
    cp pcre2.h.generic pcre2.h
    cp pcre2_chartables.c.dist pcre2_chartables.c
    DEFS="-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -DPCRE2_CODE_UNIT_WIDTH=8 -DPCRE2_STATIC -DHAVE_STRERROR=1 -DHAVE_MEMMOVE=1 -DHAVE_UNISTD_H=1 -DHAVE_SYS_STAT_H=1 -DHAVE_SYS_TYPES_H=1 -I."
    mkdir -p ../obj
    OBJS=
    SRCS=
    for f in auto_possess chartables chkdint compile config context convert dfa_match error extuni find_bracket maketables match match_data newline pattern_info script_run serialize string_utils study substitute substring tables ucd valid_utf xclass; do
        if [ -f pcre2_$f.c ]; then
            SRCS="$SRCS pcre2_$f.c:../obj/$f.o"
            OBJS="$OBJS ../obj/$f.o"
        fi
    done
    pcc "$DEFS" $SRCS
    rm -f ../libpcre2-8.a
    ar rcs ../libpcre2-8.a $OBJS
    cc $DEFS -c pcre2grep.c -o ../obj/pcre2grep.o
    cc -o ../pcre2grep ../obj/pcre2grep.o ../libpcre2-8.a
}

package() {
    cd "$srcdir/pcre2-10.44"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp pcre2grep "$pkgdir/bin/pcre2grep"
    chmod 755 "$pkgdir/bin/pcre2grep"
    cp libpcre2-8.a "$pkgdir/usr/lib/libpcre2-8.a"
    cp src/pcre2.h "$pkgdir/usr/include/pcre2.h"
}
