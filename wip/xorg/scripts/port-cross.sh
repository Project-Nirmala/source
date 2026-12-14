#!/bin/bash
export PATH=/home/claude/xc/bin:$PATH srcdir=/home/claude/src
P=$1; . /home/claude/nir/ports/extra/$P.sh
pkgdir=/home/claude/xc/pkg/$P; rm -rf $pkgdir; mkdir -p $pkgdir
( set -e; build ) > /home/claude/xc/$P.log 2>&1 || { echo "BUILD FAIL $P"; tail -5 /home/claude/xc/$P.log; exit 1; }
( set -e; package ) >> /home/claude/xc/$P.log 2>&1 || { echo "PKG FAIL $P"; exit 1; }
cp -a $pkgdir/usr/include/. /home/claude/xc/stage/include/ 2>/dev/null; cp $pkgdir/usr/lib/*.a /home/claude/xc/stage/lib/ 2>/dev/null; echo ok $P
