#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-bsdtools}" && cd "${2:-/tmp/nirmala-bsdtools}" && pwd)
PIN=786cd09ae420fe0a4cd57ec68ec535bd39ca0540
BASE=https://raw.githubusercontent.com/openbsd/src/$PIN/usr.bin
PATCH_FILES="patch.c inp.c pch.c util.c backupfile.c mkpath.c ed.c common.h inp.h pch.h util.h backupfile.h ed.h"
DIFF_FILES="diff.c diffdir.c diffreg.c diff.h xmalloc.c xmalloc.h"
mkdir -p "$OUT/patch" "$OUT/diff" "$OUT/obj"
if [ ! -f "$OUT/.fetched-$PIN" ]; then
    for f in $PATCH_FILES; do curl -fsSL -o "$OUT/patch/$f" "$BASE/patch/$f"; done
    for f in $DIFF_FILES; do curl -fsSL -o "$OUT/diff/$f" "$BASE/diff/$f"; done
    sed -i 's/dp->d_namlen/strlen(dp->d_name)/g; s/->d_namlen/_NIR_NAMLEN/g' "$OUT/patch/backupfile.c"
    touch "$OUT/.fetched-$PIN"
fi
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -include $SRC/scripts/bsd-compat/bsd.h -w"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
rm -f "$OUT"/obj/*.o
for f in patch.c inp.c pch.c util.c backupfile.c mkpath.c ed.c; do gcc $CF -I"$OUT/patch" -c "$OUT/patch/$f" -o "$OUT/obj/p_${f%.c}.o"; done
ld $LDF -o "$OUT/patch.bin" "$CRT0" "$OUT"/obj/p_*.o "$LIBC_A"
for f in diff.c diffdir.c diffreg.c xmalloc.c; do gcc $CF -I"$OUT/diff" -c "$OUT/diff/$f" -o "$OUT/obj/d_${f%.c}.o"; done
ld $LDF -o "$OUT/diff.bin" "$CRT0" "$OUT"/obj/d_*.o "$LIBC_A"
