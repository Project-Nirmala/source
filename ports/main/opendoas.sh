pkgname=opendoas
pkgver=6.8.2
pkgrel=1
pkgdesc="OpenDoas, a portable doas, built from source (nopass rules only)"
depends="devel yacc"
source="https://github.com/Duncaen/OpenDoas/archive/refs/tags/v6.8.2.tar.gz"
sha256="6da058a0e70b7543bc60624389b0b00b686189ec933828c522bf8b2600495a67"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/OpenDoas-6.8.2"
    cat > config.h <<'EOT'
#ifndef CONFIG_H
#define CONFIG_H
#include <sys/types.h>
#define DOAS_CONF "/etc/doas.conf"
#define UID_MAX 65535
#define GID_MAX 65535
#define HAVE_FCNTL_H
#define HAVE_DIRENT_H
#define HAVE___ATTRIBUTE__
int setresuid(uid_t, uid_t, uid_t);
int setresgid(gid_t, gid_t, gid_t);
int initgroups(const char *, gid_t);
#endif
EOT
    cat > nirshim.c <<'EOT'
#include <unistd.h>
#include <sys/types.h>

int setresuid(uid_t r, uid_t e, uid_t s)
{
    (void)r;
    (void)s;
    return setuid(e);
}

int setresgid(gid_t r, gid_t e, gid_t s)
{
    (void)r;
    (void)s;
    return setgid(e);
}

int initgroups(const char *user, gid_t gid)
{
    (void)user;
    (void)gid;
    return 0;
}
EOT
    yacc parse.y
    mv y.tab.c parse.c
    DEFS="-O2 -D_DEFAULT_SOURCE -I. -Ilibopenbsd"
    OBJS=
    SRCS=
    for f in parse doas env nirshim libopenbsd/closefrom libopenbsd/errc libopenbsd/verrc libopenbsd/execvpe libopenbsd/explicit_bzero libopenbsd/progname libopenbsd/reallocarray libopenbsd/strlcat libopenbsd/strlcpy libopenbsd/strtonum; do
        o=$(echo $f | tr / _)
        SRCS="$SRCS $f.c:$o.o"
        OBJS="$OBJS $o.o"
    done
    pcc "$DEFS" $SRCS
    cc -o doas $OBJS
}

package() {
    mkdir -p "$pkgdir/bin" "$pkgdir/etc"
    cp "$srcdir/OpenDoas-6.8.2/doas" "$pkgdir/bin/doas"
    chmod 4755 "$pkgdir/bin/doas"
    printf 'permit nopass root\n' > "$pkgdir/etc/doas.conf"
    chmod 600 "$pkgdir/etc/doas.conf"
}
