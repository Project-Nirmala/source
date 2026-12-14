#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-dyn}" && cd "${2:-/tmp/nirmala-dyn}" && pwd)
AUTOCONF=$3
CRT0=$4
PF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fPIC -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -w -m64 -nostdinc -I$(gcc -print-file-name=include) -I$SRC/include -I$SRC/lib/libc/include -idirafter $SRC/sys/include -include $AUTOCONF"
LF="-m elf_x86_64 -z max-page-size=0x1000 -z noexecstack -z norelro --hash-style=sysv"
rm -rf "$OUT/obj"
mkdir -p "$OUT/obj"
for f in "$SRC"/lib/libc/*.c "$SRC"/lib/libc/[!c]*.S "$SRC"/lib/libdisk/*.c; do
    echo "$f"
done | xargs -P "$(nproc)" -I{} bash -c 'gcc '"$PF"' -c {} -o '"$OUT"'/obj/$(basename $(dirname {}))_$(basename {} .c).o'
ld $LF -shared -soname libc.so -o "$OUT/libc.so" "$OUT"/obj/*.o
gcc $PF -fvisibility=hidden -c "$SRC/lib/ld/ld.c" -o "$OUT/ld.o"
ld $LF -shared -Bsymbolic -e _start -o "$OUT/ld-nirmala.so.1" "$OUT/ld.o"
gcc $PF -c "$SRC/tests/dyn/libdyn.c" -o "$OUT/libdyn.o"
ld $LF -shared -soname libdyn.so -o "$OUT/libdyn.so" "$OUT/libdyn.o"
gcc -std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -w -m64 -nostdinc -I$(gcc -print-file-name=include) -I$SRC/include -I$SRC/lib/libc/include -idirafter $SRC/sys/include -include $AUTOCONF -c "$SRC/tests/dyn/dyntest.c" -o "$OUT/dyntest.o"
ld $LF -nostdlib -dynamic-linker /lib/ld-nirmala.so.1 -z max-page-size=0x1000 -o "$OUT/dyntest" "$CRT0" "$OUT/dyntest.o" -L"$OUT" -ldyn -lc 2>&1 || true
