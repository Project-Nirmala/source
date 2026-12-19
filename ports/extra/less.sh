pkgname=less
pkgver=668
pkgrel=1
pkgdesc="less pager built from source with a built-in ANSI termcap"
depends="devel"
source="https://archive.ubuntu.com/ubuntu/pool/main/l/less/less_668.orig.tar.gz"
sha256="2819f55564d86d542abbecafd82ff61e819a3eec967faa36cd3e68f1596a44b8"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/less-668"
    : > defs.sed
    for m in HAVE_CONST HAVE_CTYPE_H HAVE_ERRNO HAVE_ERRNO_H HAVE_FCHMOD HAVE_FCNTL_H HAVE_FILENO \
        HAVE_FSYNC HAVE_INTTYPES_H HAVE_LIMITS_H HAVE_LOCALE HAVE_POLL HAVE_POPEN HAVE_POSIX_REGCOMP \
        HAVE_REALPATH HAVE_SIGEMPTYSET HAVE_SIGPROCMASK HAVE_SNPRINTF HAVE_STAT HAVE_STAT_INO \
        HAVE_STDINT_H HAVE_STDIO_H HAVE_STDLIB_H HAVE_STRERROR HAVE_STRINGS_H HAVE_STRING_H \
        HAVE_SYSTEM HAVE_SYS_IOCTL_H HAVE_SYS_STAT_H HAVE_SYS_TYPES_H HAVE_SYS_WAIT_H HAVE_TERMCAP_H \
        HAVE_TERMIOS_FUNCS HAVE_TERMIOS_H HAVE_TIME_H HAVE_TIME_T HAVE_TTYNAME HAVE_UNISTD_H \
        HAVE_UPPER_LOWER HAVE_USLEEP HAVE_VOID HAVE_WCTYPE HAVE_WCTYPE_H STDC_HEADERS; do
        echo "s/^#undef $m\$/#define $m 1/" >> defs.sed
    done
    echo 's/^#undef SECURE_COMPILE$/#define SECURE_COMPILE 0/' >> defs.sed
    echo 's/^#undef EDIT_PGM$/#define EDIT_PGM "vi"/' >> defs.sed
    sed -f defs.sed defines.h.in > defines.h

    cat > termcap.h <<'EOF'
#ifndef NIRMALA_TERMCAP_H
#define NIRMALA_TERMCAP_H
int tgetent(char *buf, const char *name);
int tgetflag(const char *id);
int tgetnum(const char *id);
char *tgetstr(const char *id, char **area);
char *tgoto(const char *cap, int col, int row);
int tputs(const char *str, int affcnt, int (*outc)(int));
#endif
EOF
    cat > ansicap.c <<'EOF'
#include "termcap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct cap {
    const char *id;
    const char *val;
};

static const struct cap strs[] = {
    { "cl", "\033[H\033[2J" },
    { "cm", "\033[%d;%dH" },
    { "ce", "\033[K" },
    { "cd", "\033[J" },
    { "ho", "\033[H" },
    { "cr", "\r" },
    { "al", "\033[L" },
    { "sr", "\033M" },
    { "so", "\033[7m" },
    { "se", "\033[27m" },
    { "us", "\033[4m" },
    { "ue", "\033[24m" },
    { "md", "\033[1m" },
    { "mb", "\033[5m" },
    { "mr", "\033[7m" },
    { "me", "\033[m" },
    { "ti", "\033[?1049h" },
    { "te", "\033[?1049l" },
    { "ku", "\033[A" },
    { "kd", "\033[B" },
    { "kr", "\033[C" },
    { "kl", "\033[D" },
    { "kh", "\033[H" },
    { "kP", "\033[5~" },
    { "kN", "\033[6~" },
    { "kD", "\033[3~" },
    { NULL, NULL }
};

static const char *flags[] = { "am", "bs", "xn", NULL };

int tgetent(char *buf, const char *name)
{
    const char *term = name ? name : getenv("TERM");

    if (term == NULL || *term == '\0' || strcmp(term, "dumb") == 0)
        return 0;
    return 1;
}

int tgetflag(const char *id)
{
    int i;

    for (i = 0; flags[i]; i++)
        if (strcmp(flags[i], id) == 0)
            return 1;
    return 0;
}

int tgetnum(const char *id)
{
    return -1;
}

char *tgetstr(const char *id, char **area)
{
    int i;

    for (i = 0; strs[i].id; i++)
        if (strcmp(strs[i].id, id) == 0)
            return (char *)strs[i].val;
    return NULL;
}

char *tgoto(const char *cap, int col, int row)
{
    static char buf[32];

    snprintf(buf, sizeof buf, "\033[%d;%dH", row + 1, col + 1);
    return buf;
}

int tputs(const char *str, int affcnt, int (*outc)(int))
{
    if (str == NULL)
        return 0;
    while (*str >= '0' && *str <= '9')
        str++;
    if (*str == '.') {
        str++;
        while (*str >= '0' && *str <= '9')
            str++;
    }
    if (*str == '*')
        str++;
    while (*str)
        outc((unsigned char)*str++);
    return 0;
}
EOF
    DEFS="-O2 -D_DEFAULT_SOURCE -I. -DBINDIR=\"/bin\" -DSYSDIR=\"/etc\""
    OBJS=
    SRCS=
    for f in main screen brac ch charset cmdbuf command cvt decode edit evar filename forwback help \
        ifile input jump lesskey_parse line linenum lsystem mark optfunc option opttbl os output pattern position \
        prompt search signal tags ttyin version xbuf ansicap; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o less $OBJS
}

package() {
    cd "$srcdir/less-668"
    mkdir -p "$pkgdir/bin"
    cp less "$pkgdir/bin/less"
    chmod 755 "$pkgdir/bin/less"
}
