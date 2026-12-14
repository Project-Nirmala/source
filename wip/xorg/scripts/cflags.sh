SRC=/home/claude/src/xs
XB=/home/claude/xbuild
SYS=/home/claude/nir/build/rootfs/usr/include
GI=$(gcc -print-file-name=include)
INC="-I/home/claude/xo/nircfg -I/home/claude/xo/compat -I$XB/include -I$SRC/include"
for d in Xext Xi composite damageext fb mi miext/damage miext/shadow miext/sync dbe dix os present randr render xfixes xkb record config; do INC="$INC -I$SRC/$d -I$XB/$d"; done
INC="$INC -I$SRC/Xext/../Xi -I/usr/include/pixman-1 -I/usr/include/X11/dri"
CF="-std=gnu11 -O2 -w -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -fno-strict-aliasing -m64 -U__linux__ -U__linux -U__gnu_linux__ -Ulinux -nostdinc -I$GI -I$SYS -I/home/claude/xo/stage/include -DHAVE_DIX_CONFIG_H -D_DEFAULT_SOURCE -D_BSD_SOURCE $INC"
