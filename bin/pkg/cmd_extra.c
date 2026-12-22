#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cmds.h"
#include "pkgconfig.h"

static void
ensure_index(void)
{
	char *ua[] = { "-u", NULL };

	if (!lexists(indexfile))
		cmd_update(1, ua);
}

int
cmd_build(int argc, char **argv, int with_deps)
{
	struct strv todo = { 0 };
	char *name, *ver, *art;
	int i;
	size_t k;

	if (argc < 2)
		die("usage: pkg %s <pkg>...", with_deps ? "download" : "build");
	need_root();
	ensure_index();
	if (with_deps)
		resolve_plan(0, argc - 1, argv + 1, &todo);
	else
		for (i = 1; i < argc; i++)
			sv_add(&todo, argv[i]);
	for (k = 0; k < todo.n; k++) {
		build_pkg(todo.v[k], &name, &ver, &art);
		if (with_deps)
			printf("%s %s %s\n", name, ver, art);
		else
			msg("binary: %s", art);
		fflush(stdout);
	}
	return 0;
}

int
cmd_configure(int argc, char **argv)
{
	int i;

	if (argc < 2)
		die("usage: pkg configure <pkg>...");
	if (!isatty(0))
		die("configure needs a terminal");
	need_root();
	ensure_index();
	lock_db();
	for (i = 1; i < argc; i++) {
		struct entry e;
		struct recipe r;
		char *name = xstrdup(argv[i]), *env, *tag;

		name[strcspn(name, "@")] = 0;
		check_name(name);
		if (recipe_load(fetch_script(argv[i], &e), &r))
			die("cannot read build script for %s", name);
		if (!*r.choices) {
			msg("%s has no build options", name);
			continue;
		}
		choices_resolve(name, r.choices, 1, &env, &tag);
		msg("saved options for %s, apply them with: pkg install %s", name, name);
	}
	unlock_db();
	return 0;
}

int
cmd_sums(int argc, char **argv)
{
	char sum[65];
	int i, rc = 0;

	for (i = 1; i < argc; i++)
		if (sha256_file(argv[i], sum)) {
			fprintf(stderr, "pkg: cannot read %s\n", argv[i]);
			rc = 1;
		} else
			printf("%s  %s\n", sum, argv[i]);
	return rc;
}

static char *
repo_url(const char *name)
{
	char *text = slurp(reposfile), *line, *save = NULL, *res = NULL;

	if (!strcmp(name, "main"))
		return xstrdup(appindex_url);
	for (line = text ? strtok_r(text, "\n", &save) : NULL; line && !res; line = strtok_r(NULL, "\n", &save)) {
		struct strv f = { 0 };

		sv_split(&f, line);
		if (f.n >= 2 && f.v[0][0] != '#' && !strcmp(f.v[0], name))
			res = xstrdup(f.v[1]);
		sv_free(&f);
	}
	free(text);
	return res;
}

