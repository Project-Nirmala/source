#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <utime.h>
#include <sys/stat.h>

struct member {
    char *name;
    long date;
    long uid, gid, mode;
    size_t size;
    char *data;
};

static struct member *mem;
static int nmem, capmem;
static int opt_v, opt_c, opt_d;
static const char *prog = "ar";

static void die(const char *msg, const char *arg)
{
    fprintf(stderr, "%s: %s%s%s\n", prog, msg, arg ? ": " : "", arg ? arg : "");
    exit(1);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);

    if (!p)
        die("out of memory", NULL);
    return p;
}

static char *xstrdup(const char *s)
{
    char *p = xmalloc(strlen(s) + 1);

    strcpy(p, s);
    return p;
}

static long field(const char *s, int len, int base)
{
    char tmp[24];
    int n = len < 23 ? len : 23;

    memcpy(tmp, s, (size_t)n);
    tmp[n] = 0;
    return strtol(tmp, NULL, base);
}

static struct member *add_member(void)
{
    if (nmem == capmem) {
        struct member *n;

        capmem = capmem ? capmem * 2 : 16;
        n = xmalloc((size_t)capmem * sizeof(*n));
        if (nmem)
            memcpy(n, mem, (size_t)nmem * sizeof(*n));
        free(mem);
        mem = n;
    }
    memset(&mem[nmem], 0, sizeof(mem[nmem]));
    return &mem[nmem++];
}

static char *read_all(const char *path, size_t *len)
{
    int fd = open(path, O_RDONLY);
    char *buf;
    size_t cap = 65536, n = 0;
    ssize_t r;

    if (fd < 0)
        return NULL;
    buf = xmalloc(cap);
    for (;;) {
        if (n == cap) {
            char *nb = xmalloc(cap * 2);

            memcpy(nb, buf, n);
            free(buf);
            buf = nb;
            cap *= 2;
        }
        r = read(fd, buf + n, cap - n);
        if (r < 0)
            die("read error", path);
        if (r == 0)
            break;
        n += (size_t)r;
    }
    close(fd);
    *len = n;
    return buf;
}

static int load_archive(const char *path)
{
    size_t len, pos = 8;
    char *buf = read_all(path, &len), *names = NULL;
    size_t nameslen = 0;

    if (!buf)
        return 0;
    if (len < 8 || memcmp(buf, "!<arch>\n", 8))
        die("not an archive", path);
    while (pos + 60 <= len) {
        char *h = buf + pos, name[256];
        size_t size = (size_t)field(h + 48, 10, 10), nl;
        char *data = h + 60;
        struct member *m;

        if (memcmp(h + 58, "`\n", 2) || pos + 60 + size > len)
            die("corrupt archive", path);
        memcpy(name, h, 16);
        name[16] = 0;
        pos += 60 + size + (size & 1);
        if (!memcmp(name, "// ", 3)) {
            names = data;
            nameslen = size;
            continue;
        }
        if (!memcmp(name, "/ ", 2) || !memcmp(name, "/SYM64/ ", 8) || !memcmp(name, "__.SYMDEF", 9))
            continue;
        m = add_member();
        if (name[0] == '/' && name[1] >= '0' && name[1] <= '9' && names) {
            size_t off = (size_t)strtol(name + 1, NULL, 10), e = off;

            while (e < nameslen && names[e] != '/' && names[e] != '\n')
                e++;
            nl = e > off ? e - off : 0;
            m->name = xmalloc(nl + 1);
            memcpy(m->name, names + off, nl);
            m->name[nl] = 0;
        } else if (!strncmp(name, "#1/", 3)) {
            nl = (size_t)strtol(name + 3, NULL, 10);
            if (nl > size)
                die("corrupt archive", path);
            m->name = xmalloc(nl + 1);
            memcpy(m->name, data, nl);
            m->name[nl] = 0;
            data += nl;
            size -= nl;
        } else {
            char *e = strchr(name, '/');

            if (e)
                *e = 0;
            else {
                e = name + 15;
                while (e > name && e[-1] == ' ')
                    e--;
                *e = 0;
            }
            m->name = xstrdup(name);
        }
        m->date = field(h + 16, 12, 10);
        m->uid = field(h + 28, 6, 10);
        m->gid = field(h + 34, 6, 10);
        m->mode = field(h + 40, 8, 8);
        m->size = size;
        m->data = xmalloc(size);
        memcpy(m->data, data, size);
    }
    free(buf);
    return 1;
}

