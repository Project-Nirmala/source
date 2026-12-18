pkgname=sbase
pkgver=0.1
pkgrel=1
pkgdesc="Portable Unix tools (sbase) built from source"
depends="devel"
source="https://github.com/michaelforney/sbase/archive/b30fb56804bfed69b45ef0e944d2e029e4d26258.tar.gz dist/sbase-nirmala-b30fb56.tar.gz"
sha256="053b27edf5e6864de31513446cbe46d9252ea74c4ffece41a54a121929c5506c 0fb63cdeeb33e4c0403c98f353bcdd82739ade4f22e46198858f1528045fdc88"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/sbase-b30fb56804bfed69b45ef0e944d2e029e4d26258"
    patch -p1 < "$srcdir/sbase-nirmala/sbase.patch"
    DEFS="-O2 -I. -D_DEFAULT_SOURCE"
    OBJS=
    SRCS=
    for f in libutil/*.c libutf/*.c; do
        o=$(echo ${f%.c} | tr / _).o
        SRCS="$SRCS $f:$o"
        OBJS="$OBJS $o"
    done
    pcc "$DEFS" $SRCS
    rm -f libsb.a
    ar rcs libsb.a $OBJS
    mkdir -p out
    TOOLS="basename cal cat chgrp chmod chown chroot cksum cmp cols comm cp cut date dd dirname du echo ed env expand expr false find flock fold grep head hostname join kill link ln logname ls md5sum mkdir mkfifo mknod mktemp mv nice nl nohup od paste pathchk printenv printf pwd readlink renice rev rm rmdir sed seq setsid sha1sum sha224sum sha256sum sha384sum sha512-224sum sha512-256sum sha512sum sleep sort split sponge strings sync tail tar tee test time touch tr true tsort tty uname unexpand uniq unlink uudecode uuencode wc which whoami xargs xinstall yes"
    SRCS=
    for t in $TOOLS; do
        SRCS="$SRCS $t.c:t_$t.o"
    done
    pcc "$DEFS" $SRCS
    for t in $TOOLS; do
        cc -o out/$t t_$t.o -L. -lsb
    done
}

package() {
    mkdir -p "$pkgdir/bin"
    for f in "$srcdir/sbase-b30fb56804bfed69b45ef0e944d2e029e4d26258"/out/*; do
        cp "$f" "$pkgdir/bin/${f##*/}"
        chmod 755 "$pkgdir/bin/${f##*/}"
    done
}
