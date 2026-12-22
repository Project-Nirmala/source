pkgname=gmake
pkgver=4.3
pkgrel=1
pkgdesc="GNU Make built from source"
depends="devel"
source="dist/make-dfsg-4.3.tar.gz dist/gmake-nirmala-4.3.tar.gz"
sha256="be4c17542578824e745f83bcd2a9ba264206187247cb6a5f5df99b0a9d1f9047 4eaf8a343781a6af1b1a5a1ecfe7484bd3162c5895281aea73711ceff23932d5"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/make-dfsg-4.3"
    mkdir -p gnu obj
    cp lib/glob.in.h gnu/glob.h
    cp lib/fnmatch.in.h gnu/fnmatch.h
    # nircc miscompiles bitfields (static initializers, enum sign), so drop the widths
    for f in src/*.c src/*.h; do
        sed -e 's/\(unsigned int  *[a-z_0-9]*\) *: *[0-9][0-9]*;/\1;/' \
            -e 's/ *ENUM_BITFIELD *([0-9]*);/;/' "$f" > "$f.n"
        mv "$f.n" "$f"
    done
    : > src/config.h
    for m in HAVE_ALLOCA HAVE_ALLOCA_H HAVE_ATEXIT HAVE_DIRENT_H HAVE_DUP HAVE_DUP2 HAVE_FCNTL_H \
        HAVE_FDOPEN HAVE_FORK HAVE_WORKING_FORK HAVE_GETCWD HAVE_GETGROUPS HAVE_GETRLIMIT HAVE_SETRLIMIT \
        HAVE_GETTIMEOFDAY HAVE_INTTYPES_H HAVE_ISATTY HAVE_LIMITS_H HAVE_LSTAT HAVE_MEMRCHR HAVE_MKSTEMP \
        HAVE_PIPE HAVE_READLINK HAVE_REALPATH HAVE_SA_RESTART HAVE_SETVBUF HAVE_SIGACTION HAVE_STDINT_H \
        HAVE_STDLIB_H HAVE_STPCPY HAVE_STRCASECMP HAVE_STRDUP HAVE_STRNCASECMP HAVE_STRNDUP HAVE_STRSIGNAL HAVE_STRING_H \
        HAVE_STRINGS_H HAVE_STRUCT_DIRENT_D_TYPE HAVE_SYS_PARAM_H HAVE_SYS_RESOURCE_H HAVE_SYS_STAT_H \
        HAVE_SYS_TIME_H HAVE_SYS_TYPES_H HAVE_SYS_WAIT_H HAVE_TTYNAME HAVE_UMASK HAVE_UNISTD_H \
        HAVE_WAITPID STDC_HEADERS MAKE_SYMLINKS; do
        echo "#define $m 1" >> src/config.h
    done
    cat >> src/config.h <<'EOF2'
#define FILE_TIMESTAMP_HI_RES 1
#define ST_MTIM_NSEC st_mtim.tv_nsec
#define MAKE_HOST "x86_64-unknown-nirmala"
#define PACKAGE "make"
#define PACKAGE_NAME "GNU Make"
#define PACKAGE_BUGREPORT "bug-make@gnu.org"
#define PACKAGE_VERSION "4.3"
#define VERSION "4.3"
#define NO_OUTPUT_SYNC 1
#define PATH_SEPARATOR_CHAR ':'
#define RETSIGTYPE void
#define SCCS_GET "get"
EOF2
    DEFS="-O2 -D_DEFAULT_SOURCE -DHAVE_CONFIG_H -Dgetopt=gnu_getopt -Doptarg=gnu_optarg -Doptind=gnu_optind -Dopterr=gnu_opterr -Doptopt=gnu_optopt -Ignu -Isrc -DLIBDIR=\"/usr/lib\" -DINCLUDEDIR=\"/usr/include\" -DLOCALEDIR=\"/usr/share/locale\""
    OBJS=
    SRCS=
    for f in ar arscan commands default dir expand file function getopt getopt1 implicit job load \
        guile loadapi main misc output read remake rule signame strcache variable version vpath hash \
        remote-stub posixos; do
        SRCS="$SRCS src/$f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    for f in glob fnmatch loadavg; do
        SRCS="$SRCS ../gmake-nirmala/$f.c:obj/$f.o"
        OBJS="$OBJS obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o gmake $OBJS
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/make-dfsg-4.3/gmake" "$pkgdir/bin/gmake"
    chmod 755 "$pkgdir/bin/gmake"
}
