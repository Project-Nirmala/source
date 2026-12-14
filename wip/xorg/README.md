# wip/xorg: Xorg server for Nirmala (work in progress)

Status: Xnirmala + xkbcomp + dwm run in QEMU (dev build, gcc cross).
dwm 6.4 with a core-font drw (patches/dwm-6.4-corefont.patch) manages
tests/xhello windows, bar draws with the built-in "fixed" font, keyboard and
mouse events reach clients. Nothing is built with nircc yet.

xkbcomp fix: XrmGetFileDatabase is reached from libX11 _XInitKeysymDB when
XStringToKeysym misses its table, not from the X connection mode; the stub now
returns NULL. ks_tables.h is generated from keysymdef.h + XF86/Sun/DEC/HP.
Newer XF86 keysyms in xkb-data 2.41 still warn ("Could not resolve keysym").

## Layout
- ddx/nirmala.c      Xnirmala DDX: /dev/fb0 (mmap, 32bpp), /dev/kbd (raw set-1), /dev/mouse
- cfg/dix-config.h   meson-generated config for xorg-server 21.1.12, edited:
                     no epoll/systemd/dlfcn/backtrace/busfault/setitimer/send-fds,
                     SHA1 from compat/sha1.c (libmd API)
- cfg/libXfont2-config.h  libXfont2 2.0.6 config (no freetype, no bzip2)
- compat/            sha1 (own implementation, test vector checked), empty net/if.h,
                     xkbcomp stubs for its X-connection mode
- patches/           xorg-server-21.1.12-nirmala.patch (os/access.c DefineSelf stub)
- scripts/           the dev build, see below

## How the dev build works
Cross build on the host with gcc against build/rootfs/usr/include (-nostdinc,
-U__linux__), static link with lib/libc/libc.a. Paths are absolute
(/home/claude/xo, /home/claude/src, /home/claude/xbuild) and must be adapted.
Sources: Ubuntu noble orig tarballs of xorg-server 21.1.12, pixman 0.42.2,
libXfont2 2.0.6, libfontenc 1.1.8, libxkbfile 1.1.0, libX11 1.8.7 (xkb client +
keysym files only), libXau 1.0.9, zlib 1.3, x11-xkb-utils 7.7 (xkbcomp).
A host meson build of xorg-server (xvfb on, xorg off, glx/dri/mitshm/xdmcp/tcp
off) supplies generated headers and compile_commands.json (gen.py -> srcs.txt,
279 files; os/busfault.c and hw/vfb dropped, mi/miinitext.c added).
devinstall.sh copies binaries and xkb data into build/rootfs and rebuilds the
ISO; qemu.py/xrun.py drive QEMU over a serial socket + QMP.

## Dev build order
1. host: meson setup of xs (xorg off, xvfb on) -> gen.py -> srcs.txt
2. build-server.sh, build-libs.sh, link.sh -> bin/Xnirmala
3. build-xkbcomp.sh, relink.sh -> bin/xkbcomp
4. clients: port-cross.sh <port> runs ports/extra recipes with xcc (gcc cross
   wrapper) for libxau libxdmcp libxcb libx11 libxext libxinerama; xlink links
   a static client against them
5. dwm: apply dwm-6.4-corefont.patch, build drw/dwm/util with xcc, xlink
6. devinstall.sh (rootextra: xkbcomp, xkb data, xhello, dwm), test-dwm.py

Sources: Ubuntu noble pool (xkbcomp from x11-xkb-utils 7.7+8build2 via
deb-src, xkb data from xkb-data 2.41 .deb, dwm 6.4 orig).
libXfont2 is now built without the font server client (no XFONT_FC).

## Known gaps
- Everything here was compiled with gcc, not nircc.
- Not yet recipes under ports/.
- O_NOFOLLOW exists but the kernel ignores it; fscanf is line oriented.
- ports/extra/dwm.sh still wants Xft/fontconfig/freetype; core-font patch is
  only in wip.
- No st/dmenu yet (dwm spawns st on Mod+Shift+Return).
- "warning: no locale support" from dwm: no X locale data installed.
- Xnirmala/xkbcomp have no ports/ recipes.
