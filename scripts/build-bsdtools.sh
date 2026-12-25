#!/bin/sh
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-bsdtools}" && cd "${2:-/tmp/nirmala-bsdtools}" && pwd)
PIN=ced1431
SUM=072925f4c744d4cc1d6c7679741f9c21ea7ffaee6fca98e6f5e38912f4cf7e15
rm -rf "$OUT/src" "$OUT/obj" "$OUT/bin"
mkdir -p "$OUT/src" "$OUT/obj" "$OUT/bin"
echo "$SUM  $SRC/vendor/openbsd-tools-$PIN.tar.gz" | sha256sum -c - >/dev/null
tar xzf "$SRC/vendor/openbsd-tools-$PIN.tar.gz" -C "$OUT/src"
(cd "$OUT/src" && patch -s -p1 < "$SRC/scripts/bsdtools.patch")
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I$SRC/scripts/bsd-compat -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -DNOZ -include $SRC/scripts/bsd-compat/bsd.h -w"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
export SRC OUT CF LDF CRT0 LIBC_A
cat > "$OUT/one.sh" <<'EOT'
set -e
dir=$1
name=$2
shift 2
obj=$OUT/obj/$name
mkdir -p "$obj"
for y in "$OUT/src/$dir"/*.y; do
    [ -f "$y" ] || continue
    yacc -o "$obj/$(basename "$y" .y)_y.c" "$y"
done
for c in "$OUT/src/$dir"/*.c "$obj"/*.c; do
    [ -f "$c" ] || continue
    gcc $CF -I"$OUT/src/$dir" -c "$c" -o "$obj/$(basename "$c" .c).o"
done
ld $LDF -o "$OUT/bin/$name" "$CRT0" "$obj"/*.o "$LIBC_A"
for a in "$@"; do cp "$OUT/bin/$name" "$OUT/bin/$a"; done
EOT
xargs -P "$(nproc)" -L 1 sh "$OUT/one.sh" < "$SRC/scripts/bsdtools.list"
