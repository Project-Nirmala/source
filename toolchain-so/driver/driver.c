#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>

#define MAX_ARGS 1024
#define MAX_FILES 4096

struct opts {
    char *inputs[MAX_FILES];
    int ninputs;
    char *cc1_flags[MAX_ARGS];
    int ncc1;
    char *ld_flags[MAX_ARGS];
    int nld;
    const char *out;
    int bits;
    int stop_s;
    int stop_c;
    int only_pp;
    int save_temps;
    int sysinc;
    int host_as;
    int host_ld;
    int nostdlib;
    int nostartfiles;
    int shared;
    int static_link;
    int pic; /* 0 = unset, 1 = -fPIC/-fpic/-fPIE/-fpie, -1 = -fno-PIC/-fno-pic */
};

static char *self_dir;
static char *temps[MAX_FILES * 2];
static int ntemps;

static void cleanup(void)
{
    int i;

    for (i = 0; i < ntemps; i++)
        unlink(temps[i]);
}

static void fail(const char *msg, const char *arg)
{
    fprintf(stderr, "cc: error: %s '%s'\n", msg, arg);
    cleanup();
    exit(1);
}

static int run(char **argv)
{
    int status;
    int pid;

    pid = fork();
    if (pid < 0)
        fail("cannot fork", argv[0]);
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "cc: error: cannot run '%s'\n", argv[0]);
        _exit(127);
    }
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static char *dir_of(const char *path)
{
    char *d;
    char *slash;

    d = strdup(path);
    slash = strrchr(d, '/');
    if (slash)
        *slash = '\0';
    else
        strcpy(d, ".");
    return d;
}

static char *join(const char *a, const char *b)
{
    char *r;

    r = malloc(strlen(a) + strlen(b) + 2);
    sprintf(r, "%s/%s", a, b);
    return r;
}

static const char *ext_of(const char *path)
{
    const char *dot;

    dot = strrchr(path, '.');
    return dot ? dot : "";
}

static char *swap_ext(const char *path, const char *ext)
{
    char *r;
    char *slash;
    char *dot;

    slash = strrchr(path, '/');
    r = malloc(strlen(path) + strlen(ext) + 1);
    strcpy(r, slash ? slash + 1 : path);
    dot = strrchr(r, '.');
    if (dot)
        *dot = '\0';
    strcat(r, ext);
    return r;
}

static char *make_temp(const char *suffix, int save)
{
    char *name;
    int fd;

    if (save)
        return swap_ext("a", suffix);
    name = strdup("/tmp/ccXXXXXX");
    fd = mkstemp(name);
    if (fd < 0)
        fail("cannot create temporary file", name);
    close(fd);
    temps[ntemps++] = name;
    return name;
}

static int starts(const char *s, const char *pre)
{
    return strncmp(s, pre, strlen(pre)) == 0;
}

static int ignored_with_arg(const char *a)
{
    return strcmp(a, "-MF") == 0 || strcmp(a, "-MT") == 0
        || strcmp(a, "-MQ") == 0 || strcmp(a, "-include") == 0
        || strcmp(a, "-x") == 0 || strcmp(a, "-aux-info") == 0;
}

