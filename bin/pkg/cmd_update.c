#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cmds.h"

static struct strv rnames, rurls;

static void
add_repo(const char *name, const char *url)
{
	sv_add(&rnames, name);
	sv_add(&rurls, url);
}

static void
read_repos(void)
{
	char *text = slurp(reposfile), *line, *save = NULL;

	add_repo("main", appindex_url);
	if (!text)
		return;
	for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		char *n, *u, *sv2 = NULL;

		if (line[0] == '#')
			continue;
		n = strtok_r(line, " \t\r", &sv2);
		u = n ? strtok_r(NULL, " \t\r", &sv2) : NULL;
		if (n && u)
			add_repo(n, u);
	}
	free(text);
}

int
cmd_update(int argc, char **argv)
{
	FILE *out;
	char *tmp, *idxdir;
	size_t i;
	long count = 0;

	(void)argc;
	(void)argv;
	need_root();
	lock_db();
	read_repos();
	idxdir = xasprintf("%s/index", dbdir);
	mkdir_p(idxdir);
	tmp = xasprintf("%s.new", indexfile);
	if (!(out = fopen(tmp, "w")))
		die("cannot write %s", tmp);
	fetch_mode = 1;
	for (i = 0; i < rnames.n; i++) {
		char *dest = xasprintf("%s/%s", idxdir, rnames.v[i]);
		char *part = xasprintf("%s.new", dest), *text, *line, *save = NULL, *base, *sl;

		check_name(rnames.v[i]);
		if (fetch(rurls.v[i], part)) {
			fprintf(stderr, "pkg: warning: cannot fetch repository %s (%s)\n", rnames.v[i], rurls.v[i]);
			if (!lexists(dest))
				continue;
		} else
			rename(part, dest);
		if (!(text = slurp(dest)))
			continue;
		base = xstrdup(rurls.v[i]);
		if ((sl = strrchr(base, '/')))
			*sl = 0;
		for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
			char *a, *art, *sum, *sv2 = NULL, *nm;

			if (line[0] == '#')
				continue;
			nm = strtok_r(line, " \t\r", &sv2);
			art = nm ? strtok_r(NULL, " \t\r", &sv2) : NULL;
			sum = art ? strtok_r(NULL, " \t\r", &sv2) : NULL;
			if (!nm || !art)
				continue;
			if (!strncmp(art, "http://", 7) || !strncmp(art, "https://", 8) ||
			    !strncmp(art, "file://", 7) || art[0] == '/')
				a = xstrdup(art);
			else
				a = xasprintf("%s/%s", base, art);
			fprintf(out, "%s %s %s %s %s\n", nm, a, sum ? sum : "-", base, rnames.v[i]);
			count++;
			free(a);
		}
		free(base);
		free(text);
		free(dest);
		free(part);
	}
	fetch_mode = 0;
	if (fclose(out) != 0 || count == 0) {
		unlink(tmp);
		die("no repository could be read");
	}
	if (rename(tmp, indexfile) != 0)
		die("cannot update %s", indexfile);
	{
		struct strv seen = { 0 };
		char *text = slurp(indexfile), *line, *save = NULL;
		unsigned long uniq = 0;

		for (line = text ? strtok_r(text, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
			char *name = xasprintf("%.*s", (int)strcspn(line, " "), line);

			if (!sv_has(&seen, name)) {
				sv_add(&seen, name);
				uniq++;
			}
			free(name);
		}
		vmsg("index updated: %lu packages from %lu repositories", uniq, (unsigned long)rnames.n);
	}
	msg("index up to date");
	unlock_db();
	return 0;
}
