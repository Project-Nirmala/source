pkgname=bsdtools
pkgver=7.9
pkgrel=1
pkgdesc="OpenBSD userland tools built from source"
depends="devel"
source="dist/bsdtools-nirmala-ced1431.tar.gz"
sha256="0d40ab77a5552c94da3b37846d29bf4866dbd5e3dd24390ad2faeae68802cea7"

build() {
    cd "$srcdir/bsdtools-nirmala"
    mkdir -p out
    cat > one.sh <<'EOT'
set -e
dir=$1
name=$2
shift 2
mkdir -p "obj/$name"
objs=
for c in "$dir"/*.c; do
    o="obj/$name/$(basename "${c%.c}").o"
    echo "  CC $c"
    cc -O2 -D_DEFAULT_SOURCE -DNOZ -Icompat -I"$dir" -include compat/bsd.h -c "$c" -o "$o"
    objs="$objs $o"
done
cc -o "out/$name" $objs
for a in "$@"; do cp "out/$name" "out/$a"; done
EOT
    while read -r line; do
        sh one.sh $line || return 1
    done < bsdtools.list
}

package() {
    mkdir -p "$pkgdir/bin"
    for f in "$srcdir"/bsdtools-nirmala/out/*; do
        cp "$f" "$pkgdir/bin/${f##*/}"
        chmod 755 "$pkgdir/bin/${f##*/}"
    done
}
