pkgname=git
pkgver=2.47.1
pkgrel=3
pkgdesc="git (with http and https transports, LibreSSL) built from source"
depends="devel zlib libcurl libressl"
source="https://github.com/git/git/archive/refs/tags/v2.47.1.tar.gz dist/git-nirmala-2.47.1.tar.gz"
sha256="30654cc6c0142fa68050cc7b0ee6a2a65944288b907821781112efaf24293b23 bcb3693739c9b6d764f5bf323dbb7129e15acfc925bc148280d1957387190920"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/git-2.47.1"
    B="$srcdir/git-nirmala"
    cp "$B/command-list.h" "$B/config-list.h" "$B/hook-list.h" .
    for f in credential-cache credential-cache--daemon; do
        sed 's/^\(int cmd_[a-z_]*(int argc, const char \*\*argv, const char \*prefix\))$/\1, struct repository *repo UNUSED)/' builtin/$f.c > builtin/$f.c.new
        mv builtin/$f.c.new builtin/$f.c
    done
    CF='-O2 -I. -D_DEFAULT_SOURCE -DGIT_HOST_CPU="x86_64" -DCURL_STATICLIB -DNO_OPENSSL -DNO_GETTEXT -DNO_UNIX_SOCKETS -DNO_ICONV -DSHA1_DC -DSHA1DC_NO_STANDARD_INCLUDES -DSHA1DC_INIT_SAFE_HASH_DEFAULT=0 -DSHA1DC_CUSTOM_INCLUDE_SHA1_C="git-compat-util.h" -DSHA1DC_CUSTOM_INCLUDE_UBC_CHECK_C="git-compat-util.h" -DSHA256_BLK -DNO_PTHREADS -DNO_STRCASESTR -DNO_STRLCPY -DNO_MKDTEMP -DNO_MEMMEM -DSHELL_PATH="/bin/sh" -DGIT_HTML_PATH="share/doc/git-doc" -DGIT_MAN_PATH="share/man" -DGIT_INFO_PATH="share/info"'
    mkdir -p obj
    OBJS=
    SRCS=
    for f in $(cat "$B/srcs.txt"); do
        case $f in
        attr.c) set -- '-DETC_GITATTRIBUTES="/etc/gitattributes"' ;;
        config.c) set -- '-DETC_GITCONFIG="/etc/gitconfig"' ;;
        exec-cmd.c) set -- '-DGIT_EXEC_PATH="/usr/libexec/git-core"' '-DGIT_LOCALE_PATH="share/locale"' '-DBINDIR="bin"' '-DFALLBACK_RUNTIME_PREFIX="/usr"' ;;
        gettext.c) set -- '-DGIT_LOCALE_PATH="share/locale"' ;;
        pager.c) set -- '-DPAGER_ENV="LESS=FRX LV=-c"' ;;
        setup.c) set -- '-DDEFAULT_GIT_TEMPLATE_DIR="share/git-core/templates"' ;;
        version.c) set -- '-DGIT_VERSION="2.47.1"' '-DGIT_USER_AGENT="git/2.47.1"' '-DGIT_BUILT_FROM_COMMIT=""' ;;
        *) set -- ;;
        esac
        o=obj/$(echo ${f%.c} | tr / _).o
        if [ $# = 0 ]; then
            SRCS="$SRCS $f:$o"
        else
            cc $CF "$@" -c $f -o $o
        fi
        OBJS="$OBJS $o"
    done
    pcc "$CF" $SRCS
    cc -o git $OBJS -lz

    # http(s) transport: a helper that git runs, linked with everything but git.c and builtin/
    LIBOBJS=
    for o in $OBJS; do
        case $o in obj/git.o|obj/builtin_*) ;; *) LIBOBJS="$LIBOBJS $o" ;; esac
    done
    rm -f libgit.a
    ar rcs libgit.a $LIBOBJS
    HOBJS=
    for f in remote-curl http http-walker; do
        cc $CF -DNO_EXPAT -c $f.c -o obj/$f.o
        HOBJS="$HOBJS obj/$f.o"
    done
    cc -o git-remote-http obj/common-main.o $HOBJS libgit.a -lcurl -lssl -lcrypto -lz
}

package() {
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/share/git-core/templates"
    cp "$srcdir/git-2.47.1/git" "$pkgdir/usr/bin/git"
    chmod 755 "$pkgdir/usr/bin/git"
    mkdir -p "$pkgdir/usr/libexec/git-core"
    for n in git-remote-http git-remote-https; do
        cp "$srcdir/git-2.47.1/git-remote-http" "$pkgdir/usr/libexec/git-core/$n"
        chmod 755 "$pkgdir/usr/libexec/git-core/$n"
    done
}
