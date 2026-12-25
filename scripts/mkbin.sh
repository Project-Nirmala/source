#!/bin/sh
set -eu

[ $# -ge 1 ] || { echo "usage: NIRCC=dir sh scripts/mkbin.sh ports/extra/NAME.sh" >&2; exit 1; }

top=$(pwd)
recipe=$top/$1
nircc=$(cd "${NIRCC:-../nircc}" && pwd)
repo=${REPO:-Project-Nirmala/project-nirmala.github.io}
skip=${SKIP:-devel pkgconf samurai yacc m4 less st xorg-server}

[ -f "$recipe" ] || { echo "mkbin: no such recipe: $1" >&2; exit 1; }
[ -x "$nircc/cc" ] || { echo "mkbin: build nircc first: make -C $nircc GCC_COMPAT=1" >&2; exit 1; }

work=$HOME/nirtmp/$(basename "$1" .sh)
deps=$HOME/nirtmp/deps
sysroot=$work/sysroot
trap 'exit 1' HUP INT TERM
[ "${CLEAN:-0}" = 1 ] && rm -rf "$work" "$deps"
rm -rf "$sysroot" "$work/out"
mkdir -p "$work/bin" "$work/out" "$sysroot" "$deps/files"

libc=$work/libc
rm -rf "$libc"
mkdir -p "$libc"
gcc_inc=$(gcc -print-file-name=include)
for f in "$top"/lib/libc/*.c "$top"/lib/libc/*.S; do
    o=$libc/$(basename "$f" | tr . _).o
    gcc -std=gnu99 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie \
        -fno-asynchronous-unwind-tables -m64 -nostdinc -I "$gcc_inc" -I "$top/include" \
        -I "$top/lib/libc/include" -idirafter "$top/sys/include" -w -c "$f" -o "$o"
done
mv "$libc/crt0_S.o" "$work/crt0.o"
ar rcs "$work/libc.a" "$libc"/*.o

cat > "$work/bin/cc" <<CCEOF
#!/bin/sh
nircc="$nircc/cc"
top="$top"
sysroot="$sysroot"
crt0="$work/crt0.o"
libc="$work/libc.a"
CCEOF
cat >> "$work/bin/cc" <<'CCEOF'
set -ef
n=$#
link=1
inputs=0
while [ $n -gt 0 ]; do
    a=$1
    shift
    case $a in
        -I/usr/include) a=-I$sysroot/usr/include ;;
        -I/usr/*) a=-I$sysroot${a#-I} ;;
        -L/usr/*) a=-L$sysroot${a#-L} ;;
        /usr/lib/*.a) a=$sysroot$a ;;
        -c|-E|-S|-M|-MM) link=0 ;;
        *.c|*.o|*.a|*.s|*.S) inputs=1 ;;
    esac
    set -- "$@" "$a"
    n=$((n - 1))
done
incs="-I$sysroot/usr/include
-I$top/lib/libc/include
-I$top/include"
nl='
'
if [ $link = 0 ] || [ $inputs = 0 ]; then
    IFS=$nl
    exec "$nircc" "$@" $incs
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
out=a.out
cflags=
objs=
libs=
dirs=
srcs=
while [ $# -gt 0 ]; do
    case $1 in
        -o) out=$2; shift ;;
        -L) dirs="$dirs$nl-L$2"; shift ;;
        -l) libs="$libs$nl-l$2"; shift ;;
        -lc|-lm|-lpthread|-lrt|-ldl|-lutil|-lcrypt|-lresolv) ;;
        -L*) dirs="$dirs$nl$1" ;;
        -l*) libs="$libs$nl$1" ;;
        -I|-D|-U|-include|-isystem|-idirafter) cflags="$cflags$nl$1$nl$2"; shift ;;
        -static|-s|-Wl,*|-no-pie|-pie) ;;
        -*) cflags="$cflags$nl$1" ;;
        *.c|*.s|*.S) srcs="$srcs$nl$1" ;;
        *) objs="$objs$nl$1" ;;
    esac
    shift
done
IFS=$nl
i=0
for src in $srcs; do
    i=$((i + 1))
    "$nircc" $cflags -c "$src" -o "$tmp/$i.o" $incs
    objs="$objs$nl$tmp/$i.o"
done
ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack \
    -T "$top/lib/libc/user.ld" -o "$out" "$crt0" $objs $dirs "-L$sysroot/usr/lib" \
    --start-group $libs "$libc" --end-group
CCEOF

cat > "$work/bin/pkgparallel" <<'PAREOF'
#!/bin/sh
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN)}
if [ "${1:-}" = -j ]; then
    jobs=$2
    shift 2
fi
exec xargs -n 1 -P "$jobs" "$@"
PAREOF
chmod +x "$work/bin/cc" "$work/bin/pkgparallel"

index_path() {
    awk -v n="$1" '$1 == n { print $2; exit }' "$top/ports/APPINDEX"
}

handle_of() (
    handle=
    . "$1"
    echo "$handle"
)

recipe_of() {
    path=$(index_path "$1-bin")
    if [ -z "$path" ] || [ "$(handle_of "$top/ports/$path")" != "$1" ]; then
        path=$(index_path "$1")
    fi
    [ -n "$path" ] || { echo "mkbin: dependency not in APPINDEX: $1" >&2; exit 1; }
    echo "$top/ports/$path"
}

depends_of() (
    depends=
    . "$1"
    echo $depends
)

order=
seen=" "
resolve() {
    for d in $(depends_of "$1"); do
        case " $skip " in *" $d "*) continue ;; esac
        case $seen in *" $d "*) continue ;; esac
        seen="$seen$d "
        r=$(recipe_of "$d")
        resolve "$r"
    done
    order="$order $1"
}

compile() (
    set -e
    pkgver= pkgrel= source= sha256= resume=
    build() { :; }
    . "$1"
    srcdir=$2/src
    pkgdir=$2/pkg
    confdir=$2/config
    DESTDIR=$pkgdir
    export srcdir pkgdir confdir DESTDIR
    [ "$resume" = 1 ] || rm -rf "$srcdir"
    rm -rf "$pkgdir"
    mkdir -p "$srcdir" "$pkgdir"
    set -- $sha256
    for s in $source; do
        case $s in
            *://*)
                file=$deps/files/${s##*/}
                [ -f "$file" ] || { curl -fL -o "$file.part" "$s" && mv "$file.part" "$file"; }
                ;;
            /*) file=$s ;;
            *) file=$top/ports/$s ;;
        esac
        echo "$1  $file" | sha256sum -c - >/dev/null
        tar -x -f "$file" -C "$srcdir"
        shift
    done
    PATH=$work/bin:$PATH
    PKG_CONFIG_LIBDIR=$sysroot/usr/lib/pkgconfig:$sysroot/usr/share/pkgconfig
    PKG_CONFIG_SYSROOT_DIR=$sysroot
    export PATH PKG_CONFIG_LIBDIR PKG_CONFIG_SYSROOT_DIR
    cd "$srcdir"
    build
    cd "$srcdir"
    package
)

resolve "$recipe"
for r in $order; do
    [ "$r" != "$recipe" ] || continue
    dir=$deps/$(basename "$r" .sh)-$(sha256sum < "$r" | cut -c1-16)
    if [ ! -f "$dir/ok" ]; then
        echo "mkbin: building dependency $(basename "$r" .sh)"
        mkdir -p "$dir"
        compile "$r" "$dir"
        touch "$dir/ok"
    fi
    cp -R "$dir/pkg/." "$sysroot/"
done

echo "mkbin: building $(basename "$recipe" .sh)"
compile "$recipe" "$work/build"

. "$recipe"
name=$pkgname-bin
full=$pkgname-$pkgver-$pkgrel
out=$full-x86_64.tar.gz

bindepends=
for d in ${depends:-}; do
    [ "$d" = devel ] || bindepends="$bindepends${bindepends:+ }$d"
done

mv "$work/build/pkg" "$work/out/$full"
mkdir -p "$top/build/bin-release"
tar --format=ustar --owner=0 --group=0 -c -z -f "$top/build/bin-release/$out" -C "$work/out" "$full"
sum=$(sha256sum < "$top/build/bin-release/$out" | cut -d' ' -f1)
tag=bin-$full

cat > "$top/ports/extra/$name.sh" <<RECIPEEOF
pkgname=$name
handle=${handle:-$pkgname}
pkgver=$pkgver
pkgrel=$pkgrel
pkgdesc="$pkgdesc (prebuilt)"
depends="$bindepends"
source="https://github.com/$repo/releases/download/$tag/$out"
sha256="$sum"

build() {
    :
}

package() {
    cp -R "\$srcdir/$full/." "\$pkgdir/"
}
RECIPEEOF

index=$top/ports/APPINDEX
grep -v "^$name " "$index" > "$work/index"
echo "$name extra/$name.sh $(sha256sum < "$top/ports/extra/$name.sh" | cut -d' ' -f1)" >> "$work/index"
cat "$work/index" > "$index"

if command -v gh >/dev/null 2>&1; then
    gh release create "$tag" "$top/build/bin-release/$out" -R "$repo" -t "$tag" -n "Prebuilt $full"
else
    echo "mkbin: gh not found; upload build/bin-release/$out to release $tag of $repo"
fi
