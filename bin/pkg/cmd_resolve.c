#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

static struct strv visited, order, found, handles, providers, wanted, picked;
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
	if (sv_has(&visited, name)) {
		free(name);
		return;
	}
	sv_add(&visited, name);
	script = fetch_script(spec, &e);
	if (recipe_load(script, &r))
		die("cannot read build script for %s", spec);
	sv_split(&deps, r.depends);
	for (i = 0; i < deps.n; i++)
		if (provider(deps.v[i]))
			discover(provider(deps.v[i]));
	progress(visited.n, found.n);
	for (i = 0; i < deps.n; i++)
		if (provider(deps.v[i]))
			resolve(provider(deps.v[i]));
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
		if (!missing_only || sv_has(&asked, nm) || !is_installed(nm))
			sv_add(out, order.v[k]);
		free(nm);
	}
	sv_free(&asked);
}
