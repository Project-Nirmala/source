#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-awk}" && cd "${2:-/tmp/nirmala-awk}" && pwd)
PIN=72e9b56caddb4a6f8d1405315a5183c26b8650a4
SUM=b59f2ec3f40e7446d2ca3793c829800834faf95d929eafb623c5331238eb8c9e
if [ ! -f "$OUT/src/.pin-$PIN" ]; then
    rm -rf "$OUT/src"
    mkdir -p "$OUT/src"
    curl -fsSL -o "$OUT/awk.tgz" "https://codeload.github.com/onetrueawk/awk/tar.gz/$PIN"
    echo "$SUM  $OUT/awk.tgz" | sha256sum -c - >/dev/null
    tar xzf "$OUT/awk.tgz" -C "$OUT/src" --strip-components=1
    touch "$OUT/src/.pin-$PIN"
fi
cd "$OUT/src"
if [ ! -f awkgram.tab.c ]; then
    if command -v bison >/dev/null; then
        bison -y -d -b awkgram awkgram.y 2>/dev/null
    else
        yacc -d -b awkgram awkgram.y 2>/dev/null
    fi
fi
if [ ! -f proctab.c ]; then
    gcc -O1 -w maketab.c -o maketab
    ./maketab awkgram.tab.h > proctab.c
fi
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I. -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -w"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
rm -rf "$OUT/obj"
mkdir -p "$OUT/obj"
for f in awkgram.tab b lex lib main parse proctab run tran math; do
    gcc $CF -c $f.c -o "$OUT/obj/$f.o"
done
ld $LDF -o "$OUT/awk" "$CRT0" "$OUT"/obj/*.o "$LIBC_A"
