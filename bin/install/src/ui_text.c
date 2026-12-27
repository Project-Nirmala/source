#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include "engine.h"
#include "ui.h"

static int readline(const char *prompt, char *buf, size_t size)
{
    size_t n = 0;
    char c;
    long r = 1;

    printf("%s", prompt);
    fflush(stdout);
    while ((r = read(0, &c, 1)) == 1 && c != '\n')
        if (n + 1 < size)
            buf[n++] = c;
    buf[n] = 0;
    return r <= 0 && n == 0 ? -1 : (int)n;
}

static int readsecret(const char *prompt, char *buf, size_t size)
{
    struct termios t, raw;
    int n;

    tcgetattr(0, &t);
    raw = t;
    raw.c_lflag &= ~(unsigned)ECHO;
    tcsetattr(0, TCSANOW, &raw);
    n = readline(prompt, buf, size);
    tcsetattr(0, TCSANOW, &t);
    printf("\n");
    return n;
}

static void ask_password(struct account *a)
{
    char pw[sizeof(a->password)], again[sizeof(a->password)];

    printf("Password for %s\n", a->name);
    if (readsecret("  New password: ", pw, sizeof(pw)) > 0 && readsecret("  Retype: ", again, sizeof(again)) > 0 &&
        !strcmp(pw, again))
        snprintf(a->password, sizeof(a->password), "%s", pw);
    else
        printf("Password not changed (empty or not matching).\n");
    memset(pw, 0, sizeof(pw));
    memset(again, 0, sizeof(again));
}

static int ask_yes(const char *prompt, int def)
{
    char b[8];

    if (readline(prompt, b, sizeof(b)) <= 0)
        return def;
    return b[0] == 'y' || b[0] == 'Y';
}

static void pick_shell(struct account *a)
{
    char b[8];
    int i;

    for (i = 0; shell_choice(i); i++)
        printf("  %d) %s\n", i + 1, shell_choice(i));
    if (readline("Shell: ", b, sizeof(b)) <= 0)
        return;
    i = atoi(b) - 1;
    if (i >= 0 && i < 2)
        snprintf(a->shell, sizeof(a->shell), "%s", shell_choice(i));
}

static void users(struct inst_profile *p)
{
    char b[64];
    unsigned i;
    int n;

    for (;;) {
        printf("\nUsers\n");
        for (i = 0; i < p->nacc; i++)
            printf("  %u) %-12s %-10s %s%s%s\n", i + 1, p->acc[i].name, p->acc[i].shell,
                   p->acc[i].password[0] ? "password set" : "NO PASSWORD", i && p->acc[i].admin ? ", admin" : "",
                   i && p->acc[i].audio ? ", audio" : "");
        if (readline("Number to edit, a = add, r = remove, Enter = back: ", b, sizeof(b)) <= 0)
            return;
        if (!strcmp(b, "a")) {
            if (readline("Username: ", b, sizeof(b)) <= 0)
                continue;
            n = profile_add_user(p, b);
            if (n < 0) {
                printf("Invalid or duplicate name, or the user limit is reached.\n");
                continue;
            }
            ask_password(&p->acc[n]);
            p->acc[n].admin = ask_yes("Allow administration with doas? [Y/n] ", 1);
            p->acc[n].audio = ask_yes("Allow audio access? [Y/n] ", 1);
        } else if (!strcmp(b, "r")) {
            if (readline("Remove which number? ", b, sizeof(b)) > 0 && atoi(b) > 1)
                profile_remove_user(p, (unsigned)atoi(b) - 1);
        } else if ((n = atoi(b) - 1) >= 0 && n < (int)p->nacc) {
            ask_password(&p->acc[n]);
            pick_shell(&p->acc[n]);
            if (n) {
                p->acc[n].admin = ask_yes("Allow administration with doas? [y/N] ", 0);
                p->acc[n].audio = ask_yes("Allow audio access? [y/N] ", 0);
            }
        }
    }
}

