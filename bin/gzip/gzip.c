#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "zlib.h"

#define BUFSZ 65536

static int opt_c, opt_d, opt_f, opt_k, opt_q, opt_t, opt_v, level = 6, status;
static const char *prog = "gzip";

static void fail(const char *name, const char *msg)
{
    if (!opt_q)
        fprintf(stderr, "%s: %s: %s\n", prog, name, msg);
    if (status < 1)
        status = 1;
}

static void warn_only(const char *name, const char *msg)
{
    if (!opt_q)
        fprintf(stderr, "%s: %s: %s\n", prog, name, msg);
    if (status < 2)
        status = 2;
}

static int has_suffix(const char *s, const char *suf)
{
    size_t n = strlen(s), m = strlen(suf);

    return n > m && !strcmp(s + n - m, suf);
}

static char *strip_suffix(const char *name)
{
    static const char *sufs[] = { ".gz", "-gz", ".z", "-z", "_z", ".Z", NULL };
    size_t n = strlen(name);
    char *out;
    int i;

    if (has_suffix(name, ".tgz") || has_suffix(name, ".taz")) {
        out = malloc(n + 1);
        if (!out)
            return NULL;
        memcpy(out, name, n - 3);
        strcpy(out + n - 3, "tar");
        return out;
    }
    for (i = 0; sufs[i]; i++) {
        if (has_suffix(name, sufs[i])) {
            out = malloc(n + 1);
            if (!out)
                return NULL;
            memcpy(out, name, n - strlen(sufs[i]));
            out[n - strlen(sufs[i])] = 0;
            return out;
        }
    }
    return NULL;
}

static int write_all(int fd, const char *buf, size_t n)
{
    while (n) {
        ssize_t w = write(fd, buf, n);

        if (w < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        buf += w;
        n -= (size_t)w;
    }
    return 0;
}

static int do_compress(int in, gzFile out, const char *name)
{
    char *buf = malloc(BUFSZ);
    int rc = 0;

    if (!buf) {
        fail(name, "out of memory");
        return -1;
    }
    for (;;) {
        ssize_t n = read(in, buf, BUFSZ);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            fail(name, strerror(errno));
            rc = -1;
            break;
        }
        if (n == 0)
            break;
        if (gzwrite(out, buf, (unsigned)n) != (int)n) {
            fail(name, "write error");
            rc = -1;
            break;
        }
    }
    free(buf);
    return rc;
}

static int do_decompress(gzFile in, int out, const char *name)
{
    char *buf = malloc(BUFSZ);
    int rc = 0, err;

    if (!buf) {
        fail(name, "out of memory");
        return -1;
    }
    for (;;) {
        int n = gzread(in, buf, BUFSZ);

        if (n >= 0 && gzdirect(in)) {
            fail(name, "not in gzip format");
            rc = -1;
            break;
        }
        if (n < 0) {
            const char *m = gzerror(in, &err);

            fail(name, err == Z_ERRNO ? strerror(errno) : (m && *m ? m : "not in gzip format"));
            rc = -1;
            break;
        }
        if (n == 0) {
            const char *m = gzerror(in, &err);

            if (err < 0) {
                fail(name, err == Z_BUF_ERROR ? "unexpected end of file" : (m && *m ? m : "invalid compressed data"));
                rc = -1;
            }
            break;
        }
        if (out >= 0 && write_all(out, buf, (size_t)n) < 0) {
            fail(name, strerror(errno));
            rc = -1;
            break;
        }
    }
    free(buf);
    return rc;
}

static void copy_meta(const char *dst, const struct stat *st)
{
    struct timeval tv[2];

    chmod(dst, st->st_mode & 07777);
    tv[0].tv_sec = st->st_atime;
    tv[0].tv_usec = 0;
    tv[1].tv_sec = st->st_mtime;
    tv[1].tv_usec = 0;
    utimes(dst, tv);
}

static int open_out(const char *path)
{
    int flags = O_WRONLY | O_CREAT | O_TRUNC;

    if (!opt_f)
        flags |= O_EXCL;
    return open(path, flags, 0600);
}

static void run_stdin(void)
{
    char mode[8];

    if (opt_d || opt_t) {
        gzFile in = gzdopen(dup(0), "rb");
        int rc;

        if (!in) {
            fail("stdin", "cannot open");
            return;
        }
        rc = do_decompress(in, opt_t ? -1 : 1, "stdin");
        gzclose(in);
        (void)rc;
    } else {
        gzFile out;

        snprintf(mode, sizeof(mode), "wb%d", level);
        out = gzdopen(dup(1), mode);
        if (!out) {
            fail("stdout", "cannot open");
            return;
        }
        do_compress(0, out, "stdin");
        if (gzclose(out) != Z_OK)
            fail("stdout", "write error");
    }
}

