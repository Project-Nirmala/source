#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

static struct strv visited, order;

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
		resolve(deps.v[i]);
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
		resolve(specs[i]);
	}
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

int
cmd_resolve(int argc, char **argv)
{
	struct strv plan = { 0 };
	int missing_only = 0;
	size_t k;

	argc--;
	argv++;
	if (argc > 0 && !strcmp(argv[0], "-m")) {
		missing_only = 1;
		argc--;
		argv++;
	}
	if (argc < 1)
		die("usage: pkg -r [-m] <pkg>...");
	resolve_plan(missing_only, argc, argv, &plan);
	for (k = 0; k < plan.n; k++)
		puts(plan.v[k]);
	return 0;
}
