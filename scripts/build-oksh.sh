#!/bin/sh
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-oksh}" && cd "${2:-/tmp/nirmala-oksh}" && pwd)
VER=7.8
SUM=3b30d5a1183b829590cc020d8ab87f22d288e98dc3fdf12feb7159536beaa950
mkdir -p "$OUT/obj" "$OUT/libc"
cd "$OUT"
[ -d oksh-$VER ] || {
    cp "$SRC/vendor/oksh-7.8.tar.gz" oksh.tgz
    echo "$SUM  oksh.tgz" | sha256sum -c - >/dev/null
    tar xzf oksh.tgz
}
cd oksh-$VER
[ -f .nirmala-patched ] || {
    sed 's/defined(HAVE_SIGLIST) && !defined(__linux__)/0/' trap.c > trap.c.new
    mv trap.c.new trap.c
    cat > pconfig.h <<'EOT'
#ifndef __dead
#define __dead __attribute__((__noreturn__))
#endif
#define NO_CURSES
#define HAVE_ASPRINTF
#define HAVE_REALLOCARRAY
#define HAVE_SETRESGID
#define HAVE_SETRESUID
#define HAVE_ST_MTIM
#define HAVE_STRLCAT
#define HAVE_STRLCPY
#define HAVE_STRTONUM
EOT
    touch .nirmala-patched
}
CF="-std=gnu99 -O1 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -m64 -nostdinc -I $(gcc -print-file-name=include) -I$SRC/include -I$SRC/lib/libc/include -idirafter $SRC/sys/include"
if [ -z "$LIBC_A" ]; then
    for f in $SRC/lib/libc/*.c; do gcc $CF -c $f -o "$OUT/libc/$(basename $f .c).o"; done
    for f in $SRC/lib/libc/*.S; do
        [ $f = $SRC/lib/libc/crt0.S ] || gcc $CF -c $f -o "$OUT/libc/$(basename $f .S)_s.o"
    done
    gcc $CF -c $SRC/lib/libc/crt0.S -o "$OUT/crt0.o"
    rm -f "$OUT/libc.a"
    ar rcs "$OUT/libc.a" "$OUT"/libc/*.o
    LIBC_A=$OUT/libc.a
    CRT0=$OUT/crt0.o
fi
OF="-D_DEFAULT_SOURCE -DEMACS -DVI -I."
rm -f "$OUT"/obj/*.o
for f in alloc c_ksh c_sh c_test c_ulimit edit emacs eval exec expr history io issetugid \
    jobs lex mail main misc path shf signame syn table trap tree tty unvis var version vi vis; do
    gcc $CF $OF -c $f.c -o "$OUT/obj/$f.o"
done
ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T $SRC/lib/libc/user.ld "$CRT0" "$OUT"/obj/*.o "$LIBC_A" -o "$OUT/oksh"
echo "$OUT/oksh"
