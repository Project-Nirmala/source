#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>

int posix_spawn_file_actions_init(posix_spawn_file_actions_t *fa)
{
    fa->n = 0;
    return 0;
}

int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *fa)
{
    int i;

    for (i = 0; i < fa->n; i++)
        if (fa->act[i].kind == 1)
            free(fa->act[i].path);
    fa->n = 0;
    return 0;
}

static struct spawn_action *next_action(posix_spawn_file_actions_t *fa)
{
    if (fa->n >= SPAWN_MAX_ACTIONS)
        return 0;
    return &fa->act[fa->n++];
}

int posix_spawn_file_actions_addopen(posix_spawn_file_actions_t *fa, int fd, const char *path, int oflag, mode_t mode)
{
    struct spawn_action *a = next_action(fa);

    if (!a)
        return ENOMEM;
    a->kind = 1;
    a->fd = fd;
    a->oflag = oflag;
    a->mode = mode;
    a->path = strdup(path);
    if (!a->path) {
        fa->n--;
        return ENOMEM;
    }
    return 0;
}

int posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *fa, int fd)
{
    struct spawn_action *a = next_action(fa);

    if (!a)
        return ENOMEM;
    a->kind = 2;
    a->fd = fd;
    return 0;
}

int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *fa, int fd, int newfd)
{
    struct spawn_action *a = next_action(fa);

    if (!a)
        return ENOMEM;
    a->kind = 3;
    a->fd = fd;
    a->newfd = newfd;
    return 0;
}

int posix_spawnattr_init(posix_spawnattr_t *at)
{
    memset(at, 0, sizeof *at);
    return 0;
}

int posix_spawnattr_destroy(posix_spawnattr_t *at)
{
    (void)at;
    return 0;
}

int posix_spawnattr_setflags(posix_spawnattr_t *at, short flags)
{
    at->flags = flags;
    return 0;
}

int posix_spawnattr_getflags(const posix_spawnattr_t *at, short *flags)
{
    *flags = at->flags;
    return 0;
}

int posix_spawnattr_setsigdefault(posix_spawnattr_t *at, const sigset_t *set)
{
    at->sigdef = *set;
    return 0;
}

int posix_spawnattr_setsigmask(posix_spawnattr_t *at, const sigset_t *set)
{
    at->sigmask = *set;
    return 0;
}

int posix_spawnattr_setpgroup(posix_spawnattr_t *at, pid_t pg)
{
    at->pgroup = pg;
    return 0;
}

static void child_setup(const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *at)
{
    int i, fd;
    struct sigaction sa;

    if (at) {
        if (at->flags & POSIX_SPAWN_SETSIGDEF) {
            memset(&sa, 0, sizeof sa);
            sa.sa_handler = SIG_DFL;
            for (i = 1; i < 32; i++)
                if (sigismember(&at->sigdef, i))
                    sigaction(i, &sa, 0);
        }
        if (at->flags & POSIX_SPAWN_SETSIGMASK)
            sigprocmask(SIG_SETMASK, &at->sigmask, 0);
        if (at->flags & POSIX_SPAWN_SETPGROUP)
            setpgid(0, at->pgroup);
        if (at->flags & POSIX_SPAWN_SETSID)
            setsid();
    }
    if (!fa)
        return;
    for (i = 0; i < fa->n; i++) {
        const struct spawn_action *a = &fa->act[i];

        if (a->kind == 1) {
            fd = open(a->path, a->oflag, a->mode);
            if (fd < 0)
                _exit(127);
            if (fd != a->fd) {
                if (dup2(fd, a->fd) < 0)
                    _exit(127);
                close(fd);
            }
        } else if (a->kind == 2) {
            close(a->fd);
        } else if (a->kind == 3) {
            if (a->fd == a->newfd)
                continue;
            if (dup2(a->fd, a->newfd) < 0)
                _exit(127);
        }
    }
}

int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *at, char *const argv[], char *const envp[])
{
    pid_t p = fork();

    if (p < 0)
        return errno;
    if (p == 0) {
        child_setup(fa, at);
        execve(path, argv, envp);
        _exit(127);
    }
    if (pid)
        *pid = p;
    return 0;
}

int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *at, char *const argv[], char *const envp[])
{
    pid_t p = fork();
    extern char **environ;

    if (p < 0)
        return errno;
    if (p == 0) {
        child_setup(fa, at);
        environ = (char **)envp;
        execvp(file, argv);
        _exit(127);
    }
    if (pid)
        *pid = p;
    return 0;
}
