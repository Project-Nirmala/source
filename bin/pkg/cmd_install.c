#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cmds.h"

static char *
first_line(char *s)
{
	char *nl = strchr(s, '\n');

	if (nl)
		*nl = 0;
	return s;
}

static void
upgrade_plan(struct strv *todo)
{
	char *p = xasprintf("%s/installed", dbdir);
	struct strv names = { 0 };
	DIR *d = opendir(p);
	struct dirent *de;
	size_t i;

	while (d && (de = readdir(d)))
		if (de->d_name[0] != '.')
			sv_add(&names, de->d_name);
	if (d)
		closedir(d);
	sv_sort(&names);
	for (i = 0; i < names.n; i++) {
		char *rp = xasprintf("%s/%s/repo", p, names.v[i]), *repo = slurp(rp), *spec;
		struct entry e;
		struct recipe r;
		char *script, *v, *cur;

		spec = repo && *first_line(repo) ? xasprintf("%s@%s", names.v[i], repo) : xstrdup(names.v[i]);
		if (!index_lookup(spec, &e)) {
			fprintf(stderr, "pkg: %s is no longer in its repository, skipping\n", names.v[i]);
			continue;
		}
		script = fetch_script(spec, &e);
		if (recipe_load(script, &r))
			continue;
		v = recipe_version(&r);
		cur = installed_ver(names.v[i]);
		if (v && (!cur || strcmp(v, cur)))
			sv_add(todo, spec);
	}
}

int
cmd_install(int argc, char **argv)
{
	int yes = 0, upgrade = 0, force = 0, i = 1, n;
	struct strv todo = { 0 };
	size_t k;

	for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
		if (!strcmp(argv[i], "-y"))
			yes = 1;
		else if (!strcmp(argv[i], "-U"))
			upgrade = 1;
		else if (!strcmp(argv[i], "-f"))
			force = 1;
		else if (!strncmp(argv[i], "-j", 2)) {
			const char *v = argv[i][2] ? argv[i] + 2 : (i + 1 < argc ? argv[++i] : "");

			if (!*v || strspn(v, "0123456789") != strlen(v) || atol(v) < 1)
				die("invalid job count: %s", *v ? v : "<none>");
			setenv("NIRPKG_JOBS", v, 1);
		} else
			die("usage: pkg -i [-y] [-U] [-f] [-j jobs] <pkg>...");
	}
	if (!upgrade && i >= argc)
		die("usage: pkg -i [-y] [-U] [-f] [-j jobs] <pkg>...");
	need_root();
	if (!lexists(indexfile)) {
		char *ua[] = { "-u", NULL };

		cmd_update(1, ua);
	}
	if (upgrade) {
		upgrade_plan(&todo);
		if (!todo.n) {
			msg("everything is up to date");
			return 0;
		}
	} else
		resolve_plan(1, argc - i, argv + i, &todo);
	for (k = 0; k < todo.n; k++)
		msg("%s %s", upgrade ? "upgrade" : "install", todo.v[k]);
	confirm(yes);
	for (k = 0; k < todo.n; k++) {
		char *ba[] = { LIBEXEC "/pkgbuild", todo.v[k], NULL };
		char *aa[4], *out = capture(ba), *name, *ver, *art, *sp = NULL;

		if (!out)
			die("build failed: %s", todo.v[k]);
		first_line(out);
		name = strtok_r(out, " ", &sp);
		ver = name ? strtok_r(NULL, " ", &sp) : NULL;
		art = ver ? strtok_r(NULL, " ", &sp) : NULL;
		if (!art)
			die("build produced no artifact for %s", todo.v[k]);
		n = 0;
		aa[n++] = LIBEXEC "/pkgadd";
		if (force)
			aa[n++] = "-f";
		aa[n++] = art;
		aa[n] = NULL;
		if (run(aa))
			die("install failed: %s", name);
	}
	return 0;
}
