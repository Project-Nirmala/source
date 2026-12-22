#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

struct dep {
	char *name;
	char *repo;
	char op[3];
	char *ver;
};

struct node {
	char *name;
	char *spec;
	char *ver;
	struct strv provides;
	struct strv conflicts;
	int done;
};

static struct node **nodes;
static size_t nnodes;
static struct strv asked, order, stack, errors;
static int use_installed;

static int
vercmp(const char *a, const char *b)
{
	while (*a || *b) {
		size_t na, nb;
		int c, num;

		while (*a && !isalnum((unsigned char)*a))
			a++;
		while (*b && !isalnum((unsigned char)*b))
			b++;
		if (!*a || !*b)
			break;
		num = isdigit((unsigned char)*a) != 0;
		if (num != (isdigit((unsigned char)*b) != 0))
			return num ? 1 : -1;
		if (num) {
			while (*a == '0')
				a++;
			while (*b == '0')
				b++;
		}
		for (na = 0; num ? isdigit((unsigned char)a[na]) : isalpha((unsigned char)a[na]); na++)
			;
		for (nb = 0; num ? isdigit((unsigned char)b[nb]) : isalpha((unsigned char)b[nb]); nb++)
			;
		if (num && na != nb)
			return na > nb ? 1 : -1;
		c = strncmp(a, b, na < nb ? na : nb);
		if (c)
			return c > 0 ? 1 : -1;
		if (na != nb)
			return na > nb ? 1 : -1;
		a += na;
		b += nb;
	}
	return *a ? 1 : *b ? -1 : 0;
}

static void
dep_parse(const char *text, struct dep *d)
{
	char *s = xstrdup(text), *p = s + strcspn(s, "<>="), *at;
	size_t n = strspn(p, "<>=");

	memset(d, 0, sizeof(*d));
	if (n) {
		if (n > 2 || !p[n])
			die("bad dependency: %s", text);
		memcpy(d->op, p, n);
		d->ver = xstrdup(p + n);
		*p = 0;
	}
	if ((at = strchr(s, '@'))) {
		*at = 0;
		d->repo = xstrdup(at + 1);
	}
	check_name(s);
	d->name = s;
}

static int
ver_ok(const struct dep *d, const char *have)
{
	char *v;
	int c;

	if (!d->op[0])
		return 1;
	if (!have)
		return 0;
	v = xstrdup(have);
	if (!strchr(d->ver, '-'))
		v[strcspn(v, "-")] = 0;
	c = vercmp(v, d->ver);
	free(v);
	return (c == 0 && strchr(d->op, '=')) || (c < 0 && d->op[0] == '<') || (c > 0 && d->op[0] == '>');
}

static int
provides_ok(const struct dep *d, const struct strv *provides)
{
	size_t i;

	for (i = 0; i < provides->n; i++) {
		struct dep p;

		dep_parse(provides->v[i], &p);
		if (!strcmp(p.name, d->name) && ver_ok(d, p.ver))
			return 1;
	}
	return 0;
}

static int
pkg_matches(const struct dep *d, const char *name, const char *ver, const struct strv *provides)
{
	if (!strcmp(name, d->name))
		return ver_ok(d, ver);
	return provides_ok(d, provides);
}

static void
installed_list(const char *pkg, const char *field, struct strv *out)
{
	char *text = slurp(xasprintf("%s/installed/%s/%s", dbdir, pkg, field));

	if (text)
		sv_split(out, text);
	free(text);
}

static void
installed_names(struct strv *out)
{
	DIR *dir = opendir(xasprintf("%s/installed", dbdir));
	struct dirent *de;

	while (dir && (de = readdir(dir)))
		if (de->d_name[0] != '.')
			sv_add(out, de->d_name);
	if (dir)
		closedir(dir);
	sv_sort(out);
}

static int
installed_matches(const struct dep *d, const struct strv *skip)
{
	struct strv names = { 0 };
	size_t i;
	int found = 0;

	installed_names(&names);
	for (i = 0; i < names.n && !found; i++) {
		struct strv provides = { 0 };

		if (skip && sv_has(skip, names.v[i]))
			continue;
		installed_list(names.v[i], "provides", &provides);
		found = pkg_matches(d, names.v[i], installed_ver(names.v[i]), &provides);
		sv_free(&provides);
	}
	sv_free(&names);
	return found;
}

int
dep_blocks_removal(const char *owner, const struct strv *removing)
{
	struct strv deps = { 0 }, names = { 0 };
	size_t i, k;

	installed_list(owner, "depends", &deps);
	installed_names(&names);
	for (i = 0; i < deps.n; i++) {
		struct dep d;
		int hit = 0;

		dep_parse(deps.v[i], &d);
		for (k = 0; k < removing->n && !hit; k++) {
			struct strv provides = { 0 };

			installed_list(removing->v[k], "provides", &provides);
			hit = is_installed(removing->v[k]) &&
			      pkg_matches(&d, removing->v[k], installed_ver(removing->v[k]), &provides);
			sv_free(&provides);
		}
		if (hit && !installed_matches(&d, removing))
			return 1;
	}
	return 0;
}

static struct node *
node_find(const char *name)
{
	size_t i;

	for (i = 0; i < nnodes; i++)
		if (!strcmp(nodes[i]->name, name))
			return nodes[i];
	return NULL;
}

