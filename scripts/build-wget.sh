#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-wget}" && cd "${2:-/tmp/nirmala-wget}" && pwd)
REV=6a1dab03beac9a324fdaed36ffdeb5081ac64b9a
SUM=36b94932abd0acbd6100174afbd2ce9df89d92efc56767d9eae8ac5d770d5b8b
if [ ! -f "$OUT/bearssl/.pin-$REV" ]; then
    rm -rf "$OUT/bearssl"
    mkdir -p "$OUT/bearssl"
    curl -fsSL -o "$OUT/bearssl.tgz" "https://codeload.github.com/unkaktus/bearssl/tar.gz/$REV"
    echo "$SUM  $OUT/bearssl.tgz" | sha256sum -c - >/dev/null
    tar xzf "$OUT/bearssl.tgz" -C "$OUT/bearssl" --strip-components=1
    touch "$OUT/bearssl/.pin-$REV"
fi
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I$OUT/bearssl/inc -I$OUT/bearssl/src -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -DBR_USE_UNIX_TIME=1 -DBR_USE_URANDOM=1 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_RDRAND=0 -DBR_POWER8=0 -DBR_ARMEL_CORTEXM_GCC=0 -DBR_INT128=1 -DBR_LE_UNALIGNED=1 -w"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
rm -rf "$OUT/obj"
mkdir -p "$OUT/obj"
for n in $(grep '^OBJ' "$OUT/bearssl/Makefile" | grep -o 'BUILD)/[A-Za-z0-9_]*\.o' | sed 's|BUILD)/||; s|\.o$||' | sort -u); do
    find "$OUT/bearssl/src" -name "$n.c"
done | xargs -P "$(nproc)" -I{} bash -c 'gcc '"$CF"' -c {} -o '"$OUT"'/obj/$(basename {} .c).o'
rm -f "$OUT/libbearssl.a"
ar rcs "$OUT/libbearssl.a" "$OUT"/obj/*.o
gcc $CF -I"$SRC/bin/wget" -c "$SRC/bin/wget/wget.c" -o "$OUT/wget.o"
ld $LDF -o "$OUT/wget" "$CRT0" "$OUT/wget.o" "$OUT/libbearssl.a" "$LIBC_A"
