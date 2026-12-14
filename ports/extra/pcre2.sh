pkgname=pcre2
pkgver=10.44
pkgrel=1
pkgdesc="PCRE2 library (static, 8-bit) and pcre2grep built from source"
depends="devel"
source="https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.44/pcre2-10.44.tar.gz"
sha256="86b9cb0aa3bcb7994faa88018292bc704cdbb708e785f7c74352ff6ea7d3175b"

build() {
    cd "$srcdir/pcre2-10.44/src"
    cp config.h.generic config.h
    cp pcre2.h.generic pcre2.h
    cp pcre2_chartables.c.dist pcre2_chartables.c
    DEFS="-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -DPCRE2_CODE_UNIT_WIDTH=8 -DPCRE2_STATIC -DHAVE_STRERROR=1 -DHAVE_MEMMOVE=1 -DHAVE_UNISTD_H=1 -DHAVE_SYS_STAT_H=1 -DHAVE_SYS_TYPES_H=1 -I."
    mkdir -p ../obj
    OBJS=
    for f in auto_possess chartables chkdint compile config context convert dfa_match error extuni find_bracket maketables match match_data newline pattern_info script_run serialize string_utils study substitute substring tables ucd valid_utf xclass; do
        if [ -f pcre2_$f.c ]; then
            cc $DEFS -c pcre2_$f.c -o ../obj/$f.o
            OBJS="$OBJS ../obj/$f.o"
        fi
    done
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
