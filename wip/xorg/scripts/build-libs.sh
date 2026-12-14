#!/bin/sh
cd /home/claude/xo
. ./fflags.sh
. ./pflags.sh
S=/home/claude/src
C=/home/claude/nir/wip/xorg/cfg
mkdir -p pobj fobj zobj cfgfont cfgenc /home/claude/pbuild/pixman
cp $C/pixman-config.h /home/claude/pbuild/pixman/config.h
cp $C/libXfont2-config.h cfgfont/config.h
cp $C/libfontenc-config.h cfgenc/config.h
P=$S/pixman-0.42.2/pixman
for f in access-accessors access arm bits-image combine-float combine32 conical-gradient edge-accessors edge fast-path filter general glyph gradient-walker image implementation linear-gradient matrix mips noop ppc radial-gradient region16 region32 solid-fill timer trap utils x86; do
    gcc $PCF -c $P/pixman-$f.c -o pobj/pixman-$f.o || exit 1
done
gcc $PCF -c $P/pixman.c -o pobj/pixman.o || exit 1
L=$S/libXfont2-2.0.6
for f in src/bitmap/bdfread src/bitmap/bdfutils src/bitmap/bitmap src/bitmap/bitmapfunc src/bitmap/bitmaputil src/bitmap/bitscale src/bitmap/fontink src/bitmap/pcfread src/bitmap/pcfwrite src/builtins/dir src/builtins/file src/builtins/fonts src/builtins/fpe src/builtins/render src/fontfile/bitsource src/fontfile/bufio src/fontfile/catalogue src/fontfile/decompress src/fontfile/defaults src/fontfile/dirfile src/fontfile/fileio src/fontfile/filewr src/fontfile/fontdir src/fontfile/fontencc src/fontfile/fontfile src/fontfile/fontscale src/fontfile/gunzip src/fontfile/register src/fontfile/renderers src/stubs/atom src/stubs/libxfontstubs src/util/fontaccel src/util/fontnames src/util/fontutil src/util/fontxlfd src/util/format src/util/miscutil src/util/patcache src/util/private src/util/utilbitmap; do
    gcc $FC -Icfgfont -I$L -I$L/include -I$L/src/util -c $L/$f.c -o fobj/xf_$(basename $f).o || exit 1
done
E=$S/libfontenc-1.1.8
for f in encparse fontenc; do
    gcc $FC -Icfgenc -I$E/include -DFONT_ENCODINGS_DIRECTORY='"/usr/share/fonts/X11/encodings/encodings.dir"' -c $E/src/$f.c -o fobj/fe_$f.o || exit 1
done
A=$S/libXau-1.0.9
for f in AuDispose AuFileName AuGetAddr AuGetBest AuLock AuRead AuUnlock AuWrite; do
    gcc ${FC%-DHAVE_CONFIG_H} -I$A/include -c $A/$f.c -o fobj/au_$f.o || exit 1
done
Z=$S/zlib-1.3.dfsg
for f in adler32 crc32 deflate inflate inffast inftrees trees zutil gzlib gzread gzwrite gzclose compress uncompr; do
    gcc ${FC%-DHAVE_CONFIG_H} -c $Z/$f.c -o zobj/$f.o || exit 1
done
gcc ${FC%-DHAVE_CONFIG_H} -Icompat -c compat/sha1.c -o compat/sha1.o
