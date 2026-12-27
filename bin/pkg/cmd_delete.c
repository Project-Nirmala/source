#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cmds.h"

static void
remove_one(const char *pkg, int force)
{
	char *p = xasprintf("%s/installed", dbdir), *mp, *text, *line, *save = NULL;
	struct strv entries = { 0 };
	DIR *d;
	struct dirent *e;
	size_t i;
	char *handle;

	check_name(pkg);
	if (!is_installed(pkg))
		die("not installed: %s", pkg);
	handle = installed_handle(pkg);
	d = opendir(p);
	while (d && (e = readdir(d))) {
		char *dp, *deps;
		struct strv dv = { 0 };

		if (e->d_name[0] == '.' || !strcmp(e->d_name, pkg))
			continue;
		dp = xasprintf("%s/%s/depends", p, e->d_name);
		deps = slurp(dp);
		if (deps) {
			size_t k;

			sv_split(&dv, deps);
			for (k = 0; k < dv.n; k++) {
				dv.v[k][strcspn(dv.v[k], "<>=")] = 0;
				dv.v[k][strcspn(dv.v[k], "@")] = 0;
			}
			if ((sv_has(&dv, pkg) || sv_has(&dv, handle)) && !force)
				die("%s depends on %s", e->d_name, pkg);
		}
		sv_free(&dv);
		free(deps);
		free(dp);
	}
	if (d)
		closedir(d);
	mp = xasprintf("%s/%s/manifest", p, pkg);
	if ((text = slurp(mp))) {
		for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
			sv_add(&entries, line);
		sv_sort(&entries);
		for (i = entries.n; i > 0; i--) {
			const char *f = entries.v[i - 1];
			size_t n = strlen(f);
			char *live = xasprintf("%s/%s", root, f);

			if (n && f[n - 1] == '/')
				rmdir(live);
			else
				unlink(live);
			free(live);
		}
		free(text);
	}
	{
		char *dir = xasprintf("%s/%s", p, pkg);

		rm_rf(dir);
		free(dir);
	}
	msg("removed %s", pkg);
	free(mp);
	free(p);
}

int
cmd_delete(int argc, char **argv)
{
	int i = 1, force = 0;

	if (argc > 1 && !strcmp(argv[1], "-f")) {
		force = 1;
		i++;
	}
	if (i >= argc)
		die("usage: pkg remove <pkg>...");
	need_root();
	lock_db();
	for (; i < argc; i++)
		remove_one(argv[i], force);
	return 0;
}
