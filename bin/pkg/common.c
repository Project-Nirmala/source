#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "common.h"
#include "pkgconfig.h"

const char *root = "";
const char *dbdir;
const char *cachedir;
const char *tmpbase;
const char *indexfile;
const char *reposfile;
const char *appindex_url;

static char *lockfile;
static int locked;
static int progress_open;

void
progress(size_t done, size_t total)
{
	static size_t last_pct, last_total;
	char bar[21];
	size_t i, fill, pct;

	if (!total || !verbose() || !isatty(2))
		return;
	if (done > total)
		done = total;
	pct = done * 100 / total;
	if (progress_open && done < total && pct == last_pct && total == last_total)
		return;
	last_pct = pct;
	last_total = total;
	fill = done * 20 / total;
	for (i = 0; i < 20; i++)
		bar[i] = i < fill ? '#' : '-';
	bar[20] = 0;
	fprintf(stderr, "\r     [%s] %lu/%lu", bar, (unsigned long)done, (unsigned long)total);
	fflush(stderr);
	progress_open = 1;
}

void
progress_end(void)
{
	if (progress_open)
		fputc('\n', stderr);
	progress_open = 0;
}

void
die(const char *fmt, ...)
{
	va_list ap;

	progress_end();
	fputs("pkg: ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(1);
}

void
msg(const char *fmt, ...)
{
	va_list ap;

	fputs("==> ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

void *
xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);

	if (!p)
		die("out of memory");
	return p;
}

char *
xstrdup(const char *s)
{
	size_t n = strlen(s) + 1;

	return memcpy(xmalloc(n), s, n);
}

char *
xasprintf(const char *fmt, ...)
{
	va_list ap, ap2;
	int n;
	char *s;

	va_start(ap, fmt);
	va_copy(ap2, ap);
	n = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (n < 0)
		die("format error");
	s = xmalloc((size_t)n + 1);
	vsnprintf(s, (size_t)n + 1, fmt, ap2);
	va_end(ap2);
	return s;
}

void
sv_add(struct strv *s, const char *x)
{
	if (s->n == s->cap) {
		size_t cap = s->cap ? s->cap * 2 : 64;
		char **nv = realloc(s->v, cap * sizeof(*nv));

		if (!nv)
			die("out of memory");
		s->v = nv;
		s->cap = cap;
	}
	s->v[s->n++] = xstrdup(x);
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

void
sv_sort(struct strv *s)
{
	if (s->n > 1)
		qsort(s->v, s->n, sizeof(*s->v), cmp_str);
}

int
sv_find(const struct strv *s, const char *x)
{
	return s->n && bsearch(&x, s->v, s->n, sizeof(*s->v), cmp_str) != NULL;
}

void
sv_split(struct strv *s, const char *text)
{
	const char *p = text, *q;
	char *t;

	while (*p) {
		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p)
			break;
		for (q = p; *q && !isspace((unsigned char)*q); q++)
			;
		t = xasprintf("%.*s", (int)(q - p), p);
		sv_add(s, t);
		free(t);
		p = q;
	}
}

int
sv_has(const struct strv *s, const char *x)
{
	size_t i;

	for (i = 0; i < s->n; i++)
		if (!strcmp(s->v[i], x))
			return 1;
	return 0;
}

void
sv_free(struct strv *s)
{
	size_t i;

	for (i = 0; i < s->n; i++)
		free(s->v[i]);
	free(s->v);
	s->v = NULL;
	s->n = s->cap = 0;
}

void
check_name(const char *name)
{
	if (!*name || strchr(name, '/') || name[0] == '.')
		die("bad package name: %s", name);
}

char *
slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *buf = NULL;
	size_t n = 0, cap = 0, r;

	if (!f)
		return NULL;
	for (;;) {
		if (n + 4097 > cap) {
			cap = cap ? cap * 2 : 8192;
			if (!(buf = realloc(buf, cap)))
				die("out of memory");
		}
		r = fread(buf + n, 1, 4096, f);
		n += r;
		if (r < 4096)
			break;
	}
	fclose(f);
	buf[n] = 0;
	return buf;
}

