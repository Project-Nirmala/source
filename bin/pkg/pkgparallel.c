#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int
main(int argc, char *argv[])
{
	long jobs = sysconf(_SC_NPROCESSORS_ONLN), running = 0;
	int i = 1, keep = 0, failed = 0, eof = 0, st;
	char *line = NULL, **cmd;
	size_t cap = 0, ncmd, k;
	ssize_t len;

	for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
		if (!strcmp(argv[i], "-j") && i + 1 < argc)
			jobs = atol(argv[++i]);
		else if (!strcmp(argv[i], "-k"))
			keep = 1;
		else if (!strcmp(argv[i], "--"))
			break;
		else {
			fprintf(stderr, "usage: pkgparallel [-j jobs] [-k] command [args...] < items\n");
			return 2;
		}
	}
	if (i < argc && !strcmp(argv[i], "--"))
		i++;
	if (i >= argc) {
		fprintf(stderr, "usage: pkgparallel [-j jobs] [-k] command [args...] < items\n");
		return 2;
	}
	if (jobs < 1)
		jobs = 1;
	ncmd = (size_t)(argc - i);
	if (!(cmd = malloc((ncmd + 2) * sizeof(*cmd))))
		return 1;
	for (k = 0; k < ncmd; k++)
		cmd[k] = argv[i + (int)k];
	while (!eof || running > 0) {
		if (!eof && running < jobs && (keep || !failed)) {
			pid_t pid;

			if ((len = getline(&line, &cap, stdin)) < 0) {
				eof = 1;
				continue;
			}
			while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
				line[--len] = 0;
			if (!len)
				continue;
			if ((pid = fork()) < 0) {
				perror("pkgparallel: fork");
				failed = 1;
				eof = 1;
				continue;
			}
			if (pid == 0) {
				cmd[ncmd] = line;
				cmd[ncmd + 1] = NULL;
				execvp(cmd[0], cmd);
				fprintf(stderr, "pkgparallel: cannot run %s: %s\n", cmd[0], strerror(errno));
				_exit(127);
			}
			running++;
			continue;
		}
		if (!eof && !keep && failed)
			eof = 1;
		if (running > 0) {
			pid_t w = wait(&st);

			if (w < 0) {
				if (errno == EINTR)
					continue;
				break;
			}
			running--;
			if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
				failed = 1;
		}
	}
	return failed ? 1 : 0;
}
