#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "engine.h"
#include "ui.h"

static int usage(void)
{
    dprintf(2, "usage: install [-t] [-c file] [-y] [-p base] [-r url] [disk]\n");
    return 1;
}

int main(int argc, char **argv)
{
    static struct inst_profile p;
    char err[160];
    int text_mode = 0, unattended = 0, i, r;

    profile_init(&p);
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t")) {
            text_mode = 1;
        } else if (!strcmp(argv[i], "-y")) {
            unattended = 1;
        } else if (!strcmp(argv[i], "-c") && i + 1 < argc) {
            if (profile_load(&p, argv[++i], err, sizeof(err)) < 0) {
                dprintf(2, "install: %s\n", err);
                return 1;
            }
        } else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            snprintf(p.base, sizeof(p.base), "%s", argv[++i]);
            p.source = SOURCE_NETWORK;
        } else if (!strcmp(argv[i], "-r") && i + 1 < argc) {
            snprintf(p.sys.repo, sizeof(p.sys.repo), "%s", argv[++i]);
        } else if (argv[i][0] == '-') {
            return usage();
        } else {
            snprintf(p.disk, sizeof(p.disk), "%s", argv[i]);
        }
    }
    if (!inst_check_system()) {
        dprintf(2, "install: this system image cannot install itself\n");
        return 1;
    }
    if (unattended) {
        r = ui_run_unattended(&p);
    } else if (text_mode || !isatty(0)) {
        r = ui_text_run(&p);
    } else {
        r = ui_tui_run(&p);
        if (r < 0)
            r = ui_text_run(&p);
    }
    profile_wipe(&p);
    if (getpid() == 1) {
        static char *const init_argv[] = { "init", NULL };
        char c;

        printf("Press Enter to continue to the live system.\n");
        fflush(stdout);
        while (read(0, &c, 1) == 1 && c != '\n')
            ;
        execv("/sbin/init", init_argv);
    }
    return r;
}