int
spit(const char *path, const char *data)
{
	FILE *f = fopen(path, "wb");

	if (!f)
		return -1;
	if (fputs(data, f) < 0 || fclose(f) != 0)
		return -1;
	return 0;
}

int
mkdir_p(const char *path)
{
	char *p = xstrdup(path), *s;
	int rc = 0;

	for (s = p + 1; *s; s++) {
		if (*s != '/')
			continue;
		*s = 0;
		if (mkdir(p, 0755) < 0 && errno != EEXIST)
			rc = -1;
		*s = '/';
	}
	if (mkdir(p, 0755) < 0 && errno != EEXIST)
		rc = -1;
	free(p);
	return rc;
}

int
lexists(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

int
is_dir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int
rm_rf(const char *path)
{
	struct stat st;
	DIR *d;
	struct dirent *e;

	if (lstat(path, &st) < 0)
		return 0;
	if (!S_ISDIR(st.st_mode))
		return unlink(path);
	if ((d = opendir(path))) {
		while ((e = readdir(d))) {
			char *c;

			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
				continue;
			c = xasprintf("%s/%s", path, e->d_name);
			rm_rf(c);
			free(c);
		}
		closedir(d);
	}
	return rmdir(path);
}

int
copy_file(const char *src, const char *dst)
{
	FILE *a = fopen(src, "rb"), *b;
	char buf[8192];
	size_t n;

	if (!a)
		return -1;
	if (!(b = fopen(dst, "wb"))) {
		fclose(a);
		return -1;
	}
	while ((n = fread(buf, 1, sizeof(buf), a)) > 0)
		if (fwrite(buf, 1, n, b) != n) {
			fclose(a);
			fclose(b);
			return -1;
		}
	fclose(a);
	return fclose(b);
}

int
same_file(const char *a, const char *b)
{
	struct stat sa, sb;
	char la[4096], lb[4096];
	ssize_t na, nb;
	FILE *fa, *fb;
	int same = 1, ca, cb;

	if (lstat(a, &sa) < 0 || lstat(b, &sb) < 0)
		return 0;
	if (S_ISLNK(sa.st_mode) && S_ISLNK(sb.st_mode)) {
		na = readlink(a, la, sizeof(la));
		nb = readlink(b, lb, sizeof(lb));
		return na >= 0 && na == nb && memcmp(la, lb, (size_t)na) == 0;
	}
	if (!S_ISREG(sa.st_mode) || !S_ISREG(sb.st_mode) || sa.st_size != sb.st_size)
		return 0;
	fa = fopen(a, "rb");
	fb = fopen(b, "rb");
	if (!fa || !fb) {
		if (fa)
			fclose(fa);
		if (fb)
			fclose(fb);
		return 0;
	}
	do {
		ca = fgetc(fa);
		cb = fgetc(fb);
		if (ca != cb)
			same = 0;
	} while (same && ca != EOF);
	fclose(fa);
	fclose(fb);
	return same;
}

static void
walk(const char *base, const char *rel, struct strv *out)
{
	char *dir = *rel ? xasprintf("%s/%s", base, rel) : xstrdup(base);
	DIR *d = opendir(dir);
	struct dirent *e;

	free(dir);
	if (!d)
		return;
	while ((e = readdir(d))) {
		char *r, *full;
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		r = *rel ? xasprintf("%s/%s", rel, e->d_name) : xstrdup(e->d_name);
		full = xasprintf("%s/%s", base, r);
		if (lstat(full, &st) == 0 && S_ISDIR(st.st_mode)) {
			char *dr = xasprintf("%s/", r);

			sv_add(out, dr);
			free(dr);
			walk(base, r, out);
		} else
			sv_add(out, r);
		free(r);
		free(full);
	}
	closedir(d);
}

void
list_manifest(const char *dir, struct strv *out)
{
	walk(dir, "", out);
	sv_sort(out);
}

static int quiet_child;

int
run_quiet(char *const argv[])
{
	int rc;

	quiet_child = 1;
	rc = run(argv);
	quiet_child = 0;
	return rc;
}

int
run(char *const argv[])
{
	pid_t pid = fork();
	int st;

	if (pid < 0)
		return 255;
	if (pid == 0) {
		if (quiet_child) {
			int nul = open("/dev/null", O_WRONLY);

			if (nul >= 0)
				dup2(nul, 1);
		}
		execvp(argv[0], argv);
		fprintf(stderr, "pkg: cannot run %s: %s\n", argv[0], strerror(errno));
		_exit(127);
	}
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR)
			return 255;
	if (WIFEXITED(st))
		return WEXITSTATUS(st);
	return 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
}

