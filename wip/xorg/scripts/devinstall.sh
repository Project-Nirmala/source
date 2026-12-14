#!/bin/sh
# copy dev-built X artifacts into build/rootfs and rebuild the ISO
N=/home/claude/nir
mkdir -p $N/build/rootfs/usr/bin
cp /home/claude/xo/bin/Xnirmala $N/build/rootfs/usr/bin/Xnirmala
[ -d /home/claude/xo/rootextra ] && cp -a /home/claude/xo/rootextra/. $N/build/rootfs/
cd $N && rm -f build/initrd.tar && make iso 2>&1 | grep -E "error|\*\*\*" ; ls -la build/nirmala.iso
