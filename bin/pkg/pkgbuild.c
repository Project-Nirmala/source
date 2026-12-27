#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "common.h"
#include "pkgconfig.h"

static char *work;
static int keep;

static void
cleanup(void)
{
	if (work && !keep)
		rm_rf(work);
}

static int
count_run(const char *script, const char *a1, const char *a2, const char *a3, size_t total, size_t *count)
{
	char *argv[] = { SH, "-c", (char *)script, "pkg", (char *)a1, (char *)a2, (char *)a3, NULL };
	char buf[4096];
	ssize_t r, i;
	pid_t pid;
	int p[2], st;

	*count = 0;
	if (pipe(p) < 0 || (pid = fork()) < 0)
		die("cannot run %s", SH);
	if (pid == 0) {
		dup2(p[1], 1);
		close(p[0]);
		close(p[1]);
		execvp(argv[0], argv);
		_exit(127);
	}
	close(p[1]);
	while ((r = read(p[0], buf, sizeof(buf))) > 0) {
		for (i = 0; i < r; i++)
			*count += buf[i] == '\n';
		progress(*count, total);
	}
	close(p[0]);
	if (waitpid(pid, &st, 0) < 0 || !WIFEXITED(st))
		return 255;
	return WEXITSTATUS(st);
}

static int
unpack(const char *decomp, const char *file, const char *dest, const char *errfile)
{
	char *list = xasprintf("%s 2>/dev/null | tar -t -f - 2>/dev/null", decomp);
	char *script = xasprintf("%s 2>/dev/null | tar -x -p -v -C \"$2\" -f - 2>\"$3\"", decomp);
	size_t total = 0, done;
	int rc;

	if (verbose() && isatty(2))
		count_run(list, file, "", "", 0, &total);
	rc = count_run(script, file, dest, errfile, total, &done);
	progress_end();
	free(list);
	free(script);
	return rc;
}