int
run_sh(const char *script, const char *a1, const char *a2, const char *a3)
{
	char *argv[8];

	argv[0] = SH;
	argv[1] = "-c";
	argv[2] = (char *)script;
	argv[3] = "pkg";
	argv[4] = (char *)a1;
	argv[5] = (char *)a2;
	argv[6] = (char *)a3;
	argv[7] = NULL;
	return run(argv);
}

char *
capture(char *const argv[])
{
	int p[2], st = -1;
	pid_t pid;
	char *buf = NULL;
	size_t n = 0, cap = 0;
	ssize_t r;

	if (pipe(p) < 0)
		return NULL;
	if ((pid = fork()) < 0)
		return NULL;
	if (pid == 0) {
		dup2(p[1], 1);
		close(p[0]);
		close(p[1]);
		execvp(argv[0], argv);
		_exit(127);
	}
	close(p[1]);
	for (;;) {
		if (n + 4097 > cap) {
			cap = cap ? cap * 2 : 8192;
			if (!(buf = realloc(buf, cap)))
				die("out of memory");
		}
		r = read(p[0], buf + n, 4096);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			break;
		n += (size_t)r;
	}
	close(p[0]);
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR)
			break;
	buf[n] = 0;
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		free(buf);
		return NULL;
	}
	return buf;
}

char *
pkg_strtok_r(char *s, const char *delim, char **save)
{
	char *start;

	if (!s)
		s = *save;
	if (!s)
		return NULL;
	while (*s && strchr(delim, *s))
		s++;
	if (!*s) {
		*save = NULL;
		return NULL;
	}
	start = s;
	while (*s && !strchr(delim, *s))
		s++;
	if (*s) {
		*s = 0;
		*save = s + 1;
	} else
		*save = NULL;
	return start;
}

struct sha_ctx {
	uint32_t h[8];
	uint64_t len;
	unsigned char buf[64];
	size_t used;
};

