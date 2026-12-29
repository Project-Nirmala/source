#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <netcfg.h>
#include <sys/swap.h>
#include <sys/reboot.h>
#include <signal.h>
#include <sys/ioctl.h>

#define NTTYS 6

static pid_t spawn(const char *path, char *const argv[], char *const envp[])
{
    pid_t pid = fork();

    if (pid == 0) {
        execve(path, argv, envp);
        _exit(127);
    }
    return pid;
}

/* First line of a small settings file into 'out'; returns its length, or -1 if the file is missing/empty. */
static int setting(const char *path, char *out, size_t size)
{
    long n;
    int fd = open(path, O_RDONLY), i;

    if (fd < 0)
        return -1;
    n = read(fd, out, size - 1);
    close(fd);
    if (n <= 0)
        return -1;
    out[n] = 0;
    for (i = 0; out[i] && out[i] != '\n'; i++)
        ;
    out[i] = 0;
    return i ? i : -1;
}

/*
 * Settings written by the installer. Every file is optional: a live system
 * or an older install simply keeps the kernel defaults (US keymap, DHCP).
 */
static void apply_settings(void)
{
    char line[96], *f[4];
    int n, i;

    if ((n = setting("/etc/hostname", line, sizeof(line))) > 0)
        sethostname(line, (size_t)n);
    if (setting("/etc/keymap", line, sizeof(line)) > 0)
        setkeymap(line);
    if (setting("/etc/swap", line, sizeof(line)) > 0 && swapon(line, 0) < 0)
        printf("init: cannot enable swap on %s\n", line);
    if (setting("/etc/network", line, sizeof(line)) > 0 && !strncmp(line, "static ", 7)) {
        struct netcfg cfg;
        char *p = line + 7;

        /* "static IP MASK GATEWAY DNS": split on single spaces */
        memset(&cfg, 0, sizeof(cfg));
        for (i = 0; i < 4; i++) {
            f[i] = p;
            while (*p && *p != ' ')
                p++;
            if (*p)
                *p++ = 0;
        }
        if (!f[3][0] || ip_parse(f[0], &cfg.ip) || ip_parse(f[1], &cfg.mask) || ip_parse(f[2], &cfg.gw) ||
            ip_parse(f[3], &cfg.dns) || netset(&cfg) < 0)
            printf("init: cannot apply the static network settings\n");
    }
}

static void on_power_button(int sig)
{
    (void)sig;
    reboot(RB_POWER_OFF);
}

static pid_t spawn_login(int n, char **envp)
{
    static char *const login_argv[] = { "login", 0 };
    char path[] = "/dev/tty1";
    pid_t pid = fork();
    int fd;

    if (pid != 0) {
        return pid;
    }

    path[8] = '1';
    path[8] += n;

    setsid();
    fd = open(path, O_RDWR);
    if (fd < 0) {
        _exit(127);
    }
    ioctl(fd, TIOCSCTTY, 0);
    dup2(fd, 0);
    dup2(fd, 1);
    dup2(fd, 2);
    if (fd > 2) {
        close(fd);
    }
    execve("/bin/login", login_argv, envp);
    _exit(127);
}

int main(int argc, char **argv, char **envp)
{
    pid_t pid, login[NTTYS];
    int i, st;

    (void)argc;
    (void)argv;
    signal(SIGUSR2, on_power_button);

#if CONFIG_SELFTEST
    {
        static char *const test_argv[] = { "selftest", 0 };

        pid = spawn("/bin/selftest", test_argv, envp);
        if (pid > 0 && waitpid(pid, &st, 0) == pid)
            printf("init: selftest exit status %d\n", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    }
#endif

    write(1, "\033[H\033[2J", 7);
    mkdir("/tmp", 01777);
    mkdir("/root", 0700);
    apply_settings();

    if (!access("/bin/guest-shim", X_OK)) {
        static char *const shim_argv[] = { "guest-shim", 0 };

        spawn("/bin/guest-shim", shim_argv, envp);
    }

    for (i = 0; i < NTTYS; i++)
        login[i] = spawn_login(i, envp);
    for (;;) {
        pid = wait(&st);
        if (pid < 0) {
            usleep(1000000);
            continue;
        }
        for (i = 0; i < NTTYS; i++)
            if (pid == login[i]) {
                usleep(100000);
                login[i] = spawn_login(i, envp);
            }
    }
}