static void parse_args(int argc, char **argv, struct opts *o)
{
    int i;
    const char *a;

    o->bits = (int)sizeof(void *) * 8;
    for (i = 1; i < argc; i++) {
        a = argv[i];
        if (strcmp(a, "-o") == 0 && i + 1 < argc)
            o->out = argv[++i];
        else if (strcmp(a, "-S") == 0)
            o->stop_s = 1;
        else if (strcmp(a, "-c") == 0)
            o->stop_c = 1;
        else if (strcmp(a, "-E") == 0)
            o->only_pp = 1;
        else if (strcmp(a, "-save-temps") == 0)
            o->save_temps = 1;
        else if (strcmp(a, "-fhost-as") == 0)
            o->host_as = 1;
        else if (strcmp(a, "-fhost-ld") == 0)
            o->host_ld = 1;
        else if (strcmp(a, "-nostdlib") == 0)
            o->nostdlib = 1;
        else if (strcmp(a, "-nostartfiles") == 0)
            o->nostartfiles = 1;
        else if (strcmp(a, "-shared") == 0)
            o->shared = 1;
        else if (strcmp(a, "-fPIC") == 0 || strcmp(a, "-fpic") == 0
                 || strcmp(a, "-fPIE") == 0 || strcmp(a, "-fpie") == 0)
            o->pic = 1;
        else if (strcmp(a, "-fno-PIC") == 0 || strcmp(a, "-fno-pic") == 0
                 || strcmp(a, "-fno-PIE") == 0 || strcmp(a, "-fno-pie") == 0)
            o->pic = -1;
        else if (strcmp(a, "-static") == 0)
            o->static_link = 1;
        else if (strcmp(a, "-rdynamic") == 0)
            o->ld_flags[o->nld++] = "--export-dynamic";
        else if (starts(a, "-Wl,")) {
            char *p = strdup(a + 4);
            char *tok;

            for (tok = strtok(p, ","); tok; tok = strtok(NULL, ","))
                o->ld_flags[o->nld++] = tok;
        } else if (strcmp(a, "-Xlinker") == 0 && i + 1 < argc)
            o->ld_flags[o->nld++] = argv[++i];
        else if ((strcmp(a, "-L") == 0 || strcmp(a, "-l") == 0
                  || strcmp(a, "-z") == 0 || strcmp(a, "-T") == 0
                  || strcmp(a, "-u") == 0) && i + 1 < argc) {
            o->ld_flags[o->nld++] = argv[i];
            o->ld_flags[o->nld++] = argv[i + 1];
            i++;
        } else if (strcmp(a, "-v") == 0 || strcmp(a, "--version") == 0) {
            puts("nircc (Nirmala) 0.1");
            exit(0);
        } else if (strcmp(a, "-dumpmachine") == 0) {
            puts("x86_64-linux-gnu");
            exit(0);
        } else if (strcmp(a, "-no-pie") == 0 || strcmp(a, "-pthread") == 0)
            continue;
        else if (strcmp(a, "-system-headers") == 0)
            o->sysinc = 1;
        else if (strcmp(a, "-m32") == 0)
            o->bits = 32;
        else if (strcmp(a, "-m64") == 0)
            o->bits = 64;
        else if (ignored_with_arg(a)) {
            i++;
        } else if (starts(a, "-std=") || (starts(a, "-W")
                   && !starts(a, "-Wl,"))
                || starts(a, "-f") || starts(a, "-M")
                || starts(a, "-g") || strcmp(a, "-pipe") == 0
                || strcmp(a, "-pedantic") == 0 || starts(a, "-march=")
                || starts(a, "-mtune=") || starts(a, "-m")
                || strcmp(a, "-ansi") == 0 || strcmp(a, "-w") == 0) {
            continue;
        } else if (starts(a, "-D") || starts(a, "-U")
                   || starts(a, "-I") || starts(a, "-O")) {
            if (a[2] == '\0' && i + 1 < argc && a[1] != 'O') {
                char *m = malloc(strlen(argv[i + 1]) + 3);
                sprintf(m, "%s%s", a, argv[i + 1]);
                o->cc1_flags[o->ncc1++] = m;
                i++;
            } else {
                o->cc1_flags[o->ncc1++] = argv[i];
            }
        } else if (strcmp(a, "-isystem") == 0 && i + 1 < argc) {
            char *flag = malloc(strlen(argv[i + 1]) + 3);
            sprintf(flag, "-I%s", argv[++i]);
            o->cc1_flags[o->ncc1++] = flag;
        } else if (a[0] == '-' && a[1] != '\0') {
            o->ld_flags[o->nld++] = argv[i];
        } else if (o->ninputs < MAX_FILES)
            o->inputs[o->ninputs++] = argv[i];
    }
    if (!o->ninputs)
        fail("no input files", "");
}