static const uint32_t K[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void
sha_block(struct sha_ctx *c, const unsigned char *p)
{
	uint32_t w[64], a, b, cc, d, e, f, g, h, t1, t2;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 |
		       (uint32_t)p[i * 4 + 2] << 8 | (uint32_t)p[i * 4 + 3];
	for (i = 16; i < 64; i++) {
		uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);

		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
	e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
	for (i = 0; i < 64; i++) {
		t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
		t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
		h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
	c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void
sha_init(struct sha_ctx *c)
{
	static const uint32_t init[8] = {
		0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
		0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
	};

	memcpy(c->h, init, sizeof(init));
	c->len = 0;
	c->used = 0;
}

static void
sha_update(struct sha_ctx *c, const unsigned char *p, size_t n)
{
	c->len += n;
	while (n) {
		size_t k = 64 - c->used;

		if (k > n)
			k = n;
		memcpy(c->buf + c->used, p, k);
		c->used += k;
		p += k;
		n -= k;
		if (c->used == 64) {
			sha_block(c, c->buf);
			c->used = 0;
		}
	}
}

static void
sha_final(struct sha_ctx *c, char out[65])
{
	unsigned char pad[72];
	uint64_t bits = c->len * 8;
	size_t padn = (c->used < 56) ? 56 - c->used : 120 - c->used;
	int i;

	memset(pad, 0, sizeof(pad));
	pad[0] = 0x80;
	sha_update(c, pad, padn);
	for (i = 0; i < 8; i++)
		pad[i] = (unsigned char)(bits >> (56 - 8 * i));
	sha_update(c, pad, 8);
	for (i = 0; i < 8; i++)
		snprintf(out + i * 8, 9, "%08x", c->h[i]);
}

int
sha256_file(const char *path, char out[65])
{
	FILE *f = fopen(path, "rb");
	struct sha_ctx c;
	unsigned char buf[8192];
	size_t n;

	if (!f)
		return -1;
	sha_init(&c);
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		sha_update(&c, buf, n);
	fclose(f);
	sha_final(&c, out);
	return 0;
}

int fetch_mode;

int
verbose(void)
{
	const char *v = getenv("NIRPKG_VERBOSE");

	return !v || strcmp(v, "0");
}

void
vmsg(const char *fmt, ...)
{
	va_list ap;

	if (!verbose())
		return;
	fputs("  -> ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

static char *
hsize(const char *path)
{
	struct stat st;
	long n;

	if (stat(path, &st))
		return xstrdup("0 B");
	n = (long)st.st_size;
	if (n >= 1048576)
		return xasprintf("%ld.%ld MiB", n / 1048576, n % 1048576 * 10 / 1048576);
	if (n >= 1024)
		return xasprintf("%ld KiB", n / 1024);
	return xasprintf("%ld B", n);
}

int
env_on(const char *name)
{
	const char *v = getenv(name);

	return v && !strcmp(v, "1");
}

static const char *
env_or(const char *name, const char *fallback)
{
	const char *v = getenv(name);

	return v && *v ? v : fallback;
}

static void
load_conf(const char *path)
{
	char *text = slurp(path), *line, *save = NULL;

	for (line = text ? strtok_r(text, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
		char *eq, *v;
		size_t n;

		line += strspn(line, " \t");
		if (*line == '#' || !(eq = strchr(line, '=')))
			continue;
		*eq = 0;
		v = eq + 1;
		n = strlen(v);
		while (n && strchr(" \t\r", v[n - 1]))
			v[--n] = 0;
		if (n > 1 && (*v == '"' || *v == '\'') && v[n - 1] == *v) {
			v[n - 1] = 0;
			v++;
		}
		setenv(line, v, 1);
	}
	free(text);
}

void
pkg_init(void)
{
	root = env_or("NIRPKG_ROOT", "");
	load_conf(env_or("NIRPKG_CONF", xasprintf("%s%s", root, CONFFILE)));
	dbdir = xasprintf("%s%s", root, DBDIR);
	cachedir = xasprintf("%s%s", root, CACHEDIR);
	tmpbase = env_or("NIRPKG_TMP", xasprintf("%s%s", root, TMPBASE));
	indexfile = xasprintf("%s/APPINDEX", dbdir);
	reposfile = env_or("NIRPKG_REPOS", xasprintf("%s%s", root, REPOSFILE));
	appindex_url = env_or("APPINDEX_URL", APPINDEX);
}

void
unlock_db(void)
{
	if (locked) {
		rmdir(lockfile);
		locked = 0;
	}
}

static void
on_signal(int sig)
{
	unlock_db();
	_exit(128 + sig);
}

void
lock_db(void)
{
	if (locked)
		return;
	mkdir_p(dbdir);
	lockfile = xasprintf("%s/lock", dbdir);
	if (mkdir(lockfile, 0755) < 0)
		die("another pkg is running (%s)", lockfile);
	locked = 1;
	atexit(unlock_db);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
}

void
need_root(void)
{
	if (getuid() != 0 && !*root)
		die("must be root");
}

int
confirm(int assume_yes)
{
	char ans[64];

	if (assume_yes || !isatty(0))
		return 1;
	fputs("Proceed? [Y/n] ", stderr);
	if (!fgets(ans, sizeof(ans), stdin))
		die("aborted");
	if (ans[0] == '\n' || ans[0] == 'y' || ans[0] == 'Y')
		return 1;
	die("aborted");
}

static char *
strip_eol(char *s)
{
	size_t n = strlen(s);

	while (n && (s[n - 1] == '\n' || s[n - 1] == '\r'))
		s[--n] = 0;
	return s;
}

int
index_lookup(const char *spec, struct entry *e)
{
	char *text = slurp(indexfile), *line, *save = NULL;
	char *name = xstrdup(spec), *repo = NULL, *at = strchr(name, '@');
	int found = 0;

	if (!text)
		die("no package index, run: pkg -u");
	if (at) {
		*at = 0;
		repo = at + 1;
	}
	for (line = strtok_r(text, "\n", &save); line && !found; line = strtok_r(NULL, "\n", &save)) {
		char *f[5], *tok, *sv2 = NULL;
		int i = 0;

		strip_eol(line);
		for (tok = strtok_r(line, " ", &sv2); tok && i < 5; tok = strtok_r(NULL, " ", &sv2))
			f[i++] = tok;
		if (i < 5 || strcmp(f[0], name))
			continue;
		if (repo && strcmp(f[4], repo))
			continue;
		e->name = xstrdup(f[0]);
		e->url = xstrdup(f[1]);
		e->sum = xstrdup(f[2]);
		e->base = xstrdup(f[3]);
		e->repo = xstrdup(f[4]);
		found = 1;
	}
	free(text);
	free(name);
	return found;
}

int
fetch(const char *url, const char *dest)
{
	char *part = xasprintf("%s.part", dest), *dir = xstrdup(dest), *sl;
	struct stat st;
	int rc = -1;

	if ((sl = strrchr(dir, '/'))) {
		*sl = 0;
		mkdir_p(dir);
	}
	free(dir);
	if (!strncmp(url, "http://", 7) || !strncmp(url, "https://", 8)) {
		char *a[] = { "curl", fetch_mode > 1 && verbose() ? "-fL" : "-fsSL", "--retry", "4", "--retry-delay", "1",
			      "--retry-all-errors", "-o", part, (char *)url, NULL };
		const char *base = strrchr(url, '/') ? strrchr(url, '/') + 1 : url;
		int st;

		if (fetch_mode)
			vmsg("fetching %s", base);
		st = fetch_mode > 1 ? run(a) : run_quiet(a);
		rc = st ? -1 : 0;
	} else if (!strncmp(url, "file://", 7))
		rc = copy_file(url + 7, part);
	else if (url[0] == '/')
		rc = copy_file(url, part);
	if (rc || stat(part, &st) || !st.st_size) {
		unlink(part);
		free(part);
		return -1;
	}
	rc = rename(part, dest);
	if (!rc && fetch_mode && (!strncmp(url, "http://", 7) || !strncmp(url, "https://", 8)))
		vmsg("downloaded %s (%s)", strrchr(url, '/') ? strrchr(url, '/') + 1 : url, hsize(dest));
	free(part);
	return rc;
}

char *
fetch_script(const char *spec, struct entry *e)
{
	char *script, sum[65], *text, *name = xstrdup(spec), *at = strchr(name, '@');

	if (at)
		*at = 0;
	if (!index_lookup(spec, e))
		die("package not found: %s", spec);
	script = xasprintf("%s/scripts/%s-%s.sh", cachedir, e->repo, name);
	if (!strcmp(e->sum, "-") && env_on("NIRPKG_REQUIRE_SUMS"))
		die("%s: repository %s gives no checksum for the build script", name, e->repo);
	{
		int saved = fetch_mode, bad;

		fetch_mode = 0;
		bad = fetch(e->url, script);
		fetch_mode = saved;
		if (bad)
			die("cannot fetch build script for %s", name);
	}
	if (strcmp(e->sum, "-") && (sha256_file(script, sum) || strcmp(sum, e->sum))) {
		unlink(script);
		die("checksum mismatch for %s build script", name);
	}
	text = slurp(script);
	if (!text || (strncmp(text, "pkgname=", 8) && !strstr(text, "\npkgname="))) {
		unlink(script);
		die("invalid build script for %s", name);
	}
	free(text);
	free(name);
	return script;
}

int
recipe_load(const char *script, struct recipe *r)
{
	char *argv[6], *out, *p, **slot[10];
	int i;

	argv[0] = SH;
	argv[1] = "-c";
	argv[2] = ". \"$1\" >/dev/null 2>&1; for v in pkgname pkgver pkgrel pkgdesc depends source sha256 choices resume handle; do "
		  "eval \"printf '%s\\001' \\\"\\${$v:-}\\\"\"; done";
	argv[3] = "pkg";
	argv[4] = (char *)script;
	argv[5] = NULL;
	if (!(out = capture(argv)))
		return -1;
	slot[0] = &r->pkgname;
	slot[1] = &r->pkgver;
	slot[2] = &r->pkgrel;
	slot[3] = &r->pkgdesc;
	slot[4] = &r->depends;
	slot[5] = &r->source;
	slot[6] = &r->sha256;
	slot[7] = &r->choices;
	slot[8] = &r->resume;
	slot[9] = &r->handle;
	p = out;
	for (i = 0; i < 10; i++) {
		char *e = strchr(p, '\001');

		if (!e) {
			*slot[i] = xstrdup("");
			continue;
		}
		*e = 0;
		*slot[i] = xstrdup(p);
		p = e + 1;
	}
	free(out);
	if (!*r->handle)
		r->handle = xstrdup(r->pkgname);
	return 0;
}

char *
recipe_version(const struct recipe *r)
{
	if (!*r->pkgver)
		return NULL;
	return *r->pkgrel ? xasprintf("%s-%s", r->pkgver, r->pkgrel) : xstrdup(r->pkgver);
}

/* "name@repo>=1.2" -> "name@repo" */
char *
dep_name(const char *dep)
{
	return xasprintf("%.*s", (int)strcspn(dep, "<>="), dep);
}

/* Digit runs compare as numbers, everything else byte by byte. */
int
version_cmp(const char *a, const char *b)
{
	while (*a || *b) {
		if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
			char *ea, *eb;
			unsigned long x = strtoul(a, &ea, 10), y = strtoul(b, &eb, 10);

			if (x != y)
				return x < y ? -1 : 1;
			a = ea;
			b = eb;
		} else if (*a != *b)
			return (unsigned char)*a < (unsigned char)*b ? -1 : 1;
		else {
			a++;
			b++;
		}
	}
	return 0;
}

int
dep_satisfied(const char *dep, const char *ver)
{
	const char *op = dep + strcspn(dep, "<>="), *want;
	char *v;
	int c, eq;

	if (!*op)
		return 1;
	eq = op[1] == '=';
	want = op + 1 + eq;
	if (!*want)
		die("bad dependency: %s", dep);
	if (!ver || !strcmp(ver, "adopted"))
		return 0;
	v = xstrdup(ver);
	/* without a release in the constraint, ignore the package release */
	if (!strchr(want, '-') && strrchr(v, '-'))
		*strrchr(v, '-') = 0;
	c = version_cmp(v, want);
	free(v);
	if (*op == '>')
		return c > 0 || (eq && c == 0);
	if (*op == '<')
		return c < 0 || (eq && c == 0);
	return c == 0;
}

int
is_installed(const char *pkg)
{
	char *p = xasprintf("%s/installed/%s", dbdir, pkg);
	int r = is_dir(p);

	free(p);
	return r;
}

char *
installed_ver(const char *pkg)
{
	char *p = xasprintf("%s/installed/%s/version", dbdir, pkg), *v = slurp(p);

	free(p);
	if (v)
		strip_eol(v);
	return v;
}

char *
installed_handle(const char *pkg)
{
	char *p = xasprintf("%s/installed/%s/handle", dbdir, pkg), *h = slurp(p);

	free(p);
	if (h)
		h[strcspn(h, "\r\n")] = 0;
	if (h && *h)
		return h;
	free(h);
	return xstrdup(pkg);
}

char *
handle_owner(const char *handle)
{
	char *p = xasprintf("%s/installed", dbdir), *owner = NULL;
	DIR *d = opendir(p);
	struct dirent *e;

	free(p);
	while (d && !owner && (e = readdir(d))) {
		char *h;

		if (e->d_name[0] == '.')
			continue;
		h = installed_handle(e->d_name);
		if (!strcmp(h, handle))
			owner = xstrdup(e->d_name);
		free(h);
	}
	if (d)
		closedir(d);
	return owner;
}
