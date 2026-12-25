#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

static void
installed_names(struct strv *out)
{
	char *p = xasprintf("%s/installed", dbdir);
	DIR *d = opendir(p);
	struct dirent *e;

	free(p);
	if (!d)
		return;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.')
			sv_add(out, e->d_name);
	closedir(d);
	sv_sort(out);
}

static void
search(const char *pat)
{
	char *text = slurp(indexfile), *line, *save = NULL;

	if (!text)
		die("no package index, run: pkg update");
	for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		char *f[5], *sv2 = NULL, *t;
		int i = 0;

		for (t = strtok_r(line, " ", &sv2); t && i < 5; t = strtok_r(NULL, " ", &sv2))
			f[i++] = t;
		if (i == 5 && strstr(f[0], pat))
			printf("%s (%s)\n", f[0], f[4]);
	}
	free(text);
}

static void
info(const char *spec)
{
	struct entry e;
	struct recipe r;
	char *script = fetch_script(spec, &e), *nm = xstrdup(spec), *at = strchr(nm, '@');

	if (at)
		*at = 0;
	if (recipe_load(script, &r))
		die("cannot read build script for %s", spec);
	printf("repo:    %s\nname:    %s\nversion: %s\ndesc:    %s\nhandle:  %s\ndepends: %s\nsource:  %s\n",
	       e.repo, r.pkgname, r.pkgver, r.pkgdesc, r.handle, r.depends, r.source);
	choices_print(nm, r.choices);
	if (is_installed(nm)) {
		char *v = installed_ver(nm);

		printf("status:  installed %s\n", v ? v : "");
	} else
		puts("status:  not installed");
}

int
cmd_query(int argc, char **argv)
{
	struct strv names = { 0 };
	const char *cmd;
	size_t i;

	if (argc < 2)
		die("usage: pkg search|info|list|files|owner [arg]");
	cmd = argv[1];
	if (!strcmp(cmd, "search")) {
		search(argc > 2 ? argv[2] : "");
	} else if (!strcmp(cmd, "info")) {
		if (argc < 3)
			die("usage: pkg info <pkg>");
		info(argv[2]);
	} else if (!strcmp(cmd, "list")) {
		installed_names(&names);
		for (i = 0; i < names.n; i++) {
			char *v = installed_ver(names.v[i]);

			printf("%s %s\n", names.v[i], v ? v : "");
		}
	} else if (!strcmp(cmd, "files")) {
		char *m, *line, *save = NULL;

		if (argc != 3)
			die("usage: pkg files <installed pkg>");
		check_name(argv[2]);
		if (!is_installed(argv[2]))
			die("not installed: %s", argv[2]);
		m = xasprintf("%s/installed/%s/manifest", dbdir, argv[2]);
		if (!(m = slurp(m)))
			die("cannot read manifest of %s", argv[2]);
		for (line = strtok_r(m, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
			printf("/%s\n", line);
	} else if (!strcmp(cmd, "owner")) {
		const char *f;

		if (argc != 3)
			die("usage: pkg owner <path>");
		f = argv[2][0] == '/' ? argv[2] + 1 : argv[2];
		installed_names(&names);
		for (i = 0; i < names.n; i++) {
			char *mp = xasprintf("%s/installed/%s/manifest", dbdir, names.v[i]);
			char *m = slurp(mp), *line, *save = NULL;

			for (line = m ? strtok_r(m, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save))
				if (!strcmp(line, f)) {
					puts(names.v[i]);
					return 0;
				}
		}
		return 1;
	} else {
		die("unknown query: %s", cmd);
	}
	return 0;
}