static char *compile_c(struct opts *o, const char *in, const char *asm_out)
{
    char *argv[MAX_ARGS + 16];
    char bits[8];
    int n;
    int i;

    sprintf(bits, "-m%d", o->bits);
    n = 0;
    argv[n++] = join(self_dir, "nircc");
    argv[n++] = bits;
    for (i = 0; i < o->ncc1; i++)
        argv[n++] = o->cc1_flags[i];
    if (o->sysinc) {
        argv[n++] = "-I/usr/local/include";
        argv[n++] = o->bits == 32 ? "-I/usr/include/i386-linux-gnu"
                                  : "-I/usr/include/x86_64-linux-gnu";
        argv[n++] = "-I/usr/include";
    }
    argv[n] = malloc(strlen(self_dir) + 16);
    sprintf(argv[n++], "-I%s/include", self_dir);
    if (o->only_pp)
        argv[n++] = "-E";
    if (o->pic == 1 || (o->shared && o->pic != -1))
        argv[n++] = "-fPIC";
    argv[n++] = "-o";
    argv[n++] = (char *)asm_out;
    argv[n++] = (char *)in;
    argv[n] = NULL;
    if (run(argv) != 0)
        fail("compilation failed for", in);
    return (char *)asm_out;
}

static int is_exec(const char *path)
{
    return access(path, X_OK) == 0;
}

/* the Nirmala assembler/linker live next to this driver (or in ../as, ../ld) */
static char *find_tool(const char *name, const char *subdir)
{
    char *p;
    char *q;

    p = join(self_dir, name);
    if (is_exec(p))
        return p;
    q = malloc(strlen(self_dir) + strlen(subdir) + strlen(name) + 8);
    sprintf(q, "%s/%s/%s", self_dir, subdir, name);
    if (is_exec(q))
        return q;
    return NULL;
}

static void assemble(struct opts *o, const char *in, const char *obj)
{
    char *argv[8];
    char *niras;

    niras = o->host_as ? NULL : find_tool("niras", "as");
    argv[0] = niras ? niras : "as";
    argv[1] = o->bits == 32 ? "--32" : "--64";
    argv[2] = (char *)in;
    argv[3] = "-o";
    argv[4] = (char *)obj;
    argv[5] = NULL;
    if (run(argv) != 0)
        fail("assembler failed for", in);
}

/* directory holding crt1.o crti.o crtn.o libc.a (static musl) for the 64-bit target */
static char *find_libc(void)
{
    static const char *cands[] = {
        "/usr/lib/x86_64-linux-musl", "/usr/lib/musl", "/usr/local/musl/lib",
        "/usr/local/lib/musl", "/opt/musl/lib"
    };
    const char *env;
    char *p;
    size_t i;

    env = getenv("NIRCC_LIBC");
    if (env && *env) {
        p = join(env, "libc.a");
        if (access(p, R_OK) == 0)
            return strdup(env);
    }
    p = join(self_dir, "lib");
    {
        char *q = join(p, "libc.a");

        if (access(q, R_OK) == 0)
            return p;
    }
    for (i = 0; i < sizeof cands / sizeof cands[0]; i++) {
        p = join(cands[i], "libc.a");
        if (access(p, R_OK) == 0 && access(join(cands[i], "crt1.o"), R_OK) == 0)
            return strdup(cands[i]);
    }
    return NULL;
}

