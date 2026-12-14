#!/bin/bash
cd /home/claude/xo
. ./cflags.sh
c(){ o=obj/$(echo "$1" | sed 's#/home/claude/src/xs/##;s#/#_#g;s#\.c$#.o#'); [ "$o" -nt "$1" ] && return; gcc $CF -c "$1" -o "$o" 2>>err.log || echo "FAIL $1"; }
export -f c; export CF
{ cat srcs.txt; echo /home/claude/src/xs/mi/miinitext.c; echo /home/claude/nir/wip/xorg/ddx/nirmala.c; } | xargs -P16 -I{} bash -c 'c {}'
