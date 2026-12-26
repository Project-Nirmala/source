#include <sys/file.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <grp.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <signal.h>
#include <setjmp.h>
#include <stdlib.h>
#include <time.h>
#include <sys/select.h>
#include <sys/times.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>

static int passed;
static int total;
static int global_value = 1;

static void check(const char *name, int ok)
{
    total++;
    if (ok)
        passed++;
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
}

static int collect(pid_t pid)
{
    int st = -1;

    if (waitpid(pid, &st, 0) != pid)
        return -1;
    return st;
}

static int dir_has(const char *buf, long len, const char *name)
{
    long off = 0;

    while (off < len) {
        const struct dirent *d = (const struct dirent *)(buf + off);

        if (!strcmp(d->d_name, name))
            return 1;
        off += d->d_reclen;
    }
    return 0;
}

static void test_fork_exit(void)
{
    pid_t pid = fork();
    int st;

    if (pid == 0)
        _exit(42);
    st = collect(pid);
    check("fork + wait returns exit status", st >= 0 && WIFEXITED(st) && WEXITSTATUS(st) == 42);
}

static void test_wnohang(void)
{
    pid_t pid = fork();
    int st = 0;

    if (pid == 0) {
        usleep(200000);
        _exit(7);
    }
    check("wait4 WNOHANG on running child returns 0", waitpid(pid, &st, WNOHANG) == 0);
    st = collect(pid);
    check("blocking wait collects slow child", WIFEXITED(st) && WEXITSTATUS(st) == 7);
}

static void test_echild(void)
{
    int st;

    check("wait without children fails with ECHILD", waitpid(-1, &st, 0) < 0 && errno == ECHILD);
}

static void test_signal_status(void)
{
    pid_t pid = fork();
    int st;

    if (pid == 0) {
        int *volatile bad = (int *)0x10;

        *bad = 1;
        _exit(0);
    }
    st = collect(pid);
    check("faulting child reports SIGSEGV", st >= 0 && WIFSIGNALED(st) && WTERMSIG(st) == 11);
}

static void test_pipe_basic(void)
{
    int p[2];
    char buf[16];
    pid_t pid;
    long n;

    pipe(p);
    pid = fork();
    if (pid == 0) {
        close(p[0]);
        write(p[1], "ping", 4);
        _exit(0);
    }
    close(p[1]);
    n = read(p[0], buf, sizeof(buf));
    check("pipe delivers data from child", n == 4 && !memcmp(buf, "ping", 4));
    n = read(p[0], buf, sizeof(buf));
    check("pipe read returns EOF after writers close", n == 0);
    collect(pid);
    close(p[0]);
}

static void test_epipe(void)
{
    int p[2];
    long n;

    pipe(p);
    close(p[0]);
    n = write(p[1], "x", 1);
    check("write to pipe without readers fails with EPIPE", n < 0 && errno == EPIPE);
    close(p[1]);
}

static void test_pipe_large(void)
{
    int p[2];
    char chunk[512];
    char sink[512];
    pid_t pid;
    long total_read = 0, n;
    int i;

    memset(chunk, 'z', sizeof(chunk));
    pipe(p);
    pid = fork();
    if (pid == 0) {
        close(p[0]);
        for (i = 0; i < 24; i++)
            write(p[1], chunk, sizeof(chunk));
        _exit(0);
    }
    close(p[1]);
    while ((n = read(p[0], sink, sizeof(sink))) > 0)
        total_read += n;
    collect(pid);
    close(p[0]);
    check("writer blocks on full pipe and all 12288 bytes arrive", total_read == 24 * 512);
}

