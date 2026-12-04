#!/bin/sh
# Self-hosting bootstrap with the Nirmala toolchain only (no host as/ld/cc for the
# stages): nircc -> niras -> nirld, static against musl.
#   stage1 = nircc built by the host compiler (make)
#   stage2 = nircc built by stage1 + niras + nirld
#   stage3 = nircc built by stage2 + niras + nirld   (must equal stage2 byte for byte)
# Env: MUSL_LIB (dir with crt1.o crti.o crtn.o libc.a), MUSL_INC (musl headers)
set -e
cd "$(dirname "$0")/.."
MUSL_LIB=${MUSL_LIB:-$(ls -d /usr/lib/x86_64-linux-musl /usr/lib/musl 2>/dev/null | head -1)}
MUSL_INC=${MUSL_INC:-$(ls -d /usr/include/x86_64-linux-musl /usr/include/musl 2>/dev/null | head -1)}
NIRAS=as/niras
NIRLD=ld/nirld
OUT=${OUT:-/tmp/nirmala-bootstrap}
rm -rf "$OUT"; mkdir -p "$OUT/s2" "$OUT/s3"
make -s nircc as/niras ld/nirld 2>/dev/null || make -s
SRCS="util target type lex pp peep parse gen main"

build() { # $1 = compiler, $2 = out dir
	objs=
	for f in $SRCS; do
		"$1" -m64 -Iinclude "src/$f.c" -o "$2/$f.s"
		"$NIRAS" --64 "$2/$f.s" -o "$2/$f.o"
		objs="$objs $2/$f.o"
	done
	"$NIRLD" -static -o "$2/nircc" "$MUSL_LIB/crt1.o" "$MUSL_LIB/crti.o" $objs \
		"$MUSL_LIB/libc.a" "$MUSL_LIB/crtn.o"
}

echo "stage2: building nircc with stage1 + niras + nirld"
build ./nircc "$OUT/s2"
echo "stage3: building nircc with stage2 + niras + nirld"
build "$OUT/s2/nircc" "$OUT/s3"
if cmp -s "$OUT/s2/nircc" "$OUT/s3/nircc"; then
	echo "OK: stage2 and stage3 are identical ($(wc -c < "$OUT/s3/nircc") bytes)"
else
	echo "FAIL: stage2 and stage3 differ"; exit 1
fi
echo "running test-suite with the stage3 compiler"
NIRCC="$OUT/s3/nircc" NATIVE=1 sh tests/run.sh all | tail -1
