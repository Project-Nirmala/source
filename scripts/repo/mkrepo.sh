#!/bin/sh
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
rm -rf "$OUT/base" "$OUT/dist" "$OUT/main" "$OUT/extra" "$OUT/APPINDEX"
mkdir -p "$OUT/base" "$OUT/dist" "$OUT/main" "$OUT/extra"

bsdtool() { [ -e "$BUILD/bsdtools/$1" ] && [ "$1" != obj ]; }

pkg_of() {
    case $1 in
    etc/nirpkg.conf|usr/bin/pkg|usr/bin/pkgparallel|usr/libexec/pkg/*) echo nirpkg ;;
    etc/ssl/*) echo ca-certificates ;;
    usr/share/limine/*) echo limine ;;
    lib/ld-nirmala.so.1|lib/libc.so|usr/include/*|usr/lib/crt0.o|usr/lib/libc.a|usr/lib/user.ld) echo nirmala-libc ;;
    lib/libdyn.so|bin/dyntest|bin/selftest|bin/utest|bin/ttydemo|bin/ptytest|usr/share/examples/*) echo nirmala-tests ;;
    usr/lib/nircc/*|bin/cc|bin/nircc|bin/niras|bin/nirld|bin/ld|bin/nirmake|bin/make) echo nircc-toolchain ;;
    bin/dash|bin/sh) echo dash-bin ;;
    bin/oksh|bin/ksh) echo oksh-bin ;;
    bin/gzip|bin/gunzip|bin/zcat) echo gzip-bin ;;
    bin/awk) echo awk-bin ;;
    bin/curl) echo curl-bin ;;
    bin/*)
        n=${1#bin/}
        if [ -d "$SRC/bin/$n" ]; then echo nirmala-core
        elif [ -e "$BUILD/sbase/bin/$n" ]; then echo sbase-bin
        elif bsdtool "$n"; then echo bsdtools-bin
        else echo nirmala-core; fi ;;
    sbin/*) echo nirmala-core ;;
    *) echo nirmala-base ;;
    esac
}

desc_of() {
    case $1 in
    nirmala-base) echo "Base directories, configuration and documentation" ;;
    nirmala-libc) echo "C library, dynamic linker, headers and startup files" ;;
    nirmala-core) echo "Nirmala system programs, init and login" ;;
    sbase-bin) echo "Portable Unix tools (sbase)" ;;
    bsdtools-bin) echo "diff, patch and other BSD tools" ;;
    dash-bin) echo "The dash shell" ;;
    oksh-bin) echo "The oksh shell with history and line editing" ;;
    gzip-bin) echo "gzip, gunzip and zcat" ;;
    awk-bin) echo "The awk language" ;;
    curl-bin) echo "curl with BearSSL" ;;
    ca-certificates) echo "Trusted root certificates" ;;
    nirpkg) echo "The Nirmala package manager" ;;
    nircc-toolchain) echo "C compiler, linker and make" ;;
    limine) echo "Limine UEFI boot loader" ;;
    nirmala-kernel) echo "NirmalaSYS kernel image" ;;
    devel) echo "Everything needed to build ports" ;;
    nirmala-tests) echo "Self tests and examples" ;;
    base) echo "Everything needed for a bootable NirmalaSYS system" ;;
    esac
}

deps_of() {
    case $1 in
    nirmala-base) echo "" ;;
    nirmala-libc) echo "nirmala-base" ;;
    nirmala-core) echo "nirmala-libc" ;;
    sbase-bin) echo "nirmala-libc" ;;
    bsdtools-bin) echo "nirmala-libc" ;;
    dash-bin) echo "nirmala-libc" ;;
    oksh-bin) echo "nirmala-libc" ;;
    gzip-bin) echo "nirmala-libc" ;;
    awk-bin) echo "nirmala-libc" ;;
    ca-certificates) echo "" ;;
    curl-bin) echo "nirmala-libc ca-certificates" ;;
    nirpkg) echo "dash-bin curl-bin ca-certificates gzip-bin sbase-bin" ;;
    nircc-toolchain) echo "nirmala-libc" ;;
    limine) echo "" ;;
    nirmala-kernel) echo "" ;;
    devel) echo "nircc-toolchain sbase-bin bsdtools-bin awk-bin" ;;
    nirmala-tests) echo "nirmala-libc" ;;
    base) echo "nirmala-base nirmala-libc nirmala-core sbase-bin bsdtools-bin dash-bin oksh-bin gzip-bin awk-bin curl-bin ca-certificates nirpkg nircc-toolchain limine nirmala-kernel" ;;
    esac
}

provides_of() {
    case $1 in
    *-bin) echo "${1%-bin}" ;;
    esac
}

cd "$ROOTFS"
find . \( -type f -o -type l \) | sort > "$STAGE/files"
while IFS= read -r f; do
    f=${f#./}
    p=$(pkg_of "$f")
    mkdir -p "$STAGE/$p/payload/$(dirname "$f")"
    cp -P -p "$f" "$STAGE/$p/payload/$f"
done < "$STAGE/files"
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
pkgdesc="$(desc_of "$p")"
depends="$(deps_of "$p")"
provides="$(provides_of "$p")"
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
pkgdesc="$(desc_of "$p")"
depends="$(deps_of "$p")"
provides="$(provides_of "$p")"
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
for p in nirmala-base nirmala-libc nirmala-core sbase-bin bsdtools-bin dash-bin oksh-bin gzip-bin awk-bin curl-bin ca-certificates nirpkg nircc-toolchain limine nirmala-kernel nirmala-tests devel base; do
    emit "$p"
done
: > "$OUT/base/MANIFESTS"
for p in nirmala-base nirmala-libc nirmala-core sbase-bin bsdtools-bin dash-bin oksh-bin gzip-bin awk-bin curl-bin ca-certificates nirpkg nircc-toolchain limine nirmala-kernel; do
    [ -d "$STAGE/$p/payload" ] || continue
    echo "@$p" >> "$OUT/base/MANIFESTS"
    ( cd "$STAGE/$p/payload" && { find . ! -type d | sed 's|^\./||'; find . -type d | sed 's|^\./||; s|^\.$||; /^$/d; s|$|/|'; } | sort ) >> "$OUT/base/MANIFESTS"
done
{ echo "# pkgname pkgaddress sha256-of-build-script"; cat "$OUT/APPINDEX.new"; } > "$OUT/APPINDEX"
rm -f "$OUT/APPINDEX.new"
NBIN=$(ls "$OUT/dist" | wc -l)
NPORTS=0
PORTS=$SRC/ports
if [ -f "$PORTS/APPINDEX" ]; then
    awk '!/^#/ && NF >= 2 { print $1 }' "$PORTS/APPINDEX" | sort > "$STAGE/ports.names"
    awk '!/^#/ && NF >= 2 { print $1 }' "$OUT/APPINDEX" | sort > "$STAGE/base.names"
    DUP=$(comm -12 "$STAGE/ports.names" "$STAGE/base.names")
    [ -z "$DUP" ] || { echo "mkrepo: ports clash with base packages: $DUP" >&2; exit 1; }
    for d in main extra dist; do
        [ -d "$PORTS/$d" ] && cp -R "$PORTS/$d/." "$OUT/$d/"
    done
    awk '!/^#/ && NF >= 2' "$PORTS/APPINDEX" >> "$OUT/APPINDEX"
    NPORTS=$(wc -l < "$STAGE/ports.names" | tr -d ' ')
fi
echo "repository: $OUT ($VER-r$REL, $NBIN binary packages, $NPORTS ports)"
