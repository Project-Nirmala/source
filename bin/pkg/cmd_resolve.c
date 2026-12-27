#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

static struct strv visited, order, found, handles, providers, wanted, picked;
static struct strv active, stale, planned, planver;
static int only_missing;

static const char *
prefer_bin(const char *dep)
{
	struct entry e;
	struct recipe r;
	char *bin;
	size_t i;
	int use;

	if (strchr(dep, '@') || (only_missing && is_installed(dep)))
		return dep;
	for (i = 0; i < wanted.n; i++)
		if (!strcmp(wanted.v[i], dep))
			return picked.v[i];
	bin = xasprintf("%s-bin", dep);
	use = index_lookup(bin, &e) && !recipe_load(fetch_script(bin, &e), &r) && !strcmp(r.handle, dep);
	sv_add(&wanted, dep);
	sv_add(&picked, use ? bin : dep);
	free(bin);
	return picked.v[picked.n - 1];
}

static const char *
provider(const char *dep)
{
	char *name = xasprintf("%.*s", (int)strcspn(dep, "@"), dep);
	const char *res = dep;
	size_t i;

	for (i = 0; i < handles.n; i++)
		if (!strcmp(handles.v[i], name)) {
			res = providers.v[i];
			break;
		}
	if (i == handles.n)
		res = only_missing && !is_installed(name) && handle_owner(name) ? NULL : prefer_bin(dep);
	free(name);
	return res;
}

static void
claim(const char *spec)
{
	struct entry e;
	struct recipe r;
	char *script = fetch_script(spec, &e), *name, *owner;
	size_t i;

	if (recipe_load(script, &r))
		die("cannot read build script for %s", spec);
	check_name(r.handle);
	name = xasprintf("%.*s", (int)strcspn(spec, "@"), spec);
	for (i = 0; i < handles.n; i++)
		if (!strcmp(handles.v[i], r.handle) && strcmp(providers.v[i], spec))
			die("%s and %s both provide %s", providers.v[i], spec, r.handle);
	owner = only_missing ? handle_owner(r.handle) : NULL;
	if (owner && strcmp(owner, name))
		die("%s already provides %s, remove it first (pkg remove -f %s)", owner, r.handle, owner);
	sv_add(&handles, r.handle);
	sv_add(&providers, spec);
	free(owner);
	free(name);
}

static void
discover(const char *spec)
{
	char *name = xasprintf("%.*s", (int)strcspn(spec, "@"), spec);

	if (!sv_has(&found, name))
		sv_add(&found, name);
	free(name);
}

static void resolve(const char *spec);

static void
need(const char *from, const char *dep)
{
	char *spec = dep_name(dep), *name = xasprintf("%.*s", (int)strcspn(spec, "@"), spec);
	const char *next = provider(spec);
	struct entry e;
	struct recipe r;

	if (!next) {
		/* an installed package already provides it */
		char *owner = handle_owner(name);

		if (!owner || dep_satisfied(dep, installed_ver(owner))) {
			free(owner);
			goto out;
		}
		next = owner;
		sv_add(&stale, owner);
	} else {
		char *n = xasprintf("%.*s", (int)strcspn(next, "@"), next);

		if (only_missing && is_installed(n)) {
			if (dep_satisfied(dep, installed_ver(n))) {
				resolve(next);
				free(n);
				goto out;
			}
			sv_add(&stale, n);
		}
		free(n);
	}
	if (strpbrk(dep, "<>=")) {
		if (recipe_load(fetch_script(next, &e), &r))
			die("cannot read build script for %s", next);
		if (!dep_satisfied(dep, recipe_version(&r)))
			die("%s needs %s, but the repository only has %s %s", from, dep, next,
			    recipe_version(&r) ? recipe_version(&r) : "(no version)");
	}
	resolve(next);
out:
	free(name);
}

