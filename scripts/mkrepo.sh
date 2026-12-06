#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
BUILD=$(cd "${2:-$SRC/build}" && pwd)
OUT=${3:-$BUILD/repo}
ROOTFS=$BUILD/rootfs
KERNEL=$BUILD/nirmala
VER=$(sed -n 's/^NirmalaSYS \([0-9.]*\).*/\1/p' "$ROOTFS/etc/release")
REL=$(git -C "$SRC" rev-list --count HEAD 2>/dev/null || echo 1)
[ -n "$VER" ] || VER=0
[ -f "$KERNEL" ] || { echo "mkrepo: kernel image not found: $KERNEL" >&2; exit 1; }
OUT=$(mkdir -p "$OUT" && cd "$OUT" && pwd)
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
rm -rf "$OUT/base" "$OUT/dist" "$OUT/APPINDEX"
mkdir -p "$OUT/base" "$OUT/dist"

bsdtool() { [ -e "$BUILD/bsdtools/$1" ] && [ "$1" != obj ]; }

pkg_of() {
    case $1 in
    etc/nirpkg.conf|usr/bin/nirpkg) echo nirpkg ;;
    etc/ssl/*) echo ca-certificates ;;
    usr/share/limine/*) echo limine ;;
    lib/ld-nirmala.so.1|lib/libc.so|usr/include/*|usr/lib/crt0.o|usr/lib/libc.a|usr/lib/user.ld) echo nirmala-libc ;;
    lib/libdyn.so|bin/dyntest|bin/selftest|bin/utest|bin/ttydemo|usr/share/examples/*) echo nirmala-tests ;;
    usr/lib/nircc/*|bin/cc|bin/nircc|bin/niras|bin/nirld|bin/ld|bin/nirmake|bin/make) echo nircc-toolchain ;;
    bin/dash) echo dash ;;
    bin/gzip|bin/gunzip|bin/zcat) echo gzip ;;
    bin/awk) echo awk ;;
    bin/wget) echo wget ;;
    bin/curl) echo curl ;;
    bin/*)
        n=${1#bin/}
        if [ -d "$SRC/bin/$n" ]; then echo nirmala-core
        elif [ -e "$BUILD/sbase/bin/$n" ]; then echo sbase
        elif bsdtool "$n"; then echo bsdtools
        else echo nirmala-core; fi ;;
    sbin/*) echo nirmala-core ;;
    *) echo nirmala-base ;;
    esac
}

declare -A DESC DEPS
DESC[nirmala-base]="Base directories, configuration and documentation"
DESC[nirmala-libc]="C library, dynamic linker, headers and startup files"
DESC[nirmala-core]="Nirmala system programs, init and login"
DESC[sbase]="Portable Unix tools (sbase)"
DESC[bsdtools]="diff, patch and other BSD tools"
DESC[dash]="The dash shell"
DESC[gzip]="gzip, gunzip and zcat"
DESC[awk]="The awk language"
DESC[wget]="HTTP/HTTPS downloader"
DESC[curl]="curl with BearSSL"
DESC[ca-certificates]="Trusted root certificates"
DESC[nirpkg]="The Nirmala package manager"
DESC[nircc-toolchain]="C compiler, linker and make"
DESC[limine]="Limine UEFI boot loader"
DESC[nirmala-kernel]="NirmalaSYS kernel image"
DESC[nirmala-tests]="Self tests and examples"
DESC[base]="Everything needed for a bootable NirmalaSYS system"
DEPS[nirmala-base]=""
DEPS[nirmala-libc]="nirmala-base"
DEPS[nirmala-core]="nirmala-libc"
DEPS[sbase]="nirmala-libc"
DEPS[bsdtools]="nirmala-libc"
DEPS[dash]="nirmala-libc"
DEPS[gzip]="nirmala-libc"
DEPS[awk]="nirmala-libc"
DEPS[ca-certificates]=""
DEPS[wget]="nirmala-libc ca-certificates"
DEPS[curl]="nirmala-libc ca-certificates"
DEPS[nirpkg]="dash curl ca-certificates gzip sbase"
DEPS[nircc-toolchain]="nirmala-libc"
DEPS[limine]=""
DEPS[nirmala-kernel]=""
DEPS[nirmala-tests]="nirmala-libc"
DEPS[base]="nirmala-base nirmala-libc nirmala-core sbase bsdtools dash gzip awk wget curl ca-certificates nirpkg nircc-toolchain limine nirmala-kernel"

cd "$ROOTFS"
while IFS= read -r f; do
    f=${f#./}
    p=$(pkg_of "$f")
    mkdir -p "$STAGE/$p/payload/$(dirname "$f")"
    cp -P -p "$f" "$STAGE/$p/payload/$f"
done < <(find . \( -type f -o -type l \) | sort)
mkdir -p "$STAGE/nirmala-kernel/payload/usr/share/nirmala/boot"
cp "$KERNEL" "$STAGE/nirmala-kernel/payload/usr/share/nirmala/boot/nirmala"

: > "$OUT/APPINDEX.new"
emit() {
    local p=$1 file="$OUT/base/$1.sh" tarball sum
    if [ -d "$STAGE/$p/payload" ]; then
        tarball=dist/$p-$VER-r$REL.tar.gz
        tar --owner=0 --group=0 --numeric-owner -C "$STAGE/$p" -czf "$OUT/$tarball" payload
        sum=$(sha256sum "$OUT/$tarball" | cut -d' ' -f1)
        cat > "$file" <<RECIPE
pkgname=$p
pkgver=$VER
pkgrel=$REL
pkgdesc="${DESC[$p]}"
depends="${DEPS[$p]}"
source="$tarball"
sha256="$sum"

package() {
    tar -c -C "\$srcdir/payload" -f - . | tar -x -C "\$pkgdir" -f - 2>/dev/null
}
RECIPE
    else
        cat > "$file" <<RECIPE
pkgname=$p
pkgver=$VER
pkgrel=$REL
pkgdesc="${DESC[$p]}"
depends="${DEPS[$p]}"
source=""
sha256=""

package() {
    mkdir -p "\$pkgdir/usr/share/nirpkg/meta"
    echo "\$pkgname \$pkgver" > "\$pkgdir/usr/share/nirpkg/meta/\$pkgname"
}
RECIPE
    fi
    echo "$p base/$p.sh $(sha256sum "$file" | cut -d' ' -f1)" >> "$OUT/APPINDEX.new"
}
for p in nirmala-base nirmala-libc nirmala-core sbase bsdtools dash gzip awk wget curl ca-certificates nirpkg nircc-toolchain limine nirmala-kernel nirmala-tests base; do
    emit "$p"
done
{ echo "# pkgname pkgaddress sha256-of-build-script"; cat "$OUT/APPINDEX.new"; } > "$OUT/APPINDEX"
rm -f "$OUT/APPINDEX.new"
echo "repository: $OUT ($VER-r$REL, $(ls "$OUT/dist" | wc -l) binary packages)"
