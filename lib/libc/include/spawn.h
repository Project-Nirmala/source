#ifndef _LIBC_SPAWN_H
#define _LIBC_SPAWN_H

#include <sys/types.h>
#include <signal.h>

#define POSIX_SPAWN_RESETIDS      0x01
#define POSIX_SPAWN_SETPGROUP     0x02
#define POSIX_SPAWN_SETSIGDEF     0x04
#define POSIX_SPAWN_SETSIGMASK    0x08
#define POSIX_SPAWN_SETSCHEDPARAM 0x10
#define POSIX_SPAWN_SETSCHEDULER  0x20
#define POSIX_SPAWN_SETSID        0x40

#define SPAWN_MAX_ACTIONS 32

struct spawn_action {
    int  kind;
    int  fd;
    int  newfd;
    int  oflag;
    mode_t mode;
    char *path;
};

typedef struct {
    int n;
    struct spawn_action act[SPAWN_MAX_ACTIONS];
} posix_spawn_file_actions_t;

typedef struct {
    short    flags;
    pid_t    pgroup;
    sigset_t sigdef;
    sigset_t sigmask;
} posix_spawnattr_t;

int posix_spawn_file_actions_init(posix_spawn_file_actions_t *fa);
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *fa);
int posix_spawn_file_actions_addopen(posix_spawn_file_actions_t *fa, int fd, const char *path, int oflag, mode_t mode);
int posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *fa, int fd);
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *fa, int fd, int newfd);

int posix_spawnattr_init(posix_spawnattr_t *at);
int posix_spawnattr_destroy(posix_spawnattr_t *at);
int posix_spawnattr_setflags(posix_spawnattr_t *at, short flags);
int posix_spawnattr_getflags(const posix_spawnattr_t *at, short *flags);
int posix_spawnattr_setsigdefault(posix_spawnattr_t *at, const sigset_t *set);
int posix_spawnattr_setsigmask(posix_spawnattr_t *at, const sigset_t *set);
int posix_spawnattr_setpgroup(posix_spawnattr_t *at, pid_t pg);

int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *at, char *const argv[], char *const envp[]);
int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *at, char *const argv[], char *const envp[]);

#endif
