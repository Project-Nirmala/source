pkgname=mandoc
pkgver=1.14.6
pkgrel=1
pkgdesc="mandoc man page toolset (mandoc, man, apropos, whatis, makewhatis, demandoc, soelim) built from source"
depends="devel zlib less"
source="dist/mandoc-1.14.6.tar.gz"
sha256="8bf0d570f01e70a6e124884088870cbed7537f36328d512909eb10cd53179d9c"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/mandoc-1.14.6"
    cat > config.h <<'EOF2'
#include <sys/types.h>
#include <stdarg.h>
#include <stdio.h>

#define MAN_CONF_FILE "/etc/man.conf"
#define MANPATH_BASE "/usr/share/man"
#define MANPATH_DEFAULT "/usr/share/man"
#define OSENUM MANDOC_OS_OTHER
#define UTF8_LOCALE "C.UTF-8"
#define EFTYPE EINVAL

#define HAVE_DIRENT_NAMLEN 0
#define HAVE_ENDIAN 0
#define HAVE_ERR 0
#define HAVE_FTS 0
#define HAVE_FTS_COMPARE_CONST 0
#define HAVE_GETLINE 0
#define HAVE_GETSUBOPT 0
#define HAVE_ISBLANK 0
#define HAVE_LESS_T 1
#define HAVE_MKDTEMP 0
#define HAVE_MKSTEMPS 0
#define HAVE_NTOHL 1
#define HAVE_PLEDGE 0
#define HAVE_PROGNAME 0
#define HAVE_REALLOCARRAY 0
#define HAVE_RECALLOCARRAY 0
#define HAVE_REWB_BSD 0
#define HAVE_REWB_SYSV 1
#define HAVE_SANDBOX_INIT 0
#define HAVE_STRCASESTR 0
#define HAVE_STRINGLIST 0
#define HAVE_STRLCAT 0
#define HAVE_STRLCPY 0
#define HAVE_STRNDUP 0
#define HAVE_STRPTIME 1
#define HAVE_STRSEP 0
#define HAVE_STRTONUM 0
#define HAVE_SYS_ENDIAN 0
#define HAVE_VASPRINTF 0
#define HAVE_WCHAR 1
#define HAVE_OHASH 0
#define NEED_XPG4_2 0

#define BINM_APROPOS "apropos"
#define BINM_CATMAN "catman"
#define BINM_MAKEWHATIS "makewhatis"
#define BINM_MAN "man"
#define BINM_SOELIM "soelim"
#define BINM_WHATIS "whatis"
#define BINM_PAGER "less"

extern void err(int, const char *, ...);
extern void errx(int, const char *, ...);
extern void warn(const char *, ...);
extern void warnx(const char *, ...);
extern ssize_t getline(char **, size_t *, FILE *);
extern int getsubopt(char **, char * const *, char **);
extern int isblank(int);
extern char *mkdtemp(char *);
extern int mkstemps(char *, int);
extern const char *getprogname(void);
extern void setprogname(const char *);
extern void *reallocarray(void *, size_t, size_t);
extern void *recallocarray(void *, size_t, size_t, size_t);
extern char *strcasestr(const char *, const char *);
extern size_t strlcat(char *, const char *, size_t);
extern size_t strlcpy(char *, const char *, size_t);
extern char *strndup(const char *, size_t);
extern char *strsep(char **, const char *);
extern long long strtonum(const char *, long long, long long, const char **);
extern int vasprintf(char **, const char *, va_list);
EOF2
    DEFS="-O2 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700 -I."
    COMPAT="compat_err compat_fts compat_getline compat_getsubopt compat_isblank compat_mkdtemp compat_mkstemps compat_ohash compat_progname compat_reallocarray compat_recallocarray compat_strcasestr compat_stringlist compat_strlcat compat_strlcpy compat_strndup compat_strsep compat_strtonum compat_vasprintf"
    LIB="man man_macro man_validate att lib mdoc mdoc_argv mdoc_macro mdoc_state mdoc_validate st eqn roff roff_validate tbl tbl_data tbl_layout tbl_opts arch chars mandoc mandoc_aux mandoc_msg mandoc_ohash mandoc_xr msec preconv read tag"
    MAIN="eqn_html html man_html mdoc_html roff_html tbl_html eqn_term man_term mdoc_term roff_term term term_ascii term_ps term_tab term_tag tbl_term dbm dbm_map mansearch dba dba_array dba_read dba_write mandocdb main manpath mdoc_man mdoc_markdown out tree"
    mkdir -p obj
    SRCS=
    for f in $COMPAT $LIB $MAIN demandoc soelim; do
        SRCS="$SRCS $f.c:obj/$f.o"
    done
    pcc "$DEFS" $SRCS
    rm -f libcompat.a libmandoc.a
    CO=
    for f in $COMPAT; do CO="$CO obj/$f.o"; done
    LO=
    for f in $LIB; do LO="$LO obj/$f.o"; done
    MO=
    for f in $MAIN; do MO="$MO obj/$f.o"; done
    ar rcs libcompat.a $CO
    ar rcs libmandoc.a $LO
    cc -o mandoc $MO libmandoc.a libcompat.a -lz
    cc -o demandoc obj/demandoc.o libmandoc.a libcompat.a -lz
    cc -o soelim obj/soelim.o libcompat.a
}

package() {
    cd "$srcdir/mandoc-1.14.6"
    M="$pkgdir/usr/share/man"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/sbin" "$M/man1" "$M/man5" "$M/man7" "$M/man8"
    cp mandoc demandoc soelim "$pkgdir/bin/"
    chmod 755 "$pkgdir/bin/mandoc" "$pkgdir/bin/demandoc" "$pkgdir/bin/soelim"
    ln -s mandoc "$pkgdir/bin/man"
    ln -s mandoc "$pkgdir/bin/apropos"
    ln -s mandoc "$pkgdir/bin/whatis"
    ln -s ../../bin/mandoc "$pkgdir/usr/sbin/makewhatis"
    cp mandoc.1 demandoc.1 soelim.1 man.1 apropos.1 "$M/man1/"
    ln -s apropos.1 "$M/man1/whatis.1"
    cp man.conf.5 mandoc.db.5 "$M/man5/"
    cp man.7 mdoc.7 roff.7 eqn.7 tbl.7 mandoc_char.7 "$M/man7/"
    cp makewhatis.8 "$M/man8/"
}