static void put_field(char *dst, int width, long val, int base)
{
    char tmp[32];

    memset(dst, ' ', (size_t)width);
    snprintf(tmp, sizeof(tmp), base == 8 ? "%lo" : "%ld", val);
    memcpy(dst, tmp, strlen(tmp) < (size_t)width ? strlen(tmp) : (size_t)width);
}

static void write_archive(const char *path)
{
    char *longnames = NULL;
    size_t lnlen = 0, lncap = 0;
    long *offs = xmalloc((size_t)(nmem + 1) * sizeof(long));
    char tmpname[1024];
    FILE *f;
    int i;

    for (i = 0; i < nmem; i++) {
        size_t nl = strlen(mem[i].name);

        offs[i] = -1;
        if (nl < 16)
            continue;
        if (lnlen + nl + 2 > lncap) {
            char *nb;

            lncap = (lnlen + nl + 2) * 2;
            nb = xmalloc(lncap);
            if (lnlen)
                memcpy(nb, longnames, lnlen);
            free(longnames);
            longnames = nb;
        }
        offs[i] = (long)lnlen;
        memcpy(longnames + lnlen, mem[i].name, nl);
        longnames[lnlen + nl] = '/';
        longnames[lnlen + nl + 1] = '\n';
        lnlen += nl + 2;
    }
    snprintf(tmpname, sizeof(tmpname), "%s.tmp%d", path, (int)getpid());
    f = fopen(tmpname, "wb");
    if (!f)
        die("cannot create", tmpname);
    fwrite("!<arch>\n", 1, 8, f);
    if (lnlen) {
        char h[60];

        memset(h, ' ', 60);
        memcpy(h, "//", 2);
        put_field(h + 48, 10, (long)lnlen, 10);
        memcpy(h + 58, "`\n", 2);
        fwrite(h, 1, 60, f);
        fwrite(longnames, 1, lnlen, f);
        if (lnlen & 1)
            fputc('\n', f);
    }
    for (i = 0; i < nmem; i++) {
        char h[60], nb[32];

        memset(h, ' ', 60);
        if (offs[i] >= 0)
            snprintf(nb, sizeof(nb), "/%ld", offs[i]);
        else
            snprintf(nb, sizeof(nb), "%s/", mem[i].name);
        memcpy(h, nb, strlen(nb));
        put_field(h + 16, 12, opt_d ? 0 : mem[i].date, 10);
        put_field(h + 28, 6, opt_d ? 0 : mem[i].uid, 10);
        put_field(h + 34, 6, opt_d ? 0 : mem[i].gid, 10);
        put_field(h + 40, 8, mem[i].mode, 8);
        put_field(h + 48, 10, (long)mem[i].size, 10);
        memcpy(h + 58, "`\n", 2);
        fwrite(h, 1, 60, f);
        if (mem[i].size)
            fwrite(mem[i].data, 1, mem[i].size, f);
        if (mem[i].size & 1)
            fputc('\n', f);
    }
    if (fflush(f) || ferror(f) || fclose(f))
        die("write error", tmpname);
    if (rename(tmpname, path) < 0)
        die("cannot rename", path);
}

static const char *base_of(const char *p)
{
    const char *s = strrchr(p, '/');

    return s ? s + 1 : p;
}

static int find_member(const char *name)
{
    int i;

    for (i = 0; i < nmem; i++)
        if (!strcmp(mem[i].name, name))
            return i;
    return -1;
}

static int wanted(const char *name, char **files, int nfiles)
{
    int i;

    if (nfiles == 0)
        return 1;
    for (i = 0; i < nfiles; i++)
        if (!strcmp(base_of(files[i]), name))
            return 1;
    return 0;
}

static void do_replace(char **files, int nfiles, int quick)
{
    int i;

    for (i = 0; i < nfiles; i++) {
        struct stat st;
        struct member *m;
        size_t len;
        char *data;
        int idx = quick ? -1 : find_member(base_of(files[i]));

        if (stat(files[i], &st) < 0)
            die("no such file", files[i]);
        data = read_all(files[i], &len);
        if (!data)
            die("cannot read", files[i]);
        if (idx >= 0) {
            free(mem[idx].data);
            m = &mem[idx];
            if (opt_v)
                printf("r - %s\n", files[i]);
        } else {
            m = add_member();
            m->name = xstrdup(base_of(files[i]));
            if (opt_v)
                printf("a - %s\n", files[i]);
        }
        m->date = (long)st.st_mtime;
        m->uid = (long)st.st_uid;
        m->gid = (long)st.st_gid;
        m->mode = (long)(st.st_mode & 07777) | 0100000;
        m->size = len;
        m->data = data;
    }
}

