#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmds.h"

static const char usage[] =
	"usage: pkg <flags> [args]      flags combine like tar: pkg -iy dwm st, pkg -uU\n"
	"operations (one at a time):\n"
	"  -i, -I <pkg>...  install packages with dependencies      (install)\n"
	"  -r <pkg>...      remove packages                         (remove)\n"
	"  -s [text]        search package names                    (search)\n"
	"  -n <pkg>         show package info                       (info)\n"
	"  -b <pkg>...      build binary packages                   (build)\n"
	"  -c <pkg>...      ask build options again and save them   (configure)\n"
	"  -d <pkg>...      build/fetch packages, print their paths (download)\n"
	"  -U               rebuild packages whose version changed  (upgrade)\n"
	"  -l               list installed packages                 (list)\n"
	"  -f <pkg>         list files of an installed package      (files)\n"
	"  -o <path>        show which package owns a file          (owner)\n"
	"  -m <out.tar> <pkg>...  assemble a boot image             (image)\n"
	"  -R [list|add <name> <url>|remove <name>]  repositories   (repo)\n"
	"  -S <file>...     print sha256 sums for build scripts     (sums)\n"
	"modifiers:\n"
	"  -u  refresh the package indexes first (alone: just refresh)   (update)\n"
	"  -y  do not ask for confirmation     -v  verbose     -q  quiet\n"
	"  -j N  run up to N jobs in parallel while building (--jobs N, NIRPKG_JOBS=N)\n"
	"build options: NIRPKG_<NAME>=value answers an option without a prompt\n";

static const struct {
	char flag;
	const char *name;
} ops[] = {
	{ 'i', "install" }, { 'i', "add" }, { 'r', "remove" }, { 'r', "del" }, { 's', "search" },
	{ 'n', "info" }, { 'b', "build" }, { 'c', "configure" }, { 'd', "download" },
	{ 'U', "upgrade" }, { 'l', "list" }, { 'f', "files" }, { 'o', "owner" }, { 'm', "image" },
	{ 'R', "repo" }, { 'S', "sums" }, { 'u', "update" }, { 'h', "help" },
};

static char op;
static int refresh, want_jobs;

static void
set_jobs(const char *v)
{
	if (!*v || strspn(v, "0123456789") != strlen(v) || atol(v) < 1)
		die("invalid job count: %s", *v ? v : "<none>");
	setenv("NIRPKG_JOBS", v, 1);
}

static void
apply_flag(char c)
{
	if (c == 'I')
		c = 'i';
	if (c && strchr("irsnbcdUlfomRS", c)) {
		if (op && op != c)
			die("only one operation can be given at a time");
		op = c;
	} else if (c == 'u')
		refresh = 1;
	else if (c == 'y')
		setenv("NIRPKG_NOCONFIRM", "1", 1);
	else if (c == 'v' || c == 'q')
		setenv("NIRPKG_VERBOSE", c == 'v' ? "1" : "0", 1);
	else if (c == 'h') {
		fputs(usage, stdout);
		exit(0);
	} else
		die("unknown flag -%c (see pkg -h)", c);
}

static void
apply_bundle(const char *s)
{
	while (*s) {
		if (*s == 'j') {
			size_t n = strspn(++s, "0123456789");

			if (n)
				set_jobs(xasprintf("%.*s", (int)n, s));
			else
				want_jobs = 1;
			s += n;
			continue;
		}
		apply_flag(*s++);
	}
}

static int
dispatch(int argc, char **argv)
{
	static const char *queries[] = { "s", "search", "n", "info", "l", "list", "f", "files", "o", "owner" };
	char **av = xmalloc(((size_t)argc + 4) * sizeof(*av));
	int n = 0, i;
	size_t k;

	av[n++] = "pkg";
	for (k = 0; k < sizeof(queries) / sizeof(*queries); k += 2)
		if (op == *queries[k])
			av[n++] = (char *)queries[k + 1];
	if (op == 'U')
		av[n++] = "-U";
	if ((op == 'i' || op == 'r') && env_on("NIRPKG_FORCE"))
		av[n++] = "-f";
	if ((op == 'i' || op == 'r') && !argc)
		die("usage: pkg -%c <pkg>...", op);
	for (i = 0; i < argc; i++)
		av[n++] = argv[i];
	av[n] = NULL;
	switch (op) {
	case 'i':
	case 'U':
		return cmd_install(n, av);
	case 'r':
		return cmd_delete(n, av);
	case 'b':
		return cmd_build(n, av, 0);
	case 'd':
		return cmd_build(n, av, 1);
	case 'c':
		return cmd_configure(n, av);
	case 'm':
		return cmd_image(n, av);
	case 'R':
		return cmd_repo(n, av);
	case 'S':
		return cmd_sums(n, av);
	default:
		return cmd_query(n, av);
	}
}

int
main(int argc, char *argv[])
{
	int i = 1, nrest = 0;
	char **rest;
	size_t k;

	if (argc < 2) {
		fputs(usage, stdout);
		return 1;
	}
	if (argv[1][0] != '-') {
		for (k = 0; k < sizeof(ops) / sizeof(*ops); k++)
			if (!strcmp(argv[1], ops[k].name))
				break;
		if (k < sizeof(ops) / sizeof(*ops)) {
			apply_flag(ops[k].flag);
			i++;
		} else if (strspn(argv[1], "iIrsbcdUlfomRSuyvqh0123456789j") == strlen(argv[1])) {
			apply_bundle(argv[1]);
			i++;
		}
	}
	rest = xmalloc((size_t)argc * sizeof(*rest));
	for (; i < argc; i++) {
		const char *a = argv[i];

		if (want_jobs) {
			set_jobs(a);
			want_jobs = 0;
		} else if (!strncmp(a, "--jobs=", 7))
			set_jobs(a + 7);
		else if (!strcmp(a, "--jobs"))
			want_jobs = 1;
		else if (!strcmp(a, "--yes") || !strcmp(a, "--no-confirm"))
			apply_flag('y');
		else if (!strcmp(a, "--verbose"))
			apply_flag('v');
		else if (!strcmp(a, "--quiet"))
			apply_flag('q');
		else if (!strcmp(a, "--help"))
			apply_flag('h');
		else if (!strcmp(a, "--")) {
			while (++i < argc)
				rest[nrest++] = argv[i];
			break;
		} else if (a[0] == '-' && a[1])
			apply_bundle(a + 1);
		else
			rest[nrest++] = argv[i];
	}
	if (want_jobs)
		die("-j needs a job count");
	if (!op && !refresh) {
		fputs(usage, stdout);
		return 1;
	}
	pkg_init();
	if (refresh) {
		char *ua[] = { "-u", NULL };

		cmd_update(1, ua);
		adopt_live();
	}
	return op ? dispatch(nrest, rest) : 0;
}