int
cmd_repo(int argc, char **argv)
{
	const char *sub = argc > 1 ? argv[1] : "list";
	char *text, *line, *save = NULL, *out, *t, *dir, *dest;

	if (!strcmp(sub, "list")) {
		printf("main %s\n", appindex_url);
		text = slurp(reposfile);
		for (line = text ? strtok_r(text, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
			struct strv f = { 0 };

			sv_split(&f, line);
			if (f.n >= 2 && f.v[0][0] != '#')
				printf("%s %s\n", f.v[0], f.v[1]);
			sv_free(&f);
		}
		return 0;
	}
	need_root();
	if (!strcmp(sub, "add")) {
		if (argc != 4)
			die("usage: pkg repo add <name> <APPINDEX url>");
		if (!*argv[2] || strspn(argv[2], "abcdefghijklmnopqrstuvwxyz0123456789_-") != strlen(argv[2]) ||
		    !strcmp(argv[2], "main"))
			die("invalid repository name: %s", argv[2]);
		if (repo_url(argv[2]))
			die("repository exists: %s", argv[2]);
		if (!strncmp(argv[3], "http://", 7))
			fprintf(stderr, "pkg: warning: %s is not HTTPS; the index can be altered in transit\n", argv[3]);
		else if (strncmp(argv[3], "https://", 8) && strncmp(argv[3], "file://", 7) && argv[3][0] != '/')
			die("repository address must be an http(s):// URL or an absolute path");
		lock_db();
		dest = xasprintf("%s/index/%s.test", dbdir, argv[2]);
		if (fetch(argv[3], dest))
			die("cannot fetch %s", argv[3]);
		unlink(dest);
		text = slurp(reposfile);
		out = xasprintf("%s%s %s\n", text ? text : "", argv[2], argv[3]);
		dir = xstrdup(reposfile);
		if ((t = strrchr(dir, '/'))) {
			*t = 0;
			mkdir_p(dir);
		}
		if (spit(reposfile, out))
			die("cannot write %s", reposfile);
		msg("added repository %s (its build scripts run as root)", argv[2]);
	} else if (!strcmp(sub, "remove") || !strcmp(sub, "del")) {
		if (argc != 3)
			die("usage: pkg repo remove <name>");
		if (!strcmp(argv[2], "main") || !repo_url(argv[2]))
			die("no such repository: %s", argv[2]);
		lock_db();
		text = slurp(reposfile);
		out = xstrdup("");
		for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
			struct strv f = { 0 };

			sv_split(&f, line);
			if (!f.n || strcmp(f.v[0], argv[2])) {
				t = xasprintf("%s%s\n", out, line);
				free(out);
				out = t;
			}
			sv_free(&f);
		}
		if (spit(reposfile, out))
			die("cannot write %s", reposfile);
		unlink(xasprintf("%s/index/%s", dbdir, argv[2]));
		msg("removed repository %s", argv[2]);
	} else
		die("usage: pkg repo [list | add <name> <url> | remove <name>]");
	{
		char *ua[] = { "-u", NULL };

		cmd_update(1, ua);
	}
	return 0;
}

static void
record(const char *dbroot, const char *name, const char *manifest, const char *ver,
       const char *depends, const char *provides,
       const char *conflicts, const char *script, const char *repo)
{
	char *dir = xasprintf("%s/installed/%s", dbroot, name);

	mkdir_p(dir);
	spit(xasprintf("%s/manifest", dir), manifest);
	spit(xasprintf("%s/version", dir), xasprintf("%s\n", ver));
	spit(xasprintf("%s/depends", dir), xasprintf("%s\n", depends));
	spit(xasprintf("%s/provides", dir), xasprintf("%s\n", provides));
	spit(xasprintf("%s/conflicts", dir), xasprintf("%s\n", conflicts));
	spit(xasprintf("%s/repo", dir), xasprintf("%s\n", repo));
	copy_file(script, xasprintf("%s/build", dir));
	free(dir);
}

static char *
meta_value(const char *meta, const char *key)
{
	size_t len = strlen(key);

	while (meta && *meta) {
		if (!strncmp(meta, key, len) && meta[len] == '=')
			return xasprintf("%.*s", (int)strcspn(meta + len + 1, "\n"), meta + len + 1);
		if ((meta = strchr(meta, '\n')))
			meta++;
	}
	return xstrdup("");
}

