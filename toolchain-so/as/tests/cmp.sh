#!/bin/bash
# usage: cmp.sh file.s [--32]
# Assembles with niras and GNU as and compares section contents, relocations and symbols.
here=$(cd "$(dirname "$0")/.." && pwd)
NIRAS=${NIRAS:-$here/niras}
f=$1; shift
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
"$NIRAS" "$@" "$f" -o "$T/n.o" || exit 2
as "$@" "$f" -o "$T/g.o" 2>/dev/null || exit 3
rc=0
for sec in .text .data .rodata .eh_frame .bss; do
	objcopy -O binary -j $sec "$T/n.o" "$T/n.bin" 2>/dev/null
	objcopy -O binary -j $sec "$T/g.o" "$T/g.bin" 2>/dev/null
	cmp -s "$T/n.bin" "$T/g.bin" || { echo "DIFF in $sec"; rc=1; }
done
rel() { readelf -rW "$1" | grep -E '^[0-9a-f]{8}' | awk '{print $1,$3,$5,$6,$7}'; }
sym() { readelf -sW "$1" | awk 'NR>3 && $4!="SECTION" && $4!="FILE"{n=($7=="UND"||$7=="ABS")?$7:"X"; print $3,$4,$5,$6,n,$8}' | sort; }
[ "$(rel "$T/n.o")" = "$(rel "$T/g.o")" ] || { echo "DIFF in relocations"; rc=1; }
[ "$(sym "$T/n.o")" = "$(sym "$T/g.o")" ] || { echo "DIFF in symbols"; rc=1; }
exit $rc
