#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"

static char *
meta_get(const char *text, const char *key)
{
	char *copy = xstrdup(text), *line, *save = NULL, *res = NULL;
	size_t kl = strlen(key);

	for (line = strtok_r(copy, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		if (!strncmp(line, key, kl) && line[kl] == '=') {
			res = xstrdup(line + kl + 1);
			break;
		}
	free(copy);
	return res ? res : xstrdup("");
}

static void
read_manifest(const char *pkg, struct strv *out)
{
	char *p = xasprintf("%s/installed/%s/manifest", dbdir, pkg), *text = slurp(p), *line, *save = NULL;

	free(p);
	if (!text)
		return;
	for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		sv_add(out, line);
	free(text);
}

static void
others_manifest(const char *self, struct strv *out)
{
	char *p = xasprintf("%s/installed", dbdir);
	DIR *d = opendir(p);
	struct dirent *e;

	free(p);
	if (!d)
		return;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.' && strcmp(e->d_name, self))
			read_manifest(e->d_name, out);
	closedir(d);
	sv_sort(out);
}

static int
ends_slash(const char *s)
{
	size_t n = strlen(s);

	return n && s[n - 1] == '/';
}

static void
put(const char *dir, const char *name, const char *val)
{
	char *p = xasprintf("%s/%s", dir, name), *t = xasprintf("%s\n", val);

	spit(p, t);
	free(p);
	free(t);
}

static int
is_config(const char *f)
{
	return !strncmp(f, "etc/", 4) && strncmp(f, "etc/ssl/", 8) && strcmp(f, "etc/release");
}

/* Keep edited config files. The shipped copy goes to <file>.pkgnew. */
static void
keep_configs(const char *pkg, const char *stage, const struct strv *fresh)
{
	size_t i;

	for (i = 0; i < fresh->n; i++) {
		const char *f = fresh->v[i];
		char *live, *staged, *orig, *dir, *next;
		int keep;

		if (ends_slash(f) || !is_config(f))
			continue;
		live = xasprintf("%s/%s", root, f);
		staged = xasprintf("%s/%s", stage, f);
		orig = xasprintf("%s/installed/%s/pristine/%s", dbdir, pkg, f);
		keep = lexists(live) && !same_file(live, staged) &&
		    !(lexists(orig) && same_file(live, orig));
		dir = xstrdup(orig);
		*strrchr(dir, '/') = 0;
		mkdir_p(dir);
		if (copy_file(staged, orig))
			die("cannot save %s", orig);
		if (keep) {
			next = xasprintf("%s.pkgnew", staged);
			if (rename(staged, next))
				die("cannot keep /%s", f);
			msg("kept your /%s, new version is /%s.pkgnew", f, f);
		}
		free(live);
		free(staged);
		free(orig);
		free(dir);
	}
}

/* The installer's ESP is partition 1 of the root disk; Limine boots from it. */
static const char esp_script[] =
	"set -e\n"
	"dev=\n"
	"while read -r name size start flag rest; do [ \"$flag\" = root ] && dev=$name; done <<E\n"
	"$(lsblk)\n"
	"E\n"
	"case $dev in nvme*p*) esp=/dev/${dev%p*}p1 ;; sd?*|vd?*) esp=/dev/${dev%%[0-9]*}1 ;; *) exit 2 ;; esac\n"
	"t=/tmp/esp.$$; mkdir -p $t; trap 'rm -rf $t' EXIT\n"
	"fat $esp cat /limine.conf > $t/conf\n"
	"fat $esp cat /boot/nirmala > $t/old\n"
	"cmp -s $t/old \"$1\" && exit 0\n"
	"fat $esp put $t/old /boot/nirmala.old\n"
	"if ! grep -q nirmala.old $t/conf; then\n"
	"  { cat $t/conf; printf '\\n/NirmalaSYS (previous kernel)\\n'\n"
	"    sed -n '/^\\/NirmalaSYS$/,/cmdline:/{/^ /s|/boot/nirmala$|/boot/nirmala.old|;/^ /p;}' $t/conf; } > $t/new\n"
	"  fat $esp put $t/new /limine.conf\n"
	"fi\n"
	"fat $esp put \"$1\" /boot/nirmala\n"
	"fat $esp cat /boot/nirmala > $t/check\n"
	"cmp -s $t/check \"$1\"\n";

static void
update_boot(void)
{
	char *k;

	if (*root && strcmp(root, "/"))
		return;
	k = xasprintf("%s/usr/share/nirmala/boot/nirmala", root);
	if (run_sh(esp_script, k, "", ""))
		die("kernel NOT written to the boot partition; do not reboot, retry: pkg -i nirmala-kernel");
	msg("boot partition updated, previous kernel kept in the boot menu");
}

static void
add_one(const char *artifact, int force)
{
	char *mp = xasprintf("%s.meta", artifact), *meta = slurp(mp);
	char *pkg, *ver, *repo, *script, *depends, *handle, *stage, *errf, *err, *dir, *body;
	struct strv fresh = { 0 }, others = { 0 }, mine = { 0 }, stale = { 0 };
	size_t i;
	int bad = 0;

	if (!meta)
		die("missing metadata for %s", artifact);
	pkg = meta_get(meta, "pkg");
	ver = meta_get(meta, "ver");
	repo = meta_get(meta, "repo");
	script = meta_get(meta, "script");
	depends = meta_get(meta, "depends");
	handle = meta_get(meta, "handle");
	check_name(pkg);
	stage = xasprintf("%s/add.%s.%ld", tmpbase, pkg, (long)getpid());
	rm_rf(stage);
	mkdir_p(stage);
	if (run_sh("gzip -dc \"$1\" 2>/dev/null | tar -x -p -C \"$2\" -f - 2>/dev/null", artifact, stage, ""))
		die("cannot unpack %s", artifact);
	list_manifest(stage, &fresh);
	if (!fresh.n)
		die("%s: package is empty", pkg);
	others_manifest(pkg, &others);
	if (is_installed(pkg))
		read_manifest(pkg, &mine);
	sv_sort(&mine);
	for (i = 0; i < fresh.n; i++) {
		const char *f = fresh.v[i];
		char *live, *staged;

		if (ends_slash(f))
			continue;
		if (sv_find(&others, f)) {
			fprintf(stderr, "pkg: conflict: /%s is owned by another package\n", f);
			bad = 1;
			continue;
		}
		live = xasprintf("%s/%s", root, f);
		staged = xasprintf("%s/%s", stage, f);
		if (lexists(live) && !sv_find(&mine, f) && !same_file(live, staged)) {
			fprintf(stderr, "pkg: conflict: /%s exists and is not owned by a package\n", f);
			bad = 1;
		}
		free(live);
		free(staged);
	}
	if (bad && !force)
		die("refusing to install %s (use -f to override)", pkg);
	keep_configs(pkg, stage, &fresh);
	mkdir_p(*root ? root : "/");
	errf = xasprintf("%s.err", stage);
	run_sh("tar -c -C \"$1\" -f - . | tar -x -p -C \"$2\" -f - 2>\"$3\"", stage, *root ? root : "/", errf);
	if ((err = slurp(errf))) {
		char *line, *save = NULL;

		for (line = strtok_r(err, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
			if (!strstr(line, "Directory not empty") && !strstr(line, "remove .: Invalid"))
				fprintf(stderr, "%s\n", line);
		free(err);
	}
	unlink(errf);
	for (i = 0; i < fresh.n; i++) {
		char *live;

		if (ends_slash(fresh.v[i]))
			continue;
		live = xasprintf("%s/%s", root, fresh.v[i]);
		if (!lexists(live))
			die("install failed: /%s is missing", fresh.v[i]);
		free(live);
	}
	for (i = 0; i < mine.n; i++)
		if (!sv_find(&fresh, mine.v[i]) && !is_config(mine.v[i]))
			sv_add(&stale, mine.v[i]);
	for (i = stale.n; i > 0; i--) {
		char *live = xasprintf("%s/%s", root, stale.v[i - 1]);

		if (ends_slash(stale.v[i - 1]))
			rmdir(live);
		else
			unlink(live);
		free(live);
	}
	dir = xasprintf("%s/installed/%s", dbdir, pkg);
	mkdir_p(dir);
	body = xstrdup("");
	for (i = 0; i < fresh.n; i++) {
		char *t = xasprintf("%s%s\n", body, fresh.v[i]);

		free(body);
		body = t;
	}
	{
		char *m = xasprintf("%s/manifest", dir);

		spit(m, body);
		free(m);
		m = xasprintf("%s/build", dir);
		copy_file(script, m);
		free(m);
	}
	put(dir, "version", ver);
	put(dir, "depends", depends);
	put(dir, "handle", handle);
	put(dir, "repo", repo);
	free(body);
	free(dir);
	vmsg("installed %lu entries", (unsigned long)fresh.n);
	msg("installed %s %s", pkg, ver);
	if (!strcmp(pkg, "nirmala-kernel"))
		update_boot();
	rm_rf(stage);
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
		die("usage: pkgadd [-f] <artifact.tar.gz>...");
	need_root();
	lock_db();
	mkdir_p(tmpbase);
	for (; i < argc; i++)
		add_one(argv[i], force);
	return 0;
}
