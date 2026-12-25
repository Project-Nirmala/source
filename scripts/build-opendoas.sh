#!/bin/sh
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-opendoas}" && cd "${2:-/tmp/nirmala-opendoas}" && pwd)
SUM=6da058a0e70b7543bc60624389b0b00b686189ec933828c522bf8b2600495a67
mkdir -p "$OUT/obj" "$OUT/libc"
cd "$OUT"
rm -rf OpenDoas-6.8.2
echo "$SUM  $SRC/vendor/opendoas-6.8.2.tar.gz" | sha256sum -c - >/dev/null
tar xzf "$SRC/vendor/opendoas-6.8.2.tar.gz"
cd OpenDoas-6.8.2
cat > config.h <<'EOT'
#include <sys/types.h>
#define DOAS_CONF "/etc/doas.conf"
#define UID_MAX 65535
#define GID_MAX 65535
#define HOST_NAME_MAX 64
#define USE_SHADOW
#define HAVE_SHADOW_H
#define HAVE_SETRESUID
#define HAVE_STRTONUM
#define HAVE_STRLCPY
#define HAVE_STRLCAT
#define HAVE_REALLOCARRAY
#define HAVE_ERRC
#define HAVE_EXPLICIT_BZERO
#define HAVE___ATTRIBUTE__
EOT
yacc parse.y && mv y.tab.c parse.c
CF="-std=gnu99 -O1 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -m64 -nostdinc -I $(gcc -print-file-name=include) -I$SRC/include -I$SRC/lib/libc/include -idirafter $SRC/sys/include"
if [ -z "$LIBC_A" ]; then
    for f in $SRC/lib/libc/*.c; do gcc $CF -c $f -o "$OUT/libc/$(basename $f .c).o"; done
    for f in $SRC/lib/libc/*.S; do
        [ $f = $SRC/lib/libc/crt0.S ] || gcc $CF -c $f -o "$OUT/libc/$(basename $f .S)_s.o"
    done
    gcc $CF -c $SRC/lib/libc/crt0.S -o "$OUT/crt0.o"
    rm -f "$OUT/libc.a"
    ar rcs "$OUT/libc.a" "$OUT"/libc/*.o
    LIBC_A=$OUT/libc.a
    CRT0=$OUT/crt0.o
fi
OF="-D_DEFAULT_SOURCE -I. -Ilibopenbsd"
rm -f "$OUT"/obj/*.o
for f in parse doas env shadow libopenbsd/closefrom libopenbsd/verrc libopenbsd/execvpe \
    libopenbsd/progname libopenbsd/readpassphrase; do
    gcc $CF $OF -c $f.c -o "$OUT/obj/$(basename $f).o"
done
ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T $SRC/lib/libc/user.ld "$CRT0" "$OUT"/obj/*.o "$LIBC_A" -o "$OUT/doas"
echo "$OUT/doas"