static void do_delete(char **files, int nfiles)
{
    int i, j = 0;

    for (i = 0; i < nmem; i++) {
        if (nfiles && wanted(mem[i].name, files, nfiles)) {
            if (opt_v)
                printf("d - %s\n", mem[i].name);
            free(mem[i].name);
            free(mem[i].data);
            continue;
        }
        mem[j++] = mem[i];
    }
    nmem = j;
}

static void do_list(char **files, int nfiles)
{
    int i;

    for (i = 0; i < nmem; i++) {
        if (!wanted(mem[i].name, files, nfiles))
            continue;
        if (opt_v)
            printf("%c%c%c%c%c%c%c%c%c %ld/%ld %lu %s\n",
                   mem[i].mode & 0400 ? 'r' : '-', mem[i].mode & 0200 ? 'w' : '-',
                   mem[i].mode & 0100 ? 'x' : '-', mem[i].mode & 040 ? 'r' : '-',
                   mem[i].mode & 020 ? 'w' : '-', mem[i].mode & 010 ? 'x' : '-',
                   mem[i].mode & 04 ? 'r' : '-', mem[i].mode & 02 ? 'w' : '-',
                   mem[i].mode & 01 ? 'x' : '-', mem[i].uid, mem[i].gid,
                   (unsigned long)mem[i].size, mem[i].name);
        else
            puts(mem[i].name);
    }
}

static void do_extract(char **files, int nfiles, int to_stdout)
{
    int i;

    for (i = 0; i < nmem; i++) {
        int fd;
        struct utimbuf ut;

        if (!wanted(mem[i].name, files, nfiles))
            continue;
        if (to_stdout) {
            if (opt_v)
                printf("\n<%s>\n\n", mem[i].name);
            fwrite(mem[i].data, 1, mem[i].size, stdout);
            continue;
        }
        if (opt_v)
            printf("x - %s\n", mem[i].name);
        fd = open(mem[i].name, O_WRONLY | O_CREAT | O_TRUNC, (unsigned)(mem[i].mode & 0777));
        if (fd < 0)
            die("cannot create", mem[i].name);
        if (mem[i].size && write(fd, mem[i].data, mem[i].size) != (ssize_t)mem[i].size)
            die("write error", mem[i].name);
        close(fd);
        chmod(mem[i].name, (mode_t)(mem[i].mode & 0777));
        ut.actime = ut.modtime = mem[i].date;
        utime(mem[i].name, &ut);
    }
}

int main(int argc, char **argv)
{
    const char *ops, *archive;
    int op = 0, ai = 1, rewrite = 0, existed;
    int is_ranlib = !strcmp(base_of(argv[0]), "ranlib");

    if (is_ranlib) {
        int i;

        prog = "ranlib";
        for (i = 1; i < argc; i++) {
            if (argv[i][0] == '-')
                continue;
            nmem = 0;
            if (!load_archive(argv[i]))
                die("no such file", argv[i]);
            write_archive(argv[i]);
        }
        return 0;
    }
    if (argc < 3) {
        fputs("usage: ar [-]{dqrtxp}[cDsuv] archive [file ...]\n", stderr);
        return 1;
    }
    ops = argv[ai++];
    if (*ops == '-')
        ops++;
    for (; *ops; ops++) {
        switch (*ops) {
        case 'd': case 'q': case 'r': case 't': case 'x': case 'p':
            if (op)
                die("only one operation may be given", NULL);
            op = *ops;
            break;
        case 'c': opt_c = 1; break;
        case 'v': opt_v = 1; break;
        case 'D': opt_d = 1; break;
        case 's': case 'u': case 'U': case 'S': break;
        default:
            fprintf(stderr, "%s: invalid option -- '%c'\n", prog, *ops);
            return 1;
        }
    }
    if (!op) {
        if (strchr(argv[1], 's')) {
            op = 's';
        } else {
            die("no operation specified", NULL);
        }
    }
    archive = argv[ai++];
    existed = load_archive(archive);
    if (!existed && (op == 't' || op == 'x' || op == 'p' || op == 'd'))
        die("no such file", archive);
    switch (op) {
    case 'r': case 'q':
        if (!existed && !opt_c)
            fprintf(stderr, "%s: creating %s\n", prog, archive);
        do_replace(argv + ai, argc - ai, op == 'q');
        rewrite = 1;
        break;
    case 'd': do_delete(argv + ai, argc - ai); rewrite = 1; break;
    case 't': do_list(argv + ai, argc - ai); break;
    case 'x': do_extract(argv + ai, argc - ai, 0); break;
    case 'p': do_extract(argv + ai, argc - ai, 1); break;
    case 's': rewrite = existed; break;
    }
    if (rewrite)
        write_archive(archive);
    return 0;
}
