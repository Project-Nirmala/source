pkgname=vi
pkgver=050325
pkgrel=1
pkgdesc="Traditional vi and ex (Heirloom ex-vi) with a built-in ANSI termcap"
depends="devel"
source="https://github.com/n-t-roff/heirloom-ex-vi/archive/3f1e9786d249d18012600ae21175eb3521579402.tar.gz"
sha256="abfe5736f8204d59451b629b7ac10c1143090a2f9b06001edc458394faa4c65d"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/heirloom-ex-vi-3f1e9786d249d18012600ae21175eb3521579402"
    cat > ansicap.c <<'EOT'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libterm/libterm.h"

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
    { "al", "\033[L" },
    { "dl", "\033[M" },
    { "sr", "\033M" },
    { "up", "\033[A" },
    { "do", "\n" },
    { "nd", "\033[C" },
    { "le", "\b" },
    { "bc", "\b" },
    { "cr", "\r" },
    { "so", "\033[7m" },
    { "se", "\033[27m" },
    { "us", "\033[4m" },
    { "ue", "\033[24m" },
    { "md", "\033[1m" },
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
    if (buf)
        *buf = '\0';
    return 1;
}

int tgetflag(char *id)
{
    int i;

    for (i = 0; flags[i]; i++)
        if (strncmp(flags[i], id, 2) == 0)
            return 1;
    return 0;
}

int tgetnum(char *id)
{
    if (strncmp(id, "co", 2) == 0)
        return 80;
    if (strncmp(id, "li", 2) == 0)
        return 24;
    return -1;
}

char *tgetstr(char *id, char **area)
{
    int i;

    for (i = 0; strs[i].id; i++)
        if (strncmp(strs[i].id, id, 2) == 0)
            return (char *)strs[i].val;
    return NULL;
}

char *tgoto(char *cap, int col, int row)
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

short ospeed;
char PC;
char *UP;
char *BC;

void *poolsbrk(long n)
{
    return NULL;
}
EOT
    DEFS="-O2 -std=gnu99 -include stddef.h -include stdint.h -D_DEFAULT_SOURCE -DLISPCODE -DCHDIR -DFASTTAG -DVMUNIX -DBIT8 -DUXRE -I./libuxre -I. -DPRESERVEDIR=\"/var/preserve\" -DLIBEXECDIR=\"/usr/libexec\""
    SRCS=
    OBJS=
    for f in ex ex_addr ex_cmds ex_cmds2 ex_cmdsub ex_data ex_extern ex_get ex_io ex_put ex_re ex_set ex_subr \
        ex_tagio ex_temp ex_tty ex_unix ex_v ex_vadj ex_vget ex_vmain ex_voper ex_vops ex_vops2 ex_vops3 \
        ex_vput ex_vwind ex_version printf ansicap; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    for f in _collelem _collmult bracket regcomp regdfa regerror regexec regfree regnfa regparse stubs; do
        SRCS="$SRCS libuxre/$f.c:u_$f.o"
        OBJS="$OBJS u_$f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o ex $OBJS
}

package() {
    cd "$srcdir/heirloom-ex-vi-3f1e9786d249d18012600ae21175eb3521579402"
    mkdir -p "$pkgdir/bin"
    cp ex "$pkgdir/bin/ex"
    chmod 755 "$pkgdir/bin/ex"
    for n in vi view edit vedit; do
        ln -sf ex "$pkgdir/bin/$n"
    done
}
