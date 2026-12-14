#!/bin/sh
cd /home/claude/xo
. ./fflags.sh
K=/home/claude/src/x11-xkb-utils-7.7+8build2/xkbcomp
B=/home/claude/src/libxkbfile-1.1.0
X=/home/claude/src/libX11-1.8.7
C=/home/claude/nir/wip/xorg/cfg
mkdir -p kobj xkbobj cfgk cfgxf cfgx11
cp $C/xkbcomp-config.h cfgk/config.h
cp $C/libxkbfile-config.h cfgxf/config.h
cp $C/libX11-xkb-config.h cfgx11/config.h
I=/usr/include/X11
[ -f $X/src/ks_tables.h ] || { gcc -O1 -I$X/include -o /tmp/makekeys $X/src/util/makekeys.c && /tmp/makekeys $I/keysymdef.h $I/XF86keysym.h $I/Sunkeysym.h $I/DECkeysym.h $I/HPkeysym.h > $X/src/ks_tables.h; }
for f in action alias compat expr geometry indicators keycodes keymap keytypes listing misc parseutils symbols utils vmod xkbcomp xkbparse xkbpath xkbscan; do
    gcc $FC -Icfgk -I$K -DDFLT_XKB_CONFIG_ROOT='"/usr/share/X11/xkb"' -c $K/$f.c -o kobj/$f.o || exit 1
done
for f in $B/src/*.c; do
    gcc $FC -Icfgxf -I$B/include -I$B/include/X11/extensions -c $f -o xkbobj/xf_$(basename ${f%.c}).o || exit 1
done
for f in xkb/XKB xkb/XKBAlloc xkb/XKBCompat xkb/XKBCtrls xkb/XKBGAlloc xkb/XKBGeom xkb/XKBGetMap xkb/XKBMAlloc xkb/XKBMisc xkb/XKBNames xkb/XKBRdBuf xkb/XKBSetGeom xkb/XKBSetMap xkb/XKBleds KeysymStr StrKeysym KeyBind reallocarray; do
    gcc $FC -Icfgx11 -I$X/include -I$X/include/X11 -I$X/src -I$X/src/xkb -c $X/src/$f.c -o xkbobj/x11_$(basename $f).o || exit 1
done
gcc $FC -c /home/claude/nir/wip/xorg/compat/xkbcomp_stubs.c -o xkbobj/xkbcomp_stubs.o
