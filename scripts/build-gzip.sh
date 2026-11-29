#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-gzip}" && cd "${2:-/tmp/nirmala-gzip}" && pwd)
VER=1.3.1
SUM=17e88863f3600672ab49182f217281b6fc4d3c762bde361935e436a95214d05c
if [ ! -f "$OUT/zlib/.pin-$VER" ]; then
    rm -rf "$OUT/zlib"
    mkdir -p "$OUT/zlib"
    curl -fsSL -o "$OUT/zlib.tgz" "https://codeload.github.com/madler/zlib/tar.gz/refs/tags/v$VER"
    echo "$SUM  $OUT/zlib.tgz" | sha256sum -c - >/dev/null
    tar xzf "$OUT/zlib.tgz" -C "$OUT/zlib" --strip-components=1
    touch "$OUT/zlib/.pin-$VER"
fi
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I$OUT/zlib -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -DZ_HAVE_UNISTD_H -DHAVE_VSNPRINTF -w"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
rm -rf "$OUT/obj"
mkdir -p "$OUT/obj"
for f in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
    gcc $CF -c "$OUT/zlib/$f.c" -o "$OUT/obj/z_$f.o"
done
rm -f "$OUT/libz.a"
ar rcs "$OUT/libz.a" "$OUT"/obj/z_*.o
gcc $CF -c "$SRC/bin/gzip/gzip.c" -o "$OUT/obj/gzip.o"
ld $LDF -o "$OUT/gzip" "$CRT0" "$OUT/obj/gzip.o" "$OUT/libz.a" "$LIBC_A"
