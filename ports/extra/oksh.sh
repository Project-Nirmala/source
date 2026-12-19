pkgname=oksh
pkgver=7.8
pkgrel=1
pkgdesc="oksh, the portable OpenBSD ksh with history and line editing, built from source"
depends="devel"
source="https://github.com/ibara/oksh/releases/download/oksh-7.8/oksh-7.8.tar.gz"
sha256="3b30d5a1183b829590cc020d8ab87f22d288e98dc3fdf12feb7159536beaa950"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/oksh-7.8"
    cat > pconfig.h <<'EOF'
#ifndef __dead
#define __dead __attribute__((__noreturn__))
#endif
#define NO_CURSES
#define HAVE_ASPRINTF
#define HAVE_REALLOCARRAY
#define HAVE_ST_MTIM
#define HAVE_STRLCAT
#define HAVE_STRLCPY
#define HAVE_STRTONUM
EOF
    cat > nirmala.h <<'EOF'
#ifndef NIRMALA_H
#define NIRMALA_H
#include <stddef.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/wait.h>
#ifndef WCOREDUMP
#define WCOREDUMP(s) ((s) & 0x80)
#endif
#ifndef PRIi64
#define PRIi64 "ld"
#endif
#ifndef _PATH_DEFPATH
#define _PATH_DEFPATH "/bin:/usr/bin"
#endif
#ifndef _PATH_STDPATH
#define _PATH_STDPATH "/bin:/usr/bin"
#endif
#define _CS_PATH 1
#define _POSIX_VDISABLE 0
#define LOGIN_NAME_MAX 256
#define RUSAGE_SELF 0
#define RUSAGE_CHILDREN (-1)
struct rusage {
    struct timeval ru_utime;
    struct timeval ru_stime;
};
int getrusage(int who, struct rusage *ru);
unsigned alarm(unsigned seconds);
pid_t getpgid(pid_t pid);
pid_t getsid(pid_t pid);
int setgroups(size_t n, const gid_t *list);
int setegid(gid_t gid);
int nice(int inc);
char *strtok_r(char *s, const char *delim, char **save);
#endif
EOF
    cat > nirmala.c <<'EOF'
#include "nirmala.h"
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/times.h>

unsigned alarm(unsigned seconds)
{
    return 0;
}

pid_t getpgid(pid_t pid)
{
    if (pid == 0 || pid == getpid())
        return getpgrp();
    errno = ESRCH;
    return -1;
}

pid_t getsid(pid_t pid)
{
    return getpgid(pid);
}

int setgroups(size_t n, const gid_t *list)
{
    return 0;
}

int setegid(gid_t gid)
{
    return 0;
}

int nice(int inc)
{
    return 0;
}

char *strtok_r(char *s, const char *delim, char **save)
{
    char *end;

    if (s == NULL)
        s = *save;
    s += strspn(s, delim);
    if (*s == '\0') {
        *save = s;
        return NULL;
    }
    end = s + strcspn(s, delim);
    if (*end == '\0') {
        *save = end;
    } else {
        *end = '\0';
        *save = end + 1;
    }
    return s;
}

int getrusage(int who, struct rusage *ru)
{
    struct tms t;
    long hz = sysconf(_SC_CLK_TCK);
    long u, s;

    if (hz <= 0)
        hz = 100;
    times(&t);
    if (who == RUSAGE_CHILDREN) {
        u = t.tms_cutime;
        s = t.tms_cstime;
    } else {
        u = t.tms_utime;
        s = t.tms_stime;
    }
    ru->ru_utime.tv_sec = u / hz;
    ru->ru_utime.tv_usec = (u % hz) * 1000000L / hz;
    ru->ru_stime.tv_sec = s / hz;
    ru->ru_stime.tv_usec = (s % hz) * 1000000L / hz;
    return 0;
}
EOF
    DEFS="-O2 -std=gnu99 -D_DEFAULT_SOURCE -DEMACS -DVI -I. -include nirmala.h"
    OBJS=
    SRCS=
    for f in alloc c_ksh c_sh c_test c_ulimit confstr edit emacs eval exec expr history io issetugid \
        jobs lex mail main misc nirmala path shf siglist signame syn table trap tree tty unvis var version vi vis; do
        SRCS="$SRCS $f.c:$f.o"
        OBJS="$OBJS $f.o"
    done
    pcc "$DEFS" $SRCS
    cc -o oksh $OBJS
}

package() {
    cd "$srcdir/oksh-7.8"
    mkdir -p "$pkgdir/bin"
    cp oksh "$pkgdir/bin/oksh"
    chmod 755 "$pkgdir/bin/oksh"
}
