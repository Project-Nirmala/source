#!/bin/sh
cd /home/claude/xo
N=/home/claude/nir
sh link.sh || exit 1
ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -T $N/lib/libc/user.ld -o bin/xkbcomp $N/build/lib/libc/crt0.o kobj/*.o xkbobj/*.o $N/build/lib/libc/libc.a || exit 1
cp bin/xkbcomp rootextra/usr/bin/xkbcomp
