#include <glob.h>
#include <fnmatch.h>
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct gstate {
    char **v;
    size_t n, cap;
    int flags;
    int (*errfunc)(const char *, int);
};

static int has_magic(const char *s, int flags)
{
    for (; *s; s++) {
        if (*s == '\\' && !(flags & GLOB_NOESCAPE) && s[1]) {
            s++;
            continue;
        }
        if (*s == '*' || *s == '?' || *s == '[')
            return 1;
    }
    return 0;
}

static void unescape(char *dst, const char *src, size_t n, int flags)
{
    size_t i;

    for (i = 0; i < n && *src; i++, src++) {
        if (*src == '\\' && !(flags & GLOB_NOESCAPE) && i + 1 < n && src[1]) {
            src++;
            i++;
        }
        *dst++ = *src;
    }
    *dst = 0;
}

static int push(struct gstate *g, char *s)
{
    if (g->n == g->cap) {
        size_t cap = g->cap ? g->cap * 2 : 16;
        char **nv = realloc(g->v, cap * sizeof(char *));

        if (!nv) {
            free(s);
            return GLOB_NOSPACE;
        }
        g->v = nv;
        g->cap = cap;
    }
    g->v[g->n++] = s;
    return 0;
}

static char *join(const char *a, size_t alen, const char *b, size_t blen, int slash)
{
    char *p = malloc(alen + blen + 2);

    if (!p)
        return 0;
    memcpy(p, a, alen);
    memcpy(p + alen, b, blen);
    if (slash)
        p[alen + blen++] = '/';
    p[alen + blen] = 0;
    return p;
}

static int is_dir(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && (st.st_mode & 0170000) == 0040000;
}

static int add_match(struct gstate *g, char *path)
{
    if (g->flags & GLOB_MARK) {
        size_t n = strlen(path);

        if (n && path[n - 1] != '/' && is_dir(path)) {
            char *m = join(path, n, "", 0, 1);

            free(path);
            if (!m)
                return GLOB_NOSPACE;
            path = m;
        }
    }
    return push(g, path);
}

static int expand(struct gstate *g, const char *prefix, const char *pat)
{
    size_t plen = strlen(prefix), clen, skip;
    const char *rest;
    char *comp, *next;
    int r = 0, last, trail;

    for (clen = 0; pat[clen] && pat[clen] != '/'; clen++) {
        if (pat[clen] == '\\' && !(g->flags & GLOB_NOESCAPE) && pat[clen + 1])
            clen++;
    }
    rest = pat + clen;
    for (skip = 0; rest[skip] == '/'; skip++)
        ;
    last = rest[skip] == 0;
    trail = last && skip > 0;

    comp = malloc(clen + 1);
    if (!comp)
        return GLOB_NOSPACE;
    memcpy(comp, pat, clen);
    comp[clen] = 0;

    if (clen == 0) {
        free(comp);
        if (last)
            return plen ? push(g, strdup(prefix)) : 0;
        return expand(g, prefix, rest + skip);
    }

    if (!has_magic(comp, g->flags)) {
        char *lit = malloc(clen + 1);
        struct stat st;

        if (!lit) {
            free(comp);
            return GLOB_NOSPACE;
        }
        unescape(lit, comp, clen, g->flags);
        next = join(prefix, plen, lit, strlen(lit), !last || trail);
        free(lit);
        free(comp);
        if (!next)
            return GLOB_NOSPACE;
        if (last) {
            if (lstat(next, &st) != 0 || (trail && !is_dir(next))) {
                free(next);
                return 0;
            }
            return add_match(g, next);
        }
        r = expand(g, next, rest + skip);
        free(next);
        return r;
    }

    {
        DIR *d = opendir(*prefix ? prefix : ".");
        struct dirent *e;
        int fnm = (g->flags & GLOB_NOESCAPE ? FNM_NOESCAPE : 0) | (g->flags & GLOB_PERIOD ? 0 : FNM_PERIOD);

        if (!d) {
            int err = errno;

            free(comp);
            if ((g->errfunc && g->errfunc(prefix, err)) || (g->flags & GLOB_ERR))
                return GLOB_ABORTED;
            return 0;
        }
        while ((e = readdir(d)) != 0) {
            size_t nlen = strlen(e->d_name);

            if (comp[0] != '.' && !(g->flags & GLOB_PERIOD) && e->d_name[0] == '.')
                continue;
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
                if (!last || trail)
                    continue;
                if (comp[0] != '.' && !(g->flags & GLOB_PERIOD))
                    continue;
            }
            if (fnmatch(comp, e->d_name, fnm) != 0)
                continue;
            next = join(prefix, plen, e->d_name, nlen, !last || trail);
            if (!next) {
                r = GLOB_NOSPACE;
                break;
            }
            if (last && trail && !is_dir(next)) {
                free(next);
            } else if (last) {
                r = add_match(g, next);
            } else {
                if (is_dir(next))
                    r = expand(g, next, rest + skip);
                free(next);
            }
            if (r)
                break;
        }
        closedir(d);
        free(comp);
        return r;
    }
}

static int cmp(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

int glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob)
{
    struct gstate g;
    size_t offs = (flags & GLOB_DOOFFS) ? pglob->gl_offs : 0, old = 0, i;
    char **pv;
    int r;

    g.v = 0;
    g.n = 0;
    g.cap = 0;
    g.flags = flags;
    g.errfunc = errfunc;

    if (!(flags & GLOB_APPEND)) {
        pglob->gl_pathc = 0;
        pglob->gl_pathv = 0;
        if (!(flags & GLOB_DOOFFS))
            pglob->gl_offs = 0;
    } else {
        old = pglob->gl_pathc;
    }

    if (*pattern == '/')
        r = expand(&g, "/", pattern + 1);
    else
        r = expand(&g, "", pattern);

    if (r == 0 && g.n == 0) {
        if (flags & GLOB_NOCHECK) {
            char *copy = strdup(pattern);

            if (!copy)
                r = GLOB_NOSPACE;
            else
                r = push(&g, copy);
        } else {
            r = GLOB_NOMATCH;
        }
    }
    if (r) {
        for (i = 0; i < g.n; i++)
            free(g.v[i]);
        free(g.v);
        return r;
    }
    if (!(flags & GLOB_NOSORT) && g.n > 1)
        qsort(g.v, g.n, sizeof(char *), cmp);

    pv = realloc(pglob->gl_pathv, (offs + old + g.n + 1) * sizeof(char *));
    if (!pv) {
        for (i = 0; i < g.n; i++)
            free(g.v[i]);
        free(g.v);
        return GLOB_NOSPACE;
    }
    if (!(flags & GLOB_APPEND)) {
        for (i = 0; i < offs; i++)
            pv[i] = 0;
    }
    for (i = 0; i < g.n; i++)
        pv[offs + old + i] = g.v[i];
    pv[offs + old + g.n] = 0;
    free(g.v);
    pglob->gl_pathv = pv;
    pglob->gl_pathc = old + g.n;
    return 0;
}

void globfree(glob_t *pglob)
{
    size_t i;

    if (!pglob->gl_pathv)
        return;
    for (i = 0; i < pglob->gl_pathc; i++)
        free(pglob->gl_pathv[pglob->gl_offs + i]);
    free(pglob->gl_pathv);
    pglob->gl_pathv = 0;
    pglob->gl_pathc = 0;
}
