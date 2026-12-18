pkgname=dash
pkgver=0.5.12
pkgrel=1
pkgdesc="The dash shell built from source"
depends="devel"
source="http://archive.ubuntu.com/ubuntu/pool/main/d/dash/dash_0.5.12.orig.tar.gz dist/dash-nirmala-0.5.12.tar.gz"
sha256="6a474ac46e8b0b32916c4c60df694c82058d3297d8b385b74508030ca4a8f28a 2582e8fbd37b063f621b1e1aedd7f10cf6638a8569f8c9ae57ab7d7fa08db49d"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/dash-0.5.12"
    patch -p1 < "$srcdir/dash-nirmala/pwd-prompt.patch"
    patch -p1 < "$srcdir/dash-nirmala/nircc.patch"
    cp "$srcdir/dash-nirmala/config.h" config.h
    cd src
    DEFS="-DHAVE_CONFIG_H -I.. -I. -Ibltin -Dstat64=stat -Dlstat64=lstat -Dfstat64=fstat -Dopen64=open -Dreaddir64=readdir -Ddirent64=dirent -DJOBS=0 -DSMALL -DSHELL -include ../config.h -include sys/wait.h -include string.h"
    CFILES="alias.c arith_yacc.c arith_yylex.c cd.c error.c eval.c exec.c expand.c histedit.c input.c jobs.c mail.c main.c memalloc.c miscbltin.c mystring.c options.c parser.c redir.c show.c trap.c output.c bltin/printf.c system.c bltin/test.c bltin/times.c var.c"
    dash mktokens
    cp builtins.def.in builtins_def_in.c
    cc -E -DJOBS=0 -DSMALL builtins_def_in.c | sed -e '/^#/d' -e '/^$/d' > builtins.def
    dash mkbuiltins builtins.def
    for t in mkinit mknodes mksyntax mksignames; do
        cc $DEFS -o $t $t.c
    done
    ./mknodes nodetypes nodes.c.pat
    ./mksyntax
    ./mksignames
    ./mkinit $CFILES
    OBJS=
    SRCS=
    for f in $CFILES builtins.c init.c nodes.c signames.c syntax.c; do
        o=$(echo $f | tr / _)
        o=${o%.c}.o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$DEFS" $SRCS
    cc -o dash $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/dash-0.5.12/src/dash" "$pkgdir/bin/dash"
    chmod 755 "$pkgdir/bin/dash"
}