static void edit(struct inst_profile *p, const struct field *f)
{
    struct inst_disk disks[INST_MAX_DISKS];
    char b[256];
    const char *c;
    int i, n;

    printf("\n%s: %s\n", f->label, f->help);
    if (f->kind == F_DISK) {
        n = inst_list(disks, INST_MAX_DISKS);
        for (i = 0; i < n; i++)
            printf("  %d) %-8s %8lu MiB  %s%s\n", i + 1, disks[i].name, (unsigned long)disks[i].mib, disks[i].model,
                   disks[i].busy ? "  (in use)" : "");
        if (readline("Disk number: ", b, sizeof(b)) <= 0)
            return;
        i = atoi(b) - 1;
        if (i >= 0 && i < n && !disks[i].busy)
            snprintf(p->disk, sizeof(p->disk), "%s", disks[i].name);
        else
            printf("That disk cannot be used.\n");
        return;
    }
    if (f->choice) {
        for (n = 0; (c = f->choice(n)) != NULL; n++)
            printf("  %d) %s\n", n + 1, c);
        if (readline("Choice: ", b, sizeof(b)) <= 0)
            return;
        i = atoi(b) - 1;
        if (i >= 0 && i < n)
            field_set(p, f, f->choice(i));
        return;
    }
    if (readline(f->kind == F_BOOL ? "yes or no: " : "New value (- to clear): ", b, sizeof(b)) <= 0)
        return;
    if (field_set(p, f, strcmp(b, "-") ? b : "") < 0)
        printf("That value is not valid.\n");
}

static void status(const char *line, void *ctx)
{
    (void)ctx;
    printf("    %s\n", line);
}

static void progress(int step, void *ctx)
{
    (void)ctx;
    if (step < INST_STEPS)
        printf("[%d/%d] %s\n", step + 1, INST_STEPS, inst_step_names[step]);
}

static int perform(struct inst_profile *p)
{
    struct inst_layout lay;
    char err[160];

    if (inst_plan_ex(p->disk, p->esp_mib, p->swap_mib, p->root_mib, &lay, err, sizeof(err)) < 0) {
        dprintf(2, "install: %s\n", err);
        return 1;
    }
    inst_set_status(status, NULL);
    if (inst_run(p, &lay, progress, NULL, err, sizeof(err)) < 0) {
        dprintf(2, "install: %s\n", err);
        return 1;
    }
    printf("\nInstallation finished.\nRemove the install media and boot this disk in UEFI mode.\n");
    if (p->finish != FINISH_ASK) {
        sync();
        inst_power(p->finish == FINISH_POWEROFF);
    }
    return 0;
}

int ui_run_unattended(struct inst_profile *p)
{
    char err[160];

    if (profile_check(p, err, sizeof(err)) < 0) {
        dprintf(2, "install: %s\n", err);
        return 1;
    }
    return perform(p);
}

int ui_text_run(struct inst_profile *p)
{
    int map[64], i, s, n;
    char b[160], v[256], err[160];

    for (;;) {
        printf("\nNirmalaSYS installer\n");
        n = 0;
        for (s = 0; s < SEC_COUNT; s++) {
            if (s == SEC_USERS)
                continue;
            printf("\n %s\n", section_names[s]);
            for (i = 0; i < nfields; i++) {
                if (fields[i].section != s || field_hidden(p, &fields[i]))
                    continue;
                field_get(p, &fields[i], v, sizeof(v));
                map[n++] = i;
                printf("  %2d) %-18s %s\n", n, fields[i].label, v);
            }
        }
        printf("\n   u) Users (%u)   s) Save   l) Load   i) Install   q) Quit\n", p->nacc);
        if (readline("> ", b, sizeof(b)) < 0 || !strcmp(b, "q"))
            return 1;
        if (!strcmp(b, "u")) {
            users(p);
        } else if (!strcmp(b, "s")) {
            if (readline("Save to: ", b, sizeof(b)) > 0)
                printf(profile_save(p, b) < 0 ? "Cannot save.\n" : "Saved. Passwords are not stored.\n");
        } else if (!strcmp(b, "l")) {
            if (readline("Load from: ", b, sizeof(b)) > 0 && profile_load(p, b, err, sizeof(err)) < 0)
                printf("%s\n", err);
        } else if (!strcmp(b, "i")) {
            if (profile_check(p, err, sizeof(err)) < 0) {
                printf("\nCannot install: %s\n", err);
                continue;
            }
            printf("\nAll data on %s will be erased. ", p->disk);
            if (readline("Type yes to continue: ", b, sizeof(b)) >= 0 && !strcmp(b, "yes"))
                return perform(p);
        } else if ((i = atoi(b) - 1) >= 0 && i < n) {
            edit(p, &fields[map[i]]);
        }
    }
}