static void
extract(const char *file, const char *dest, const char *errfile)
{
	const char *decomp;
	char *err, *line, *save = NULL;
	int rc, real = 0, skipped = 0;

	if (strstr(file, ".tar.gz") || strstr(file, ".tgz"))
		decomp = "gzip -dc \"$1\"";
	else if (strstr(file, ".tar.bz2") || strstr(file, ".tbz2"))
		decomp = "bzip2 -dc \"$1\"";
	else if (strstr(file, ".tar.zst"))
		decomp = "zstd -dc \"$1\"";
	else if (strstr(file, ".tar"))
		decomp = "cat \"$1\"";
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
	if (!unpack(decomp, file, dest, errfile))
		return;
	if (!(err = slurp(errfile)))
		die("extract failed: %s", file);
	for (line = strtok_r(err, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		if (!strstr(line, "File name too long"))
			real = 1;
		else
			skipped++;
	free(err);
	if (!real && skipped)
		vmsg("skipped %d entries with names longer than the filesystem limit", skipped);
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
			vmsg("cloning %s", u + 0);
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
		if (lexists(f))
			vmsg("cached %s", base);
		else {
			vmsg("downloading %s", base);
			fetch_mode = 2;
			if (fetch(url, f))
				die("cannot download %s", s);
			fetch_mode = 0;
		}
		if (i >= sums.n)
			die("missing sha256 for %s", s);
		if (sha256_file(f, sum) || strcmp(sum, sums.v[i])) {
			unlink(f);
			die("checksum mismatch: %s", base);
		}
		vmsg("verified %s", base);
		vmsg("extracting %s", base);
		extract(f, dest, errf);
		unlink(errf);
		if (env_on("NIRPKG_NOCACHE"))
			unlink(f);
		free(f);
		free(url);
	}
	free(dest);
	free(errf);
}

static void
run_build(const char *runsh, const char *name)
{
	char *logfile = xasprintf("%s/build-%s.log", cachedir, name), *st = xasprintf("%s/status", work), *code, *cmd;
	char *a[] = { SH, "-c", NULL, NULL };

	mkdir_p(cachedir);
	if (verbose())
		cmd = xasprintf("{ %s '%s' 2>&1; echo $? > '%s'; } | tee '%s' | while IFS= read -r l; do "
				"case $l in \"@@ \"*) echo \"  -> ${l#@@ }\" >&2 ;; *) printf '%%s\\n' \"$l\" >&2 ;; esac; done",
				SH, runsh, st, logfile);
	else
		cmd = xasprintf("{ %s '%s' 2>&1; echo $? > '%s'; } > '%s'", SH, runsh, st, logfile);
	a[2] = cmd;
	run(a);
	code = slurp(st);
	if (!code || *code != '0') {
		if (!verbose())
			run_sh("tail -n 25 \"$1\" | sed -e '/^@@ /d' >&2", logfile, "", "");
		die("build failed: %s (full log: %s)", name, logfile);
	}
	unlink(logfile);
}

static void
build_one(const char *spec, int force)
{
	struct entry e;
	struct recipe r;
	char *script, *ver, *bin, *meta, *c, *env, *tag, *name = xstrdup(spec), sum[65];
	char *pkgdir, *srcdir, *ok, *seen;
	int resumed = 0;

	name[strcspn(name, "@")] = 0;
	check_name(name);
	script = fetch_script(spec, &e);
	if (recipe_load(script, &r))
		die("cannot read build script for %s", name);
	if (!(ver = recipe_version(&r)))
		die("%s: pkgver not set", name);
	choices_resolve(name, r.choices, 0, &env, &tag);
	bin = xasprintf("%s/bin/%s-%s%s.tar.gz", cachedir, name, ver, tag);
	keep = !strcmp(r.resume, "1");
	work = keep ? xasprintf("%s/%s-%s%s.resume", tmpbase, name, ver, tag)
		    : xasprintf("%s/%s.%ld", tmpbase, name, (long)getpid());
	pkgdir = xasprintf("%s/pkg", work);
	srcdir = xasprintf("%s/src", work);
	ok = xasprintf("%s/sources.ok", work);
	if (sha256_file(script, sum))
		die("cannot read %s", script);
	if (keep && (seen = slurp(ok)) && !strcmp(seen, sum)) {
		resumed = 1;
		rm_rf(pkgdir);
	} else
		rm_rf(work);
	mkdir_p(srcdir);
	mkdir_p(pkgdir);
	if (lexists(bin) && !force && !env_on("NIRPKG_REBUILD") && !strstr(env, "export CONFIGURE='1'"))
		msg("using cached binary %s %s", name, ver);
	else {
		char *runsh = xasprintf("%s/run.sh", work), *bd = xasprintf("%s/bin", cachedir);
		char *part = xasprintf("%s.part", bin), *body, *jx = xstrdup("");
		const char *j = getenv("NIRPKG_JOBS");
		struct strv mf = { 0 };

		msg("building %s %s", name, ver);
		if (resumed)
			msg("resuming previous build of %s", name);
		else {
			get_sources(&r, &e);
			spit(ok, sum);
		}
		if (j && *j && strspn(j, "0123456789") == strlen(j) && atol(j) >= 1)
			jx = atol(j) > 1 ? xasprintf("JOBS='%s'\nMAKEFLAGS='-j%s'\nexport JOBS MAKEFLAGS\n", j, j)
					 : xasprintf("JOBS='%s'\nexport JOBS\n", j);
		body = xasprintf(
			"set -e\nsrcdir='%s'\npkgdir='%s'\nDESTDIR='%s'\nconfdir='%s%s'\n"
			"export srcdir pkgdir DESTDIR confdir\n%s%s. '%s'\ncd \"$srcdir\"\n"
			"if command -v build >/dev/null 2>&1; then echo '@@ build'; %s\nbuild; set +x; fi\ncd \"$srcdir\"\n"
			"command -v package >/dev/null 2>&1 || { echo 'pkg: %s has no package()' >&2; exit 1; }\n"
			"echo '@@ package'\n%s\npackage\n",
			srcdir, pkgdir, pkgdir, root, CONFDIR, jx, env, script,
			env_on("NIRPKG_TRACE") ? "set -x" : ":", name,
			env_on("NIRPKG_TRACE") ? "set -x" : ":");
		spit(runsh, body);
		run_build(runsh, name);
		list_manifest(pkgdir, &mf);
		if (!mf.n)
			die("%s: package is empty", name);
		unlink(xasprintf("%s/usr/share/info/dir", pkgdir));
		mkdir_p(bd);
		if (run_sh("tar -c -C \"$1\" -f - . | gzip -c > \"$2\"", pkgdir, part, "") || rename(part, bin))
			die("cannot create %s", bin);
	}
	for (c = r.depends; *c; c++)
		if (*c == '\n' || *c == '\r')
			*c = ' ';
	meta = xasprintf("pkg=%s\nver=%s\nrepo=%s\nscript=%s\ndepends=%s\nhandle=%s\n",
			 name, ver, e.repo, script, r.depends, r.handle);
	spit(xasprintf("%s.meta", bin), meta);
	printf("%s %s %s\n", name, ver, bin);
	fflush(stdout);
	rm_rf(work);
	free(work);
	work = NULL;
	keep = 0;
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