static void test_dup2_exec(void)
{
    static char *const args[] = { "utest", 0 };
    static char *const env[] = { 0 };
    int p[2];
    char buf[128];
    pid_t pid;
    long n, got = 0;
    int st;

    pipe(p);
    pid = fork();
    if (pid == 0) {
        dup2(p[1], 1);
        close(p[0]);
        close(p[1]);
        execve("/bin/utest", args, env);
        _exit(127);
    }
    close(p[1]);
    while ((n = read(p[0], buf + got, sizeof(buf) - 1 - (size_t)got)) > 0)
        got += n;
    buf[got] = 0;
    st = collect(pid);
    close(p[0]);
    check("dup2 + exec redirects child stdout into pipe", strstr(buf, "usage") != 0);
    check("exec'd child exit status propagates", WIFEXITED(st) && WEXITSTATUS(st) == 2);
}

static void test_isolation(void)
{
    pid_t pid = fork();

    if (pid == 0) {
        global_value = 2;
        _exit(0);
    }
    collect(pid);
    check("child writes do not affect parent memory", global_value == 1);
}

static void test_shared_offset(void)
{
    char ref[16], a[8], b[8], c[8];
    int fd, rfd, fd2;
    pid_t pid;

    rfd = open("/etc/motd", O_RDONLY);
    read(rfd, ref, sizeof(ref));
    close(rfd);

    fd = open("/etc/motd", O_RDONLY);
    pid = fork();
    if (pid == 0) {
        read(fd, a, 4);
        _exit(0);
    }
    collect(pid);
    read(fd, b, 4);
    check("forked descriptors share the file offset", !memcmp(b, ref + 4, 4));

    fd2 = dup(fd);
    read(fd, b, 3);
    read(fd2, c, 3);
    check("dup shares the file offset", !memcmp(c, ref + 11, 3));
    close(fd);
    close(fd2);
}

static void test_reparent(void)
{
    int p[2];
    char c = 0;
    pid_t pid;

    pipe(p);
    pid = fork();
    if (pid == 0) {
        pid_t g = fork();

        if (g == 0) {
            char v;

            usleep(200000);
            v = (char)('0' + getppid());
            write(p[1], &v, 1);
            _exit(0);
        }
        _exit(0);
    }
    close(p[1]);
    collect(pid);
    read(p[0], &c, 1);
    close(p[0]);
    check("orphaned grandchild is reparented to init", c == '1');
}

static void test_dirs(void)
{
    static char buf[16384];
    char cwd[64];
    long n;
    int fd;

    fd = open("/bin", O_RDONLY);
    n = 0;
    if (fd >= 0) {
        long got;

        while (n < (long)sizeof(buf) - 1024 && (got = getdents64(fd, buf + n, sizeof(buf) - n)) > 0)
            n += got;
    }
    check("getdents lists directory entries",
          n > 0 && dir_has(buf, n, ".") && dir_has(buf, n, "..") &&
          dir_has(buf, n, "ttydemo") && dir_has(buf, n, "selftest"));
    if (fd >= 0)
        close(fd);

    check("chdir to a directory succeeds", chdir("/bin") == 0);
    check("getcwd reports the new directory", getcwd(cwd, sizeof(cwd)) && !strcmp(cwd, "/bin"));
    fd = open("utest", O_RDONLY);
    check("relative open resolves against cwd", fd >= 0);
    if (fd >= 0)
        close(fd);
    check("chdir to missing path fails with ENOENT", chdir("/nope") < 0 && errno == ENOENT);
    check("chdir to a file fails with ENOTDIR", chdir("/etc/motd") < 0 && errno == ENOTDIR);
    check("chdir back to root", chdir("/") == 0 && getcwd(cwd, sizeof(cwd)) && !strcmp(cwd, "/"));
}

static int fork_cycle(int i)
{
    int p[2];
    pid_t pid;
    int st;

    if (pipe(p) < 0)
        return 0;
    pid = fork();
    if (pid < 0)
        return 0;
    if (pid == 0) {
        close(p[0]);
        write(p[1], "x", 1);
        _exit(i & 0x7F);
    }
    close(p[0]);
    close(p[1]);
    return waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == (i & 0x7F);
}