static void
fail_cycle(const char *name)
{
	char *path = xstrdup("");
	size_t i = 0;

	while (i < stack.n && strcmp(stack.v[i], name))
		i++;
	for (; i < stack.n; i++)
		path = xasprintf("%s%s -> ", path, stack.v[i]);
	die("dependency cycle: %s%s", path, name);
}

static void
need(const char *text, const char *parent)
{
	struct dep d;
	struct node *n;
	struct entry e;
	struct recipe r;
	struct strv deps = { 0 };
	char *spec, *script;
	size_t i;

	dep_parse(text, &d);
	spec = d.repo ? xasprintf("%s@%s", d.name, d.repo) : xstrdup(d.name);
	if ((n = node_find(d.name))) {
		if (!n->done)
			fail_cycle(d.name);
		if (!ver_ok(&d, n->ver))
			sv_add(&errors, xasprintf("%s requires %s, but the plan has %s %s",
						  parent ? parent : "the request", text, n->name, n->ver));
		return;
	}
	if (parent && !sv_has(&asked, d.name)) {
		for (i = 0; i < nnodes; i++)
			if (nodes[i]->done && provides_ok(&d, &nodes[i]->provides))
				return;
		if (use_installed && installed_matches(&d, NULL))
			return;
	}
	if (!index_lookup(spec, &e)) {
		sv_add(&errors, xasprintf("nothing provides %s (required by %s)", text,
					  parent ? parent : "the request"));
		return;
	}
	script = fetch_script(spec, &e);
	if (recipe_load(script, &r))
		die("cannot read build script for %s", spec);
	n = xmalloc(sizeof(*n));
	memset(n, 0, sizeof(*n));
	n->name = d.name;
	n->spec = spec;
	n->ver = recipe_version(&r);
	sv_split(&n->provides, r.provides);
	sv_split(&n->conflicts, r.conflicts);
	if (!(nodes = realloc(nodes, (nnodes + 1) * sizeof(*nodes))))
		die("out of memory");
	nodes[nnodes++] = n;
	if (!ver_ok(&d, n->ver))
		sv_add(&errors, xasprintf("%s requires %s, but the repository has %s",
					  parent ? parent : "the request", text, n->ver ? n->ver : "no version"));
	sv_add(&stack, n->name);
	sv_split(&deps, r.depends);
	for (i = 0; i < deps.n; i++)
		need(deps.v[i], n->name);
	sv_free(&deps);
	free(stack.v[--stack.n]);
	n->done = 1;
	sv_add(&order, n->spec);
}

static void
check_plan(void)
{
	struct strv names = { 0 }, planned = { 0 };
	size_t i, j, k;

	if (use_installed)
		installed_names(&names);
	for (i = 0; i < nnodes; i++)
		sv_add(&planned, nodes[i]->name);
	for (i = 0; i < nnodes; i++)
		for (k = 0; k < nodes[i]->conflicts.n; k++) {
			struct dep d;
			int hit = 0;

			dep_parse(nodes[i]->conflicts.v[k], &d);
			for (j = 0; j < nnodes; j++)
				if (j != i && pkg_matches(&d, nodes[j]->name, nodes[j]->ver, &nodes[j]->provides))
					hit = 1;
			if (use_installed && installed_matches(&d, &planned))
				hit = 1;
			if (hit)
				sv_add(&errors, xasprintf("%s conflicts with %s", nodes[i]->name, nodes[i]->conflicts.v[k]));
		}
	for (i = 0; i < names.n; i++) {
		struct strv deps = { 0 }, conflicts = { 0 };

		if (sv_has(&planned, names.v[i]))
			continue;
		installed_list(names.v[i], "conflicts", &conflicts);
		installed_list(names.v[i], "depends", &deps);
		for (j = 0; j < nnodes; j++) {
			for (k = 0; k < conflicts.n; k++) {
				struct dep d;

				dep_parse(conflicts.v[k], &d);
				if (pkg_matches(&d, nodes[j]->name, nodes[j]->ver, &nodes[j]->provides))
					sv_add(&errors, xasprintf("installed %s conflicts with %s", names.v[i], nodes[j]->name));
			}
			for (k = 0; k < deps.n; k++) {
				struct dep d;

				dep_parse(deps.v[k], &d);
				if (!strcmp(d.name, nodes[j]->name) && !ver_ok(&d, nodes[j]->ver))
					sv_add(&errors, xasprintf("%s %s would break installed %s (needs %s)", nodes[j]->name,
								  nodes[j]->ver, names.v[i], deps.v[k]));
			}
		}
		sv_free(&deps);
		sv_free(&conflicts);
	}
	sv_free(&names);
	sv_free(&planned);
}

void
resolve_plan(int missing_only, int n, char **specs, struct strv *out)
{
	int i;
	size_t k;

	use_installed = missing_only;
	for (i = 0; i < n; i++) {
		struct dep d;

		dep_parse(specs[i], &d);
		sv_add(&asked, d.name);
	}
	for (i = 0; i < n; i++)
		need(specs[i], NULL);
	check_plan();
	if (errors.n) {
		for (k = 0; k < errors.n; k++)
			fprintf(stderr, "pkg: %s\n", errors.v[k]);
		die("cannot resolve dependencies");
	}
	for (k = 0; k < order.n; k++)
		sv_add(out, order.v[k]);
}