/* Packages that stay installed must still accept the new versions. */
static void
check_installed(const struct strv *out)
{
	DIR *d = opendir(xasprintf("%s/installed", dbdir));
	struct dirent *de;
	size_t i, k, j;

	while (d && (de = readdir(d))) {
		struct strv deps = { 0 };
		char *text;
		int replaced = 0;

		if (de->d_name[0] == '.')
			continue;
		for (k = 0; k < out->n; k++) {
			char *n = xasprintf("%.*s", (int)strcspn(out->v[k], "@"), out->v[k]);

			replaced |= !strcmp(n, de->d_name);
			free(n);
		}
		text = replaced ? NULL : slurp(xasprintf("%s/installed/%s/depends", dbdir, de->d_name));
		if (!text)
			continue;
		sv_split(&deps, text);
		for (i = 0; i < deps.n; i++) {
			char *spec = dep_name(deps.v[i]);

			spec[strcspn(spec, "@")] = 0;
			for (k = 0; k < out->n; k++)
				for (j = 0; j < planned.n; j++)
					if (!strcmp(planned.v[j], out->v[k]) &&
					    !strncmp(out->v[k], spec, strlen(spec)) &&
					    strchr("@", out->v[k][strlen(spec)]) &&
					    !dep_satisfied(deps.v[i], planver.v[j]))
						die("this would break %s, which needs %s", de->d_name, deps.v[i]);
			free(spec);
		}
		sv_free(&deps);
		free(text);
	}
	if (d)
		closedir(d);
}

static void
resolve(const char *spec)
{
	struct entry e;
	struct recipe r;
	struct strv deps = { 0 };
	char *name = xstrdup(spec), *at = strchr(name, '@'), *script;
	size_t i;

	if (at)
		*at = 0;
	check_name(name);
	if (sv_has(&active, name)) {
		char *path = xstrdup("");

		for (i = 0; i < active.n; i++)
			path = xasprintf("%s%s -> ", path, active.v[i]);
		die("dependency cycle: %s%s", path, name);
	}
	if (sv_has(&visited, name)) {
		free(name);
		return;
	}
	sv_add(&visited, name);
	script = fetch_script(spec, &e);
	if (recipe_load(script, &r))
		die("cannot read build script for %s", spec);
	sv_split(&deps, r.depends);
	for (i = 0; i < deps.n; i++) {
		char *d = dep_name(deps.v[i]);

		if (provider(d))
			discover(provider(d));
		free(d);
	}
	progress(visited.n, found.n);
	sv_add(&active, name);
	for (i = 0; i < deps.n; i++)
		need(name, deps.v[i]);
	active.n--;
	sv_add(&planned, spec);
	sv_add(&planver, recipe_version(&r) ? recipe_version(&r) : "");
	sv_add(&order, spec);
	sv_free(&deps);
	free(name);
}

void
resolve_plan(int missing_only, int n, char **specs, struct strv *out)
{
	struct strv asked = { 0 };
	int i;
	size_t k;

	for (i = 0; i < n; i++) {
		char *nm = xstrdup(specs[i]), *at = strchr(nm, '@');

		if (at)
			*at = 0;
		sv_add(&asked, nm);
		free(nm);
	}
	only_missing = missing_only;
	msg("Fetching build scripts");
	for (k = 0; k < asked.n; k++) {
		vmsg("fetching %s.sh", asked.v[k]);
		discover(asked.v[k]);
	}
	for (i = 0; i < n; i++)
		claim(specs[i]);
	for (i = 0; i < n; i++)
		resolve(specs[i]);
	progress_end();
	for (k = 0; k < order.n; k++) {
		char *nm = xstrdup(order.v[k]), *at = strchr(nm, '@');

		if (at)
			*at = 0;
		if (!missing_only || sv_has(&asked, nm) || sv_has(&stale, nm) || !is_installed(nm))
			sv_add(out, order.v[k]);
		free(nm);
	}
	if (missing_only)
		check_installed(out);
	sv_free(&asked);
}