static void run_file(const char *name)
{
    struct stat st;
    char *target = NULL, mode[8];
    int rc;

    if (stat(name, &st) < 0) {
        fail(name, strerror(errno));
        return;
    }
    if (!S_ISREG(st.st_mode)) {
        warn_only(name, "not a regular file -- ignored");
        return;
    }
    if (opt_d || opt_t) {
        gzFile in = gzopen(name, "rb");
        int fd = -1;

        if (!in) {
            fail(name, strerror(errno));
            return;
        }
        if (opt_t) {
            rc = do_decompress(in, -1, name);
            gzclose(in);
            if (opt_v && rc == 0)
                fprintf(stderr, "%s:\tOK\n", name);
            return;
        }
        if (opt_c) {
            rc = do_decompress(in, 1, name);
            gzclose(in);
            return;
        }
        target = strip_suffix(name);
        if (!target) {
            gzclose(in);
            warn_only(name, "unknown suffix -- ignored");
            return;
        }
        fd = open_out(target);
        if (fd < 0) {
            fail(target, errno == EEXIST ? "already exists" : strerror(errno));
            gzclose(in);
            free(target);
            return;
        }
        rc = do_decompress(in, fd, name);
        gzclose(in);
        close(fd);
        if (rc < 0) {
            unlink(target);
            free(target);
            return;
        }
        copy_meta(target, &st);
        if (!opt_k)
            unlink(name);
        free(target);
        return;
    }
    if (opt_c) {
        gzFile out;
        int in = open(name, O_RDONLY);

        if (in < 0) {
            fail(name, strerror(errno));
            return;
        }
        snprintf(mode, sizeof(mode), "wb%d", level);
        out = gzdopen(dup(1), mode);
        if (!out) {
            close(in);
            fail("stdout", "cannot open");
            return;
        }
        do_compress(in, out, name);
        close(in);
        if (gzclose(out) != Z_OK)
            fail("stdout", "write error");
        return;
    }
    if (has_suffix(name, ".gz") || has_suffix(name, ".tgz")) {
        warn_only(name, "already has .gz suffix -- unchanged");
        return;
    }
    {
        size_t n = strlen(name);
        int in = open(name, O_RDONLY);
        gzFile out;

        if (in < 0) {
            fail(name, strerror(errno));
            return;
        }
        target = malloc(n + 4);
        if (!target) {
            close(in);
            fail(name, "out of memory");
            return;
        }
        memcpy(target, name, n);
        strcpy(target + n, ".gz");
        {
            int fd = open_out(target);

            if (fd < 0) {
                fail(target, errno == EEXIST ? "already exists" : strerror(errno));
                close(in);
                free(target);
                return;
            }
            snprintf(mode, sizeof(mode), "wb%d", level);
            out = gzdopen(fd, mode);
            if (!out) {
                close(fd);
                close(in);
                unlink(target);
                free(target);
                fail(name, "cannot open output");
                return;
            }
        }
        rc = do_compress(in, out, name);
        close(in);
        if (gzclose(out) != Z_OK)
            rc = -1;
        if (rc < 0) {
            unlink(target);
            free(target);
            return;
        }
        copy_meta(target, &st);
        if (opt_v) {
            struct stat os;

            if (stat(target, &os) == 0 && st.st_size > 0)
                fprintf(stderr, "%s:\t%.1f%% -- replaced with %s\n", name,
                        100.0 * (double)(st.st_size - os.st_size) / (double)st.st_size, target);
        }
        if (!opt_k)
            unlink(name);
        free(target);
    }
}

static void usage(void)
{
    fprintf(stderr, "usage: %s [-cdfhkqtv123456789] [file ...]\n", prog);
    exit(1);
}

int main(int argc, char **argv)
{
    int i, files = 0, noopts = 0;
    const char *base = strrchr(argv[0], '/');

    prog = base ? base + 1 : argv[0];
    if (!strcmp(prog, "gunzip") || !strcmp(prog, "uncompress"))
        opt_d = 1;
    if (!strcmp(prog, "zcat")) {
        opt_d = 1;
        opt_c = 1;
    }
    for (i = 1; i < argc; i++) {
        char *a = argv[i];

        if (noopts || a[0] != '-' || !a[1])
            continue;
        if (!strcmp(a, "--")) {
            noopts = 1;
            continue;
        }
        if (a[1] == '-') {
            if (!strcmp(a, "--decompress") || !strcmp(a, "--uncompress"))
                opt_d = 1;
            else if (!strcmp(a, "--stdout") || !strcmp(a, "--to-stdout"))
                opt_c = 1;
            else if (!strcmp(a, "--force"))
                opt_f = 1;
            else if (!strcmp(a, "--keep"))
                opt_k = 1;
            else if (!strcmp(a, "--quiet") || !strcmp(a, "--silent"))
                opt_q = 1;
            else if (!strcmp(a, "--test"))
                opt_t = 1;
            else if (!strcmp(a, "--verbose"))
                opt_v = 1;
            else if (!strcmp(a, "--fast"))
                level = 1;
            else if (!strcmp(a, "--best"))
                level = 9;
            else
                usage();
            argv[i] = NULL;
            continue;
        }
        for (a++; *a; a++) {
            switch (*a) {
            case 'c': opt_c = 1; break;
            case 'd': opt_d = 1; break;
            case 'f': opt_f = 1; break;
            case 'k': opt_k = 1; break;
            case 'q': opt_q = 1; break;
            case 't': opt_t = 1; break;
            case 'v': opt_v = 1; break;
            case 'n': case 'N': case 'r': case 'S': break;
            case 'h': usage(); break;
            default:
                if (*a >= '1' && *a <= '9')
                    level = *a - '0';
                else
                    usage();
            }
        }
        argv[i] = NULL;
    }
    noopts = 0;
    for (i = 1; i < argc; i++) {
        if (!argv[i])
            continue;
        if (!noopts && !strcmp(argv[i], "--")) {
            noopts = 1;
            continue;
        }
        files++;
        if (!strcmp(argv[i], "-") && !noopts)
            run_stdin();
        else
            run_file(argv[i]);
    }
    if (!files)
        run_stdin();
    return status;
}