int
cmd_image(int argc, char **argv)
{
	struct strv todo = { 0 };
	char *img, *tree, *boot, *out, *ua[] = { "-u", NULL };
	size_t k, i;

	if (argc < 3)
		die("usage: pkg image <out.tar> <pkg>...");
	out = argv[1];
	need_root();
	cmd_update(1, ua);
	resolve_plan(0, argc - 2, argv + 2, &todo);
	img = xasprintf("%s/image.%ld", tmpbase, (long)getpid());
	tree = xasprintf("%s/root", img);
	rm_rf(img);
	mkdir_p(tree);
	for (k = 0; k < todo.n; k++) {
		char *name, *ver, *art, *meta, *stage = xasprintf("%s/pkg", img), *body = xstrdup(""), *t;
		struct strv files = { 0 };

		build_pkg(todo.v[k], &name, &ver, &art);
		meta = slurp(xasprintf("%s.meta", art));
		rm_rf(stage);
		mkdir_p(stage);
		if (run_sh("gzip -dc \"$1\" | tar -x -C \"$2\" -f - 2>/dev/null; cd \"$2\" && tar -c -f - . | tar -x -C \"$3\" -f - 2>/dev/null; :",
			   art, stage, tree))
			die("cannot unpack %s", art);
		list_manifest(stage, &files);
		if (!files.n)
			die("cannot unpack %s", art);
		for (i = 0; i < files.n; i++) {
			t = xasprintf("%s%s\n", body, files.v[i]);
			free(body);
			body = t;
		}
		record(xasprintf("%s%s", tree, DBDIR), name, body, ver, meta_value(meta, "depends"),
		       meta_value(meta, "provides"), meta_value(meta, "conflicts"),
		       meta_value(meta, "script"), meta_value(meta, "repo"));
		drop_artifact(art);
		rm_rf(stage);
		free(body);
		sv_free(&files);
	}
	boot = xstrdup(out);
	if (strlen(boot) > 4 && !strcmp(boot + strlen(boot) - 4, ".tar"))
		boot[strlen(boot) - 4] = 0;
	boot = xasprintf("%s.boot", boot);
	rm_rf(boot);
	mkdir_p(boot);
	run_sh("r=$1/usr/share; if [ -f $r/nirmala/boot/nirmala ]; then mv $r/nirmala/boot/nirmala \"$2/nirmala\"; rm -rf $r/nirmala/boot; fi; "
	       "if [ -f $r/limine/BOOTX64.EFI ]; then mv $r/limine/BOOTX64.EFI \"$2/BOOTX64.EFI\"; fi", tree, boot, "");
	if (!lexists(xasprintf("%s/nirmala", boot)) || !lexists(xasprintf("%s/BOOTX64.EFI", boot)))
		die("the package set has no kernel or boot loader");
	if (run_sh("tar -c -C \"$1\" -f \"$2\" $(ls -A \"$1\")", tree, out, ""))
		die("cannot write %s", out);
	rm_rf(img);
	msg("system image: %s", out);
	return 0;
}

static void
adopt_one(const char *name, const char *section)
{
	struct entry e;
	struct recipe r;
	char *copy = xstrdup(section), *line, *save = NULL, *script;

	if (!index_lookup(name, &e))
		return;
	for (line = strtok_r(copy, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		if (line[strlen(line) - 1] != '/' && !lexists(xasprintf("%s/%s", root, line)))
			return;
	script = fetch_script(name, &e);
	if (!recipe_load(script, &r) && recipe_version(&r))
		record(dbdir, name, section, recipe_version(&r), r.depends, r.provides, r.conflicts, script, e.repo);
}

void
adopt_live(void)
{
	char *mark = xasprintf("%s/adopted", dbdir), *inst = xasprintf("%s/installed", dbdir);
	char *text, *line, *save = NULL, *base = NULL, *p, *next, *file;
	struct dirent *de;
	DIR *d;

	if (lexists(mark))
		return;
	mkdir_p(inst);
	d = opendir(inst);
	while (d && (de = readdir(d)))
		if (de->d_name[0] != '.') {
			closedir(d);
			spit(mark, "");
			return;
		}
	if (d)
		closedir(d);
	text = slurp(indexfile);
	for (line = text ? strtok_r(text, "\n", &save) : NULL; line && !base; line = strtok_r(NULL, "\n", &save)) {
		struct strv f = { 0 };
		char *s;

		sv_split(&f, line);
		if (f.n == 5 && !strcmp(f.v[4], "main") && (s = strstr(f.v[1], "/base/")) && !strchr(s + 6, '/'))
			base = xasprintf("%.*s", (int)(s - f.v[1] + 5), f.v[1]);
		sv_free(&f);
	}
	mkdir_p(cachedir);
	file = xasprintf("%s/MANIFESTS", cachedir);
	if (!base || fetch(xasprintf("%s/MANIFESTS", base), file) || !(text = slurp(file)))
		return;
	for (p = text; *p == '@'; p = next) {
		char *section, *body;
		next = strstr(p, "\n@");
		next = next ? next + 1 : p + strlen(p);
		section = xasprintf("%.*s", (int)(next - p), p);
		if ((body = strchr(section, '\n'))) {
			*body++ = 0;
			if (*body)
				adopt_one(section + 1, body);
		}
		free(section);
	}
	spit(mark, "");
}