static int link_native(struct opts *o, char **objs, int nobj)
{
    char *argv[MAX_FILES + MAX_ARGS + 16];
    char *nirld;
    char *libc;
    char *out;
    int n;
    int i;

    if (o->host_ld || o->bits != 64)
        return 0;
    nirld = find_tool("nirld", "ld");
    if (!nirld)
        return 0;
    libc = o->nostdlib || o->shared ? NULL : find_libc();
    if (!o->nostdlib && !o->shared && !libc)
        return 0;
    n = 0;
    argv[n++] = nirld;
    if (o->shared)
        argv[n++] = "-shared";
    else if (o->static_link)
        argv[n++] = "-static";
    argv[n++] = "-o";
    out = (char *)(o->out ? o->out : "a.out");
    argv[n++] = out;
    if (libc && !o->nostartfiles) {
        argv[n++] = join(libc, "crt1.o");
        argv[n++] = join(libc, "crti.o");
    }
    for (i = 0; i < nobj; i++)
        argv[n++] = objs[i];
    for (i = 0; i < o->nld; i++)
        argv[n++] = o->ld_flags[i];
    if (libc) {
        argv[n++] = join(libc, "libc.a");
        if (!o->nostartfiles)
            argv[n++] = join(libc, "crtn.o");
    }
    argv[n] = NULL;
    if (run(argv) != 0)
        fail("link failed", out);
    return 1;
}

static void link_all(struct opts *o, char **objs, int nobj)
{
    char *argv[MAX_FILES + MAX_ARGS + 8];
    int n;
    int i;

    if (link_native(o, objs, nobj))
        return;
    n = 0;
    argv[n++] = "cc";
    argv[n++] = o->bits == 32 ? "-m32" : "-m64";
    if (o->shared)
        argv[n++] = "-shared";
    else
        argv[n++] = "-no-pie";
    if (o->static_link)
        argv[n++] = "-static";
    for (i = 0; i < nobj; i++)
        argv[n++] = objs[i];
    for (i = 0; i < o->nld; i++)
        argv[n++] = o->ld_flags[i];
    argv[n++] = "-o";
    argv[n++] = (char *)(o->out ? o->out : "a.out");
    argv[n] = NULL;
    if (run(argv) != 0)
        fail("link failed", argv[n - 1]);
}

int main(int argc, char **argv)
{
    struct opts o;
    char *objs[MAX_FILES];
    char *asm_path;
    char *obj_path;
    const char *ext;
    int nobj;
    int i;

    memset(&o, 0, sizeof o);
    self_dir = dir_of(argv[0]);
    parse_args(argc, argv, &o);
    nobj = 0;
    for (i = 0; i < o.ninputs; i++) {
        ext = ext_of(o.inputs[i]);
        if (strcmp(ext, ".h") == 0) {
            if (o.stop_c && o.out) {
                FILE *f = fopen(o.out, "w");
                if (f)
                    fclose(f);
            }
            continue;
        }
        if (strcmp(ext, ".o") == 0 || strcmp(ext, ".a") == 0
            || strcmp(ext, ".so") == 0 || strstr(o.inputs[i], ".so.")) {
            objs[nobj++] = o.inputs[i];
            continue;
        }
        if (strcmp(ext, ".c") == 0) {
            if (o.only_pp || o.stop_s) {
                asm_path = (char *)(o.out ? o.out
                    : o.only_pp ? "/dev/stdout"
                    : swap_ext(o.inputs[i], ".s"));
            } else {
                asm_path = make_temp(".s", o.save_temps);
                if (o.save_temps)
                    asm_path = swap_ext(o.inputs[i], ".s");
            }
            compile_c(&o, o.inputs[i], asm_path);
            if (o.only_pp || o.stop_s)
                continue;
        } else if (strcmp(ext, ".s") == 0) {
            asm_path = o.inputs[i];
        } else {
            fail("unknown file type", o.inputs[i]);
            return 1;
        }
        if (o.stop_c && o.out && o.ninputs == 1)
            obj_path = (char *)o.out;
        else if (o.stop_c)
            obj_path = swap_ext(o.inputs[i], ".o");
        else
            obj_path = make_temp(".o", 0);
        assemble(&o, asm_path, obj_path);
        objs[nobj++] = obj_path;
    }
    if (!o.only_pp && !o.stop_s && !o.stop_c)
        link_all(&o, objs, nobj);
    cleanup();
    return 0;
}
