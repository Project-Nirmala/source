pkgname=dropbear
pkgver=2025.88
pkgrel=1
pkgdesc="Dropbear SSH server, client (dbclient) and dropbearkey built from source"
depends="devel"
source="https://github.com/mkj/dropbear/archive/refs/tags/DROPBEAR_2025.88.tar.gz"
sha256="93ebe1294ee3203d3bf548c78d51bde9494d3f24de64eaec380a2620f0431f20"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

objlist() {
    tr -c 'A-Za-z0-9_./' '\n' < "$1" | grep "$2" | sort -u
}

need() {
    bad=0
    for f in "$@"; do
        [ -s "$f" ] || { echo "dropbear: missing object $f" >&2; bad=1; }
    done
    return $bad
}

build() {
    cd "$srcdir/dropbear-DROPBEAR_2025.88"
    cat > src/config.h <<'EOT'
#ifndef DROPBEAR_CONFIG_H
#define DROPBEAR_CONFIG_H
#define BUNDLED_LIBTOM 1
#define DISABLE_ZLIB 1
#define DISABLE_PAM 1
#define DISABLE_UTMP 1
#define DISABLE_UTMPX 1
#define DISABLE_WTMP 1
#define DISABLE_WTMPX 1
#define DISABLE_LASTLOG 1
#define HAVE_FORK 1
#define HAVE_CRYPT 1
#define HAVE_GETGROUPLIST 1
#define HAVE_OPENPTY 1
#define HAVE_PTY_H 1
#define HAVE_STRLCPY 1
#define HAVE_STRLCAT 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_WRITEV 1
#define HAVE_BASENAME 1
#define HAVE_GETADDRINFO 1
#define HAVE_FREEADDRINFO 1
#define HAVE_GETNAMEINFO 1
#define HAVE_GAI_STRERROR 1
#define HAVE_NETDB_H 1
#define HAVE_NETINET_IN_H 1
#define HAVE_NETINET_TCP_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_UIO_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_UNISTD_H 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STRINGS_H 1
#define HAVE_LIBGEN_H 1
#define HAVE_PATHS_H 1
#define HAVE_ENDIAN_H 1
#define HAVE_HTOLE64 1
#define HAVE_DECL_HTOLE64 1
#define HAVE_UINT8_T 1
#define HAVE_UINT16_T 1
#define HAVE_UINT32_T 1
#define HAVE_U_INT8_T 1
#define HAVE_U_INT16_T 1
#define HAVE_U_INT32_T 1
#define HAVE_STRUCT_ADDRINFO 1
#define HAVE_STRUCT_IN6_ADDR 1
#define HAVE_STRUCT_SOCKADDR_IN6 1
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
#define HAVE_STRUCT_SOCKADDR_STORAGE_SS_FAMILY 1
#define HAVE_STATIC_ASSERT 1
#define HAVE_UNDERSCORE_STATIC_ASSERT 1
#define HAVE_PUTENV 1
#define USE_DEV_PTMX 1
#define HAVE_DEV_PTS_AND_PTC 1
#define SELECT_TYPE_ARG1 int
#define SELECT_TYPE_ARG234 (fd_set *)
#define SELECT_TYPE_ARG5 (struct timeval *)
#define STDC_HEADERS 1
#define _GNU_SOURCE 1
#endif
EOT
    cat > src/localoptions.h <<'EOT'
#define DROPBEAR_SVR_PASSWORD_AUTH 1
#define DROPBEAR_SVR_PAM_AUTH 0
#define DROPBEAR_X11FWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_CLI_AGENTFWD 0
#define DROPBEAR_USE_PASSWORD_ENV 0
#define DO_HOST_LOOKUP 0
#define DEFAULT_PATH "/usr/bin:/bin"
#define DEFAULT_ROOT_PATH "/usr/bin:/bin:/usr/sbin:/sbin"
#define DROPBEAR_PATH_SSH_PROGRAM "/bin/dbclient"
#define DROPBEAR_SMALL_CODE 1
#define DROPBEAR_PIDFILE "/var/run/dropbear.pid"
#define DROPBEAR_DSS 0
#define DROPBEAR_MLKEM768 0
#define DROPBEAR_SNTRUP761 0
EOT
    sh src/ifndef_wrapper.sh < src/default_options.h > src/default_options_guard.h
    mkdir -p obj
    cat > ltm_stubs.c <<'EOT'
#include <errno.h>
#include "tommath_private.h"

long syscall(long number, ...)
{
    errno = ENOSYS;
    return -1;
}

mp_err s_mp_karatsuba_mul(const mp_int *a, const mp_int *b, mp_int *c)
{
    (void)a; (void)b; (void)c;
    return MP_VAL;
}

mp_err s_mp_karatsuba_sqr(const mp_int *a, mp_int *b)
{
    (void)a; (void)b;
    return MP_VAL;
}

mp_err s_mp_toom_mul(const mp_int *a, const mp_int *b, mp_int *c)
{
    (void)a; (void)b; (void)c;
    return MP_VAL;
}

mp_err s_mp_toom_sqr(const mp_int *a, mp_int *b)
{
    (void)a; (void)b;
    return MP_VAL;
}
EOT
    BASE="-O2 -std=gnu99 -D_DEFAULT_SOURCE -DMP_32BIT -DLTC_NO_ASM -DLTC_NO_BSWAP -include sys/select.h"
    DB="$BASE -DHAVE_CONFIG_H -DLOCALOPTIONS_H_EXISTS -DDROPBEAR_SERVER -DDROPBEAR_CLIENT -Isrc -Ilibtomcrypt/src/headers"
    COMMON="dbutil buffer dbhelpers dss bignum signkey rsa dbrandom queue atomicio compat fake-rfc2553 ltc_prng ecc ecdsa sk-ecdsa crypto_desc curve25519 ed25519 sk-ed25519 dbmalloc gensignkey gendss genrsa gened25519"
    CLISVR="common-session packet common-algo common-kex common-channel common-chansession termcodes loginrec tcp-accept listener process-packet dh_groups common-runopts circbuffer list netio chachapoly gcm kex-x25519 kex-dh kex-ecdh kex-pqhybrid sntrup761 mlkem768"
    SVR="svr-kex svr-auth sshpty svr-authpasswd svr-authpubkey svr-authpubkeyoptions svr-session svr-service svr-chansession svr-runopts svr-agentfwd svr-main svr-x11fwd svr-tcpfwd"
    CLI="cli-main cli-auth cli-authpasswd cli-kex cli-session cli-runopts cli-chansession cli-authpubkey cli-tcpfwd cli-channel cli-authinteract cli-agentfwd cli-readconf"
    SRCS=
    for f in $COMMON $CLISVR $SVR $CLI dropbearkey; do
        SRCS="$SRCS src/$f.c:obj/$f.o"
    done
    pcc "$DB" $SRCS
    SRCS=
    LTC=
    for o in $(objlist libtomcrypt/Makefile.in '^src/.*\.o$'); do
        c=libtomcrypt/${o%.o}.c
        [ -f "$c" ] || continue
        n=obj/ltc_$(basename "$c" .c).o
        SRCS="$SRCS $c:$n"
        LTC="$LTC $n"
    done
    [ -n "$LTC" ] || { echo "dropbear: empty libtomcrypt object list" >&2; return 1; }
    pcc "$DB -Ilibtommath -DLTC_SOURCE" $SRCS
    SRCS=
    LTM=
    for o in $(objlist libtommath/Makefile.in '^bn_.*\.o$'); do
        c=libtommath/${o%.o}.c
        n=obj/ltm_$(basename "$c" .c).o
        SRCS="$SRCS $c:$n"
        LTM="$LTM $n"
    done
    [ -n "$LTM" ] || { echo "dropbear: empty libtommath object list" >&2; return 1; }
    pcc "$BASE -DHAVE_CONFIG_H -DLOCALOPTIONS_H_EXISTS -Isrc -Ilibtommath" $SRCS
    cc $BASE -DHAVE_CONFIG_H -DLOCALOPTIONS_H_EXISTS -Isrc -Ilibtommath -c ltm_stubs.c -o obj/ltm_stubs.o || return 1
    LTM="$LTM obj/ltm_stubs.o"
    CO=
    for f in $COMMON; do CO="$CO obj/$f.o"; done
    CS=
    for f in $CLISVR; do CS="$CS obj/$f.o"; done
    SO=
    for f in $SVR; do SO="$SO obj/$f.o"; done
    CL=
    for f in $CLI; do CL="$CL obj/$f.o"; done
    need $CO $CS $SO $CL obj/dropbearkey.o $LTC $LTM || return 1
    rm -f libdropbear.a
    ar rcs libdropbear.a $CO $CS $LTC $LTM
    cc -o dropbear $SO libdropbear.a
    cc -o dbclient $CL libdropbear.a
    cc -o dropbearkey obj/dropbearkey.o libdropbear.a
}

package() {
    cd "$srcdir/dropbear-DROPBEAR_2025.88"
    mkdir -p "$pkgdir/bin" "$pkgdir/etc/dropbear"
    for b in dropbear dbclient dropbearkey; do
        cp "$b" "$pkgdir/bin/$b"
        chmod 755 "$pkgdir/bin/$b"
    done
}
