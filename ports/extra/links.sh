pkgname=links
pkgver=2.8
pkgrel=2
pkgdesc="Links, a text-mode (terminal only, no SSL) web, ftp and gopher browser"
depends="devel zlib bzip2"
source="https://github.com/wcizmowski/links/archive/fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1.tar.gz"
sha256="200798953b63399da8f48c3ecd7663d17fcc80802d929502de0523690dfebdef"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

# Links' own Makefile.am always builds every one of these .c files
# unconditionally and relies on per-platform/per-feature #ifdef guards
# inside each file; files for platforms we are not targeting (BeOS,
# HP-UX, VMS, DJGPP/DOS, OS/2 pmshell) and features we are leaving off
# (G = graphics mode, JS, SSL, PNG/JPEG/TIFF) compile down to empty
# translation units. No autotools/meson/configure is run: config.h
# below is a hand-written stand-in for what `configure` would have
# produced, sized for Nirmala's libc (verified against its headers:
# getaddrinfo, sigprocmask/sigfillset, strerror, nl_langinfo, etc. are
# all present) and tested by compiling this exact file set and config
# on a reference toolchain before being committed here.
build() {
    cd "$srcdir/links-fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1"
    cat > config.h << 'EOF'
#define PACKAGE "links"
#define VERSION "2.8"
#define HAVE_TYPEOF 1
#define HAVE_STDLIB_H_X 1
#define HAVE_SOCKLEN_T 1
#define HAVE_VOLATILE 1
#define HAVE_ERRNO 1
#define C_LITTLE_ENDIAN 1
#define RENAME_OVER_EXISTING_FILES 1
#define HAVE_SIGSETJMP 1
#define HAVE_POW 1
#define HAVE_GETADDRINFO 1
#define SUPPORT_IPV6 1
#define DEBUGLEVEL 0
#define HAVE_ZLIB_H 1
#define HAVE_ZLIB 1
#define HAVE_LIBZ 1
#define HAVE_BZLIB_H 1
#define HAVE_BZIP2 1
#define HAVE_LIBBZ2 1
#define HAVE_UNISTD_H 1
#define HAVE_FCNTL_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_TERMIOS_H 1
#define HAVE_DIRENT_H 1
#define HAVE_PWD_H 1
#define HAVE_GRP_H 1
#define HAVE_LANGINFO_H 1
#define HAVE_LIMITS_H 1
#define HAVE_ARPA_INET_H 1
#define HAVE_STRING_H 1
#define HAVE_ALLOCA_H 1
#define HAVE_STRCASECMP 1
#define HAVE_STRNCASECMP 1
#define HAVE_NL_LANGINFO 1
#define HAVE_SETLOCALE 1
#define HAVE_GETPAGESIZE 1
#define HAVE_GETRLIMIT 1
#define HAVE_SETRLIMIT 1
#define HAVE_SIGACTION 1
#define HAVE_SIGPROCMASK 1
#define HAVE_SIGFILLSET 1
#define HAVE_MKDIR 1
#define HAVE_UTIME 1
#define HAVE_UTIMES 1
#define HAVE_STRFTIME 1
#define HAVE_GETCWD 1
#define HAVE_GETTIMEOFDAY 1
#define HAVE_INET_NTOP 1
#define HAVE_INET_PTON 1
#define HAVE_STRERROR 1
#define HAVE_RAISE 1
#define HAVE_STRTOL 1
#define HAVE_STRTOUL 1
#define HAVE_STRTOD 1
#define HAVE_MEMCPY 1
#define HAVE_MEMMOVE 1
#define HAVE_MEMSET 1
#define HAVE_MEMCMP 1
#define HAVE_STRLEN 1
#define HAVE_STRCMP 1
#define HAVE_STRNCMP 1
#define HAVE_STRCHR 1
#define HAVE_STRSTR 1
#define HAVE_STRCPY 1
#define HAVE_STRRCHR 1
#define HAVE_MEMCHR 1
#define HAVE_STRCSPN 1
#define HAVE_STRDUP 1
EOF
    DEFS="-DHAVE_CONFIG_H -O2 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700"
    SRCS=
    for f in af_unix auth bfu block bookmark cache charsets compress \
             connect cookies data default dip directfb dither dns dos \
             drivers error file finger fn_impl font_inc framebuf ftp \
             gif grx hpux html html_gr html_r html_tbl http https img \
             imgcache jpeg jsint kbd language links_ic listedit lru \
             mailto main memory menu objreq os_dep pmshell png sched \
             select session smb string svgalib terminal tiff types url \
             view view_gr vms x xbm; do
        SRCS="$SRCS $f.c:$f.o"
    done
    pcc "$DEFS" $SRCS
    OBJS=
    for f in af_unix auth bfu block bookmark cache charsets compress \
             connect cookies data default dip directfb dither dns dos \
             drivers error file finger fn_impl font_inc framebuf ftp \
             gif grx hpux html html_gr html_r html_tbl http https img \
             imgcache jpeg jsint kbd language links_ic listedit lru \
             mailto main memory menu objreq os_dep pmshell png sched \
             select session smb string svgalib terminal tiff types url \
             view view_gr vms x xbm; do
        OBJS="$OBJS $f.o"
    done
    cc -o links $OBJS -lz -lbz2 -lm
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/links-fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1/links" "$pkgdir/bin/links"
    chmod 755 "$pkgdir/bin/links"
}
