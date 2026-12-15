#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "common.h"
#include "config.h"

static char *work;

static void
cleanup(void)
{
	if (work)
		rm_rf(work);
}

static void
extract(const char *file, const char *dest, const char *errfile)
{
	const char *script;
	char *err, *line, *save = NULL;
	int rc, real = 0;

	if (strstr(file, ".tar.gz") || strstr(file, ".tgz"))
		script = "gzip -dc \"$1\" 2>/dev/null | tar -x -C \"$2\" -f - 2>\"$3\"";
	else if (strstr(file, ".tar.bz2") || strstr(file, ".tbz2"))
		script = "bzip2 -dc \"$1\" 2>/dev/null | tar -x -C \"$2\" -f - 2>\"$3\"";
	else if (strstr(file, ".tar.zst"))
		script = "zstd -dc \"$1\" 2>/dev/null | tar -x -C \"$2\" -f - 2>\"$3\"";
	else if (strstr(file, ".tar"))
		script = "tar -x -C \"$2\" -f \"$1\" 2>\"$3\"";
	else {
		char *dst = xasprintf("%s/%s", dest, strrchr(file, '/') ? strrchr(file, '/') + 1 : file);
		size_t n = strlen(dst);

		if (n > 3 && !strcmp(dst + n - 3, ".gz")) {
			dst[n - 3] = 0;
			rc = run_sh("gzip -dc \"$1\" > \"$2\"", file, dst, "");
		} else
			rc = copy_file(file, dst) ? 1 : 0;
		free(dst);
		if (rc)
			die("extract failed: %s", file);
		return;
	}
	if (!run_sh(script, file, dest, errfile))
		return;
	if (!(err = slurp(errfile)))
		die("extract failed: %s", file);
	for (line = strtok_r(err, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		if (!strstr(line, "File name too long"))
			real = 1;
	free(err);
	if (real) {
		err = slurp(errfile);
		fputs(err ? err : "", stderr);
		free(err);
		die("extract failed: %s", file);
	}
}

static void
get_sources(const struct recipe *r, const struct entry *e)
{
	struct strv srcs = { 0 }, sums = { 0 };
	char *dest = xasprintf("%s/src", work), *errf = xasprintf("%s/tar.err", work);
	size_t i;

	sv_split(&srcs, r->source);
	sv_split(&sums, r->sha256);
	for (i = 0; i < srcs.n; i++) {
		const char *s = srcs.v[i], *base = strrchr(s, '/') ? strrchr(s, '/') + 1 : s;
		char *url, *f, sum[65];

		if (!strncmp(s, "git+", 4)) {
			char *u = xstrdup(s + 4), *ref = strchr(u, '#'), *name, *d;
			char *a[10];
			int n = 0;

			if (ref)
				*ref++ = 0;
			name = strrchr(u, '/') ? strrchr(u, '/') + 1 : u;
			d = xasprintf("%s/%s", dest, name);
			if (strlen(d) > 4 && !strcmp(d + strlen(d) - 4, ".git"))
				d[strlen(d) - 4] = 0;
			a[n++] = "git";
			a[n++] = "clone";
			a[n++] = "-q";
			a[n++] = "--depth";
			a[n++] = "1";
			if (ref) {
				a[n++] = "--branch";
				a[n++] = ref;
			}
			a[n++] = u;
			a[n++] = d;
			a[n] = NULL;
			if (run(a))
				die("git clone failed: %s", u);
			free(u);
			free(d);
			continue;
		}
		if (!strncmp(s, "http://", 7) || !strncmp(s, "https://", 8) || !strncmp(s, "file://", 7) || s[0] == '/')
			url = xstrdup(s);
		else
			url = xasprintf("%s/%s", e->base, s);
		f = xasprintf("%s/sources/%s", cachedir, base);
		if (!lexists(f) && fetch(url, f))
			die("cannot download %s", s);
		if (i >= sums.n)
			die("missing sha256 for %s", s);
		if (sha256_file(f, sum) || strcmp(sum, sums.v[i])) {
			unlink(f);
			die("checksum mismatch: %s", base);
		}
		extract(f, dest, errf);
		unlink(errf);
		free(f);
		free(url);
	}
	free(dest);
	free(errf);
}

static void
build_one(const char *spec, int force)
{
	struct entry e;
	struct recipe r;
	char *script, *ver, *bin, *meta, *mpath, *c, *name = xstrdup(spec), *at = strchr(name, '@');

	if (at)
		*at = 0;
	check_name(name);
	script = fetch_script(spec, &e);
	if (recipe_load(script, &r))
		die("cannot read build script for %s", name);
	if (!(ver = recipe_version(&r)))
		die("%s: pkgver not set", name);
	bin = xasprintf("%s/bin/%s-%s.tar.gz", cachedir, name, ver);
	work = xasprintf("%s/%s.%ld", tmpbase, name, (long)getpid());
	rm_rf(work);
	{
		char *s = xasprintf("%s/src", work), *p = xasprintf("%s/pkg", work);

		mkdir_p(s);
		mkdir_p(p);
		free(s);
		free(p);
	}
	if (lexists(bin) && !force)
		msg("using cached binary %s %s", name, ver);
	else {
		char *runsh = xasprintf("%s/run.sh", work), *pkgdir = xasprintf("%s/pkg", work);
		char *srcdir = xasprintf("%s/src", work), *bd = xasprintf("%s/bin", cachedir);
		char *part = xasprintf("%s.part", bin), *body, *info, *a[3], *jx;
		struct strv mf = { 0 };

		msg("building %s %s", name, ver);
		get_sources(&r, &e);
		{
			const char *j = getenv("NIRPKG_JOBS");

			if (j && *j && strspn(j, "0123456789") == strlen(j) && atol(j) >= 1)
				jx = atol(j) > 1 ? xasprintf("JOBS='%s'\nMAKEFLAGS='-j%s'\nexport JOBS MAKEFLAGS\n", j, j)
				                 : xasprintf("JOBS='%s'\nexport JOBS\n", j);
			else
				jx = xstrdup("");
		}
		body = xasprintf(
			"exec >&2\nset -e\nsrcdir='%s'\npkgdir='%s'\nDESTDIR='%s'\nconfdir='%s%s'\n"
			"export srcdir pkgdir DESTDIR confdir\n%s. '%s'\ncd \"$srcdir\"\n"
			"if command -v build >/dev/null 2>&1; then build; fi\ncd \"$srcdir\"\n"
			"command -v package >/dev/null 2>&1 || { echo 'pkg: %s has no package()' >&2; exit 1; }\n"
			"package\n",
			srcdir, pkgdir, pkgdir, root, CONFDIR, jx, script, name);
		spit(runsh, body);
		a[0] = SH;
		a[1] = runsh;
		a[2] = NULL;
		if (run(a))
			die("build failed: %s", name);
		list_manifest(pkgdir, &mf);
		if (!mf.n)
			die("%s: package is empty", name);
		info = xasprintf("%s/usr/share/info/dir", pkgdir);
		unlink(info);
		mkdir_p(bd);
		if (run_sh("tar -c -C \"$1\" -f - . | gzip -c > \"$2\"", pkgdir, part, ""))
			die("cannot create %s", part);
		rename(part, bin);
	}
	for (c = r.depends; *c; c++)
		if (*c == '\n' || *c == '\r')
			*c = ' ';
	meta = xasprintf("pkg=%s\nver=%s\nrepo=%s\nscript=%s\ndepends=%s\n", name, ver, e.repo, script, r.depends);
	mpath = xasprintf("%s.meta", bin);
	spit(mpath, meta);
	printf("%s %s %s\n", name, ver, bin);
	fflush(stdout);
	rm_rf(work);
	free(work);
	work = NULL;
}

int
main(int argc, char *argv[])
{
	int i = 1, force = 0;

	pkg_init();
	if (argc > 1 && !strcmp(argv[1], "-f")) {
		force = 1;
		i++;
	}
	if (i >= argc)
		die("usage: pkgbuild [-f] <pkg>...");
	need_root();
	lock_db();
	atexit(cleanup);
	for (; i < argc; i++)
		build_one(argv[i], force);
	return 0;
}
