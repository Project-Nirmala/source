#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cmds.h"

static void
remove_one(const char *pkg, int force, const struct strv *removing)
{
	char *p = xasprintf("%s/installed", dbdir), *mp, *text, *line, *save = NULL;
	struct strv entries = { 0 };
	DIR *d;
	struct dirent *e;
	size_t i;

	check_name(pkg);
	if (!is_installed(pkg))
		die("not installed: %s", pkg);
	d = opendir(p);
	while (d && (e = readdir(d))) {
		if (e->d_name[0] == '.' || sv_has(removing, e->d_name))
			continue;
		if (!force && dep_blocks_removal(e->d_name, removing))
			die("%s depends on %s", e->d_name, pkg);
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
	struct strv removing = { 0 };
	int i = 1, k, force = 0;

	if (argc > 1 && !strcmp(argv[1], "-f")) {
		force = 1;
		i++;
	}
	if (i >= argc)
		die("usage: pkg remove <pkg>...");
	need_root();
	lock_db();
	for (k = i; k < argc; k++)
		sv_add(&removing, argv[k]);
	for (; i < argc; i++)
		remove_one(argv[i], force, &removing);
	return 0;
}
