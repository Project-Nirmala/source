#include <unistd.h>

#include "cmds.h"

static const struct {
	char flag;
	const char *name;
	int (*fn)(int, char **);
} tasks[] = {
	{ 'u', "update", cmd_update },
	{ 'q', "query", cmd_query },
	{ 'r', "resolve", cmd_resolve },
	{ 'd', "delete", cmd_delete },
	{ 'i', "install", cmd_install },
	{ 'b', LIBEXEC "/pkgbuild", NULL },
	{ 'a', LIBEXEC "/pkgadd", NULL },
	{ 'p', "pkgparallel", NULL },
};

int
main(int argc, char *argv[])
{
	size_t i;

	if (argc < 2 || argv[1][0] != '-' || !argv[1][1] || argv[1][2])
		die("usage: pkg -u|-q|-r|-d|-i|-b|-a|-p [args...]");
	pkg_init();
	for (i = 0; i < sizeof(tasks) / sizeof(*tasks); i++) {
		if (tasks[i].flag != argv[1][1])
			continue;
		if (tasks[i].fn)
			return tasks[i].fn(argc - 1, argv + 1);
		argv[1] = (char *)tasks[i].name;
		execvp(argv[1], argv + 1);
		die("cannot run %s", argv[1]);
	}
	die("unknown task: %s", argv[1]);
}