static void test_no_leak(void)
{
    struct sysinfo before, after;
    long delta;
    int i, ok = 1;

    for (i = 0; i < 30; i++)
        ok &= fork_cycle(i);
    sysinfo(&before);
    for (i = 0; i < 600; i++)
        ok &= fork_cycle(i);
    sysinfo(&after);
    delta = (long)before.freeram - (long)after.freeram;
    printf("selftest: free memory delta after 600 cycles: %d bytes\n", (int)delta);
    check("600 fork/pipe/exit/wait cycles leak no more than 64 KiB", ok && delta <= 65536);
}

static volatile int hits[32];
static volatile int usr2_seen_inside;

static void count_sig(int sig) { hits[sig]++; }

static void check_samask(int sig)
{
    int before = hits[SIGUSR2];

    hits[sig]++;
    raise(SIGUSR2);
    usr2_seen_inside = hits[SIGUSR2] != before;
}

static void clobber_fpu(int sig)
{
    hits[sig]++;
    __asm__ volatile("pxor %%xmm7, %%xmm7" ::: "xmm7");
}

static void handle(int sig, void (*fn)(int), int flags)
{
    struct sigaction sa = { .sa_handler = fn, .sa_flags = flags };

    sigaction(sig, &sa, 0);
    hits[sig] = 0;
}

static pid_t kill_later(int sig, unsigned usec)
{
    pid_t pid = fork();

    if (pid == 0) {
        usleep(usec);
        kill(getppid(), sig);
        _exit(0);
    }
    return pid;
}

static void reap(pid_t pid)
{
    while (waitpid(pid, 0, 0) < 0 && errno == EINTR)
        ;
}

static int blocked(int sig)
{
    sigset_t cur;

    sigprocmask(SIG_BLOCK, 0, &cur);
    return sigismember(&cur, sig);
}

static void test_suspend(void)
{
    sigset_t block, none, pend;
    struct tms tms;
    clock_t t0, t1;
    pid_t pid;
    int r;

    sigemptyset(&none);
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    sigaddset(&block, SIGUSR2);
    handle(SIGUSR1, count_sig, 0);
    handle(SIGUSR2, count_sig, 0);
    sigprocmask(SIG_BLOCK, &block, 0);

    t0 = times(&tms);
    pid = kill_later(SIGUSR1, 300000);
    r = sigsuspend(&none);
    t1 = times(&tms);
    check("sigsuspend sleeps until a handler has run",
          r == -1 && errno == EINTR && hits[SIGUSR1] == 1 && t1 - t0 >= 25);
    check("sigsuspend puts the old mask back", blocked(SIGUSR1) && blocked(SIGUSR2));
    reap(pid);

    raise(SIGUSR1);
    raise(SIGUSR2);
    sigpending(&pend);
    check("two blocked signals are both pending",
          sigismember(&pend, SIGUSR1) && sigismember(&pend, SIGUSR2));
    hits[SIGUSR1] = hits[SIGUSR2] = 0;
    sigsuspend(&none);
    check("an already pending signal ends sigsuspend", hits[SIGUSR1] + hits[SIGUSR2] >= 1);
    sigprocmask(SIG_UNBLOCK, &block, 0);
    check("no pending signal is lost", hits[SIGUSR1] == 1 && hits[SIGUSR2] == 1);

    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    handle(SIGCHLD, count_sig, 0);
    sigprocmask(SIG_BLOCK, &block, 0);
    pid = fork();
    if (pid == 0)
        _exit(0);
    while (!hits[SIGCHLD])
        sigsuspend(&none);
    check("sigsuspend wakes for SIGCHLD", waitpid(pid, 0, WNOHANG) == pid);
    sigprocmask(SIG_UNBLOCK, &block, 0);
    signal(SIGCHLD, SIG_DFL);
}

static void test_sigaction(void)
{
    struct sigaction sa = { .sa_handler = check_samask };
    struct timespec req = { .tv_sec = 0, .tv_nsec = 300000000 }, rem;
    int p[2];
    char c = 0;
    pid_t pid, killer;
    ssize_t n;

    handle(SIGUSR2, count_sig, 0);
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGUSR2);
    sigaction(SIGUSR1, &sa, 0);
    raise(SIGUSR1);
    check("sa_mask holds a signal until the handler returns",
          !usr2_seen_inside && hits[SIGUSR2] == 1);

    signal(SIGUSR1, SIG_IGN);
    pid = kill_later(SIGUSR1, 100000);
    check("an ignored signal does not interrupt nanosleep", nanosleep(&req, &rem) == 0);
    reap(pid);

    handle(SIGUSR1, count_sig, 0);
    pid = kill_later(SIGUSR1, 100000);
    req.tv_sec = 5;
    check("nanosleep reports the time left",
          nanosleep(&req, &rem) < 0 && errno == EINTR && rem.tv_sec >= 3 && rem.tv_sec <= 5);
    reap(pid);

    handle(SIGALRM, count_sig, 0);
    alarm(1);
    check("sleep returns the unslept seconds", sleep(5) >= 3 && hits[SIGALRM] == 1);

    for (int restart = 1; restart >= 0; restart--) {
        handle(SIGUSR1, count_sig, restart ? SA_RESTART : 0);
        pipe(p);
        pid = fork();
        if (pid == 0) {
            usleep(100000);
            kill(getppid(), SIGUSR1);
            usleep(300000);
            write(p[1], "x", 1);
            _exit(0);
        }
        n = read(p[0], &c, 1);
        if (restart)
            check("SA_RESTART resumes a blocked read", n == 1 && c == 'x' && hits[SIGUSR1] == 1);
        else
            check("without SA_RESTART the read fails with EINTR", n < 0 && errno == EINTR);
        reap(pid);
        close(p[0]);
        close(p[1]);
    }

    handle(SIGUSR1, count_sig, SA_RESETHAND);
    raise(SIGUSR1);
    sigaction(SIGUSR1, 0, &sa);
    check("SA_RESETHAND restores the default", hits[SIGUSR1] == 1 && sa.sa_handler == SIG_DFL);

    killer = fork();
    if (killer == 0) {
        setpgid(0, 0);
        handle(SIGUSR1, count_sig, 0);
        _exit(kill(0, SIGUSR1) == 0 && hits[SIGUSR1] == 1 ? 0 : 1);
    }
    check("kill(0) signals the caller's process group", collect(killer) == 0);
}

static sigjmp_buf jb;

static void jump_out(int sig)
{
    siglongjmp(jb, sig);
}

static void test_libc_signals(void)
{
    struct timespec ts = { .tv_sec = 5 };
    sigset_t block, none;
    unsigned long long before = 0x1122334455667788ULL, after = 0;
    pid_t pid;
    int st;

    handle(SIGUSR1, jump_out, 0);
    if (!sigsetjmp(jb, 1))
        raise(SIGUSR1);
    check("siglongjmp restores the signal mask", !blocked(SIGUSR1));

    handle(SIGUSR1, clobber_fpu, 0);
    __asm__ volatile("movq %0, %%xmm7\n\t"
                     "syscall\n\t"
                     "movq %%xmm7, %1"
                     : "+r"(before), "=r"(after)
                     : "a"(62L), "D"((long)getpid()), "S"((long)SIGUSR1)
                     : "rcx", "r11", "xmm7", "memory");
    check("a handler does not disturb SSE registers", hits[SIGUSR1] == 1 && after == before);

    handle(SIGUSR1, count_sig, 0);
    sigemptyset(&none);
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    sigprocmask(SIG_BLOCK, &block, 0);
    pid = kill_later(SIGUSR1, 100000);
    check("pselect unblocks and waits atomically",
          pselect(0, 0, 0, 0, &ts, &none) < 0 && errno == EINTR && hits[SIGUSR1] == 1 &&
          blocked(SIGUSR1));
    sigprocmask(SIG_UNBLOCK, &block, 0);
    reap(pid);

    pid = fork();
    if (pid == 0)
        abort();
    st = collect(pid);
    check("abort dies by SIGABRT", WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT);
}

static pid_t spawn_job(void (*body)(int), int fd)
{
    pid_t pid = fork();

    if (pid == 0) {
        setpgid(0, 0);
        body(fd);
        _exit(1);
    }
    setpgid(pid, pid);
    return pid;
}

static void read_body(int fd)
{
    char c = 0;

    _exit(read(fd, &c, 1) == 1 && c == 'x' ? 0 : 1);
}

static void sleep_body(int fd)
{
    struct timespec ts = { .tv_sec = 0, .tv_nsec = 400000000 };

    (void)fd;
    _exit(nanosleep(&ts, 0) == 0 ? 0 : 1);
}

static void test_job_control(void)
{
    int p[2], st;
    pid_t pid;

    pipe(p);
    pid = spawn_job(read_body, p[0]);
    usleep(100000);
    kill(pid, SIGTSTP);
    st = 0;
    check("SIGTSTP stops a child and WUNTRACED reports it",
          waitpid(pid, &st, WUNTRACED) == pid && WIFSTOPPED(st) && WSTOPSIG(st) == SIGTSTP &&
          !WIFSIGNALED(st) && !WIFEXITED(st));
    check("a stop is reported only once", waitpid(pid, &st, WUNTRACED | WNOHANG) == 0);
    write(p[1], "x", 1);
    usleep(100000);
    check("a stopped process does not run", waitpid(pid, &st, WNOHANG) == 0);
    kill(pid, SIGCONT);
    check("WCONTINUED reports SIGCONT",
          waitpid(pid, &st, WCONTINUED) == pid && WIFCONTINUED(st));
    st = collect(pid);
    check("a blocked read survives stop and continue", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    close(p[0]);
    close(p[1]);

    pid = spawn_job(sleep_body, -1);
    usleep(100000);
    kill(pid, SIGSTOP);
    waitpid(pid, &st, WUNTRACED);
    kill(pid, SIGCONT);
    st = collect(pid);
    check("nanosleep survives stop and continue", WIFEXITED(st) && WEXITSTATUS(st) == 0);

    pid = spawn_job(sleep_body, -1);
    kill(pid, SIGSTOP);
    waitpid(pid, &st, WUNTRACED);
    kill(pid, SIGKILL);
    st = collect(pid);
    check("SIGKILL ends a stopped process", WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
}

static int run_child(void (*body)(void))
{
    pid_t pid = fork();
    int st = 0;

    if (pid == 0) {
        body();
        _exit(0);
    }
    waitpid(pid, &st, 0);
    return st;
}

static void guard_body(void)
{
    volatile char *p = mmap(0, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    (void)p[0];
}

static void reprotect_body(void)
{
    char *p = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    p[0] = 7;
    mprotect(p, 4096, PROT_NONE);
    if (fork() == 0)
        _exit(0);
    mprotect(p, 4096, PROT_READ);
    _exit(p[0] == 7 ? 0 : 1);
}

static void stranger_body(void)
{
    pid_t group = getpgrp();

    setpgid(0, 0);
    if (setgid(1000) || setuid(1000))
        _exit(1);
    if (kill(-group, SIGKILL) == 0 || errno != EPERM)
        _exit(2);
    if (access("/etc/shadow", R_OK) == 0 || errno != EACCES)
        _exit(3);
}

static void groups_body(void)
{
    gid_t in = 50, out = 0;
    int fd = open("/tmp/grp", O_CREAT | O_WRONLY, 0600);

    close(fd);
    chown("/tmp/grp", 0, 50);
    chmod("/tmp/grp", 0040);
    if (setgroups(1, &in) || getgroups(1, &out) != 1 || out != 50)
        _exit(1);
    if (setgid(1000) || setuid(1000))
        _exit(2);
    fd = open("/tmp/grp", O_RDONLY);
    _exit(fd >= 0 ? 0 : 3);
}

static void jail_body(void)
{
    char cwd[64];

    mkdir("/tmp/jail", 0755);
    close(open("/tmp/jail/inside", O_CREAT | O_WRONLY, 0600));
    if (chroot("/tmp/jail") || chdir("/"))
        _exit(1);
    if (access("/inside", F_OK) || access("/../../inside", F_OK))
        _exit(2);
    if (access("/etc/motd", F_OK) == 0)
        _exit(3);
    if (!getcwd(cwd, sizeof(cwd)) || strcmp(cwd, "/"))
        _exit(4);
}

static void lock_body(void)
{
    int fd = open("/tmp/lock", O_RDWR);

    if (flock(fd, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK)
        _exit(1);
    if (flock(fd, LOCK_EX))
        _exit(2);
}

static void test_locks(void)
{
    int fd, st = 0;
    pid_t pid;

    st = run_child(jail_body);
    check("chroot confines path lookup", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    fd = open("/tmp/lock", O_CREAT | O_RDWR, 0600);
    check("flock takes an exclusive lock", flock(fd, LOCK_EX) == 0);
    pid = fork();
    if (pid == 0) {
        close(fd);
        lock_body();
        _exit(0);
    }
    usleep(200000);
    check("second locker waits", waitpid(pid, &st, WNOHANG) == 0);
    flock(fd, LOCK_UN);
    waitpid(pid, &st, 0);
    check("unlock wakes the waiter", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    close(fd);
}

static void test_beta(void)
{
    char c = 0;
    int fd, st;

    st = run_child(guard_body);
    check("PROT_NONE page faults on read", WIFSIGNALED(st) && WTERMSIG(st) == SIGSEGV);
    st = run_child(reprotect_body);
    check("PROT_NONE page keeps its data", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    st = run_child(stranger_body);
    check("kill and access enforce permissions", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    st = run_child(groups_body);
    check("supplementary groups grant access", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    fd = open("/tmp/prw", O_CREAT | O_RDWR | O_TRUNC, 0600);
    check("pwrite and pread keep the file offset",
          pwrite(fd, "ab", 2, 3) == 2 && pread(fd, &c, 1, 4) == 1 && c == 'b' &&
          lseek(fd, 0, SEEK_CUR) == 0);
    close(fd);
}

static void test_special_files(void)
{
    char buf[8] = { 0 };
    struct stat st;
    int fd, rd, ws;
    pid_t pid;

    unlink("/tmp/fifo");
    unlink("/tmp/null");
    check("mkfifo creates a FIFO", mkfifo("/tmp/fifo", 0600) == 0 && !stat("/tmp/fifo", &st) && S_ISFIFO(st.st_mode));
    check("mkfifo refuses an existing path", mkfifo("/tmp/fifo", 0600) < 0 && errno == EEXIST);
    check("nonblocking write open without reader is ENXIO",
          open("/tmp/fifo", O_WRONLY | O_NONBLOCK) < 0 && errno == ENXIO);
    pid = fork();
    if (pid == 0) {
        fd = open("/tmp/fifo", O_WRONLY);
        _exit(write(fd, "fifo", 4) == 4 ? 0 : 1);
    }
    rd = open("/tmp/fifo", O_RDONLY);
    check("FIFO carries data between processes", rd >= 0 && read(rd, buf, 4) == 4 && !memcmp(buf, "fifo", 4));
    waitpid(pid, &ws, 0);
    check("FIFO reports EOF after the writer exits", read(rd, buf, 4) == 0);
    close(rd);
    unlink("/tmp/fifo");
    check("mknod creates a null device", mknod("/tmp/null", S_IFCHR | 0666, 0x103) == 0);
    fd = open("/tmp/null", O_RDWR);
    check("device node behaves like /dev/null", fd >= 0 && write(fd, "x", 1) == 1 && read(fd, buf, 1) == 0);
    close(fd);
    unlink("/tmp/null");
}

static void test_chroot(void)
{
    int ws = -1;
    pid_t pid;

    mkdir("/tmp/jail", 0755);
    close(open("/tmp/jail/marker", O_CREAT | O_WRONLY, 0644));
    pid = fork();
    if (pid == 0)
        _exit(chroot("/tmp/jail") || chdir("/") || access("/marker", 0) || access("/../../bin", 0) == 0);
    waitpid(pid, &ws, 0);
    check("chroot confines path lookup", WIFEXITED(ws) && WEXITSTATUS(ws) == 0);
    unlink("/tmp/jail/marker");
    rmdir("/tmp/jail");
}

static void test_priority(void)
{
    int ws = -1;
    pid_t pid = fork();

    if (pid == 0) {
        if (setpriority(PRIO_PROCESS, 0, 5) || getpriority(PRIO_PROCESS, 0) != 5)
            _exit(1);
        if (setuid(1000) || setpriority(PRIO_PROCESS, 0, 10))
            _exit(2);
        _exit(setpriority(PRIO_PROCESS, 0, 0) < 0 && errno == EACCES ? 0 : 3);
    }
    waitpid(pid, &ws, 0);
    check("setpriority and getpriority enforce limits", WIFEXITED(ws) && WEXITSTATUS(ws) == 0);
}

static void test_tcp_loopback(void)
{
    static char block[8192];
    struct sockaddr_in a;
    size_t total = 1 << 20, got = 0, sent = 0;
    int s = socket(AF_INET, SOCK_STREAM, 0), c, ws = -1, ok = 1;
    ssize_t n;
    pid_t pid;

    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(4321);
    a.sin_addr.s_addr = htonl(0x7F000001);
    check("listen on loopback", s >= 0 && !bind(s, (struct sockaddr *)&a, sizeof(a)) && !listen(s, 4));
    pid = fork();
    if (pid == 0) {
        c = socket(AF_INET, SOCK_STREAM, 0);
        if (connect(c, (struct sockaddr *)&a, sizeof(a)))
            _exit(1);
        for (got = 0; got < sizeof(block); got++)
            block[got] = (char)got;
        while (sent < total) {
            if ((n = send(c, block, sizeof(block), 0)) != sizeof(block))
                _exit(2);
            sent += (size_t)n;
        }
        close(c);
        _exit(0);
    }
    c = accept(s, 0, 0);
    while ((n = read(c, block, sizeof(block))) > 0) {
        ssize_t i;

        for (i = 0; i < n; i++)
            ok &= block[i] == (char)((got + (size_t)i) % sizeof(block));
        got += (size_t)n;
    }
    waitpid(pid, &ws, 0);
    check("1 MiB arrives intact over TCP after close", c >= 0 && ok && got == total && WIFEXITED(ws) && !WEXITSTATUS(ws));
    close(c);
    close(s);
}

int main(void)
{
    test_special_files();
    test_chroot();
    test_priority();
    test_tcp_loopback();
    test_fork_exit();
    test_wnohang();
    test_echild();
    test_signal_status();
    test_pipe_basic();
    test_epipe();
    test_pipe_large();
    test_dup2_exec();
    test_isolation();
    test_shared_offset();
    test_reparent();
    test_dirs();
    test_suspend();
    test_sigaction();
    test_libc_signals();
    test_job_control();
    test_beta();
    test_locks();
    test_no_leak();
    printf("selftest: %d/%d passed\n", passed, total);
    return passed == total ? 0 : 1;
}
