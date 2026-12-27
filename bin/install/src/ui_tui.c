#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "engine.h"
#include "tui.h"
#include "ui.h"

#define SIDE 18
#define MAXROWS 32
#define SAVE_PATH "/tmp/install.conf"

enum { A_REVIEW = SEC_COUNT, A_SAVE, A_LOAD, A_QUIT, SIDE_COUNT };

static int rows, cols, wh, ww, wy, wx;

static const char *side_name(int i)
{
    static const char *const actions[] = { "Install", "Save settings", "Load settings", "Quit" };

    return i < SEC_COUNT ? section_names[i] : actions[i - SEC_COUNT];
}

static void bar(const char *help)
{
    tui_style(TUI_BAR);
    tui_abs(rows - 1, 0, " %-*.*s", cols - 1, cols - 1, help);
    tui_style(TUI_BASE);
}

static void begin(const char *title, const char *help)
{
    tui_size(&rows, &cols);
    wh = rows - 4 < 20 ? rows - 4 : 20;
    ww = cols - 2 < 78 ? cols - 2 : 78;
    wy = (rows - wh) / 2;
    wx = (cols - ww) / 2;
    tui_origin(0, 0);
    tui_style(TUI_BASE);
    tui_fill(0, 0, rows, cols);
    tui_style(TUI_BAR);
    tui_abs(0, 0, "%-*.*s", cols, cols, " NirmalaSYS installer");
    bar(help);
    tui_origin(wy, wx);
    tui_box(0, 0, wh, ww);
    tui_style(TUI_TITLE);
    tui_at(0, 2, " %s ", title);
    tui_style(TUI_BASE);
}

static void text(int y, const char *s)
{
    tui_at(y, 3, "%-*.*s", ww - 6, ww - 6, s);
}

static void list(int y, int x, int w, int vis, const char *const *items, int n, int sel, int focus)
{
    int i, top = sel >= vis ? sel - vis + 1 : 0;

    for (i = 0; i < vis && top + i < n; i++) {
        int k = top + i;

        tui_style(k == sel ? (focus ? TUI_SEL : TUI_BOLD) : TUI_BASE);
        tui_at(y + i, x, "%-*.*s", w, w, items[k]);
    }
    tui_style(TUI_BASE);
    if (n > vis) {
        tui_at(y, x + w, "%c", top > 0 ? '^' : ' ');
        tui_at(y + vis - 1, x + w, "%c", top + vis < n ? 'v' : ' ');
    }
}

static int step(int sel, int ch, int n)
{
    if (ch == TUI_DOWN || ch == 'j')
        return (sel + 1) % n;
    if (ch == TUI_UP || ch == 'k')
        return (sel + n - 1) % n;
    return sel;
}

static int choose(const char *title, const char *prompt, const char *const *items, int n, int sel)
{
    int ch;

    if (sel < 0 || sel >= n)
        sel = 0;
    for (;;) {
        begin(title, "Up/Down: move   Enter: choose   Esc: back");
        text(2, prompt);
        list(4, 3, ww - 7, wh - 5, items, n, sel, 1);
        ch = tui_key();
        if (ch == '\n' || ch == '\r')
            return sel;
        if (ch == 27 || ch == 'q')
            return -1;
        sel = step(sel, ch, n);
    }
}

static void note(const char *title, const char *line)
{
    static const char *const ok[] = { "Continue" };

    choose(title, line, ok, 1, 0);
}

static int input(const char *title, const char *prompt, char *buf, size_t size, int secret)
{
    size_t n = strlen(buf);
    int ch, i, field, from;

    begin(title, "Enter: accept   Esc: cancel   Ctrl-U: clear");
    text(2, prompt);
    field = ww - 9;
    tui_cursor(1);
    for (;;) {
        from = n > (size_t)field ? (int)n - field : 0;
        tui_at(4, 3, "> %*s", field, "");
        tui_at(4, 5, "%s", "");
        for (i = from; i < (int)n; i++)
            tui_putc(secret ? '*' : (unsigned char)buf[i]);
        ch = tui_key();
        if (ch == '\n' || ch == '\r' || ch == 27)
            break;
        if (ch == 21)
            buf[n = 0] = 0;
        else if ((ch == 127 || ch == 8) && n)
            buf[--n] = 0;
        else if (ch >= 32 && ch < 127 && n + 1 < size) {
            buf[n++] = (char)ch;
            buf[n] = 0;
        }
    }
    tui_cursor(0);
    return ch == 27 ? -1 : 0;
}

static void set_password(struct account *a)
{
    char pw[sizeof(a->password)] = "", again[sizeof(a->password)] = "", line[96];

    snprintf(line, sizeof(line), "New password for %s:", a->name);
    if (input("Password", line, pw, sizeof(pw), 1) == 0 &&
        input("Password", "Type it again:", again, sizeof(again), 1) == 0) {
        if (!pw[0] || strcmp(pw, again))
            note("Password", "Empty or not matching. Nothing changed.");
        else
            snprintf(a->password, sizeof(a->password), "%s", pw);
    }
    memset(pw, 0, sizeof(pw));
    memset(again, 0, sizeof(again));
}

static void edit_user(struct inst_profile *p, unsigned u)
{
    struct account *a = &p->acc[u];
    char lines[5][64];
    const char *items[5], *shells[2];
    int i, sel = 0, n = u ? 5 : 2;

    for (i = 0; i < 5; i++)
        items[i] = lines[i];
    for (;;) {
        snprintf(lines[0], 64, "Password        %s", a->password[0] ? "set" : "NOT SET");
        snprintf(lines[1], 64, "Shell           %s", a->shell);
        snprintf(lines[2], 64, "Administrator   %s", a->admin ? "yes" : "no");
        snprintf(lines[3], 64, "Audio access    %s", a->audio ? "yes" : "no");
        snprintf(lines[4], 64, "Remove this user");
        sel = choose(a->name, "Change the account:", items, n, sel);
        if (sel < 0)
            return;
        if (sel == 0) {
            set_password(a);
        } else if (sel == 1) {
            shells[0] = shell_choice(0);
            shells[1] = shell_choice(1);
            i = choose("Shell", "Login shell:", shells, 2, !strcmp(a->shell, shells[1]));
            if (i >= 0)
                snprintf(a->shell, sizeof(a->shell), "%s", shells[i]);
        } else if (sel == 2) {
            a->admin = !a->admin;
        } else if (sel == 3) {
            a->audio = !a->audio;
        } else {
            profile_remove_user(p, u);
            return;
        }
    }
}

static void add_user(struct inst_profile *p)
{
    char name[32] = "";
    int n;

    if (input("New user", "Username (a-z, 0-9, '_', '-'):", name, sizeof(name), 0) < 0 || !name[0])
        return;
    n = profile_add_user(p, name);
    if (n < 0) {
        note("New user", "Invalid or duplicate name, or the user limit is reached.");
        return;
    }
    set_password(&p->acc[n]);
    edit_user(p, (unsigned)n);
}

static void pick_disk(struct inst_profile *p)
{
    struct inst_disk d[INST_MAX_DISKS];
    char lines[INST_MAX_DISKS][96];
    const char *items[INST_MAX_DISKS];
    int i, n = inst_list(d, INST_MAX_DISKS), sel = 0;

    if (!n) {
        note("Target disk", "No disks were found.");
        return;
    }
    for (i = 0; i < n; i++) {
        snprintf(lines[i], sizeof(lines[i]), "%-8s %8lu MiB  %s%s", d[i].name, (unsigned long)d[i].mib, d[i].model,
                 d[i].busy ? "  (in use)" : "");
        items[i] = lines[i];
        if (!strcmp(d[i].name, p->disk))
            sel = i;
    }
    i = choose("Target disk", "Everything on the chosen disk will be erased.", items, n, sel);
    if (i < 0)
        return;
    if (d[i].busy)
        note("Target disk", "That disk holds the running system.");
    else
        snprintf(p->disk, sizeof(p->disk), "%s", d[i].name);
}

static void edit_field(struct inst_profile *p, const struct field *f)
{
    const char *items[64], *c;
    char v[256];
    int i, n, cur = 0;

    field_get(p, f, v, sizeof(v));
    if (f->kind == F_DISK) {
        pick_disk(p);
    } else if (f->kind == F_BOOL) {
        field_set(p, f, strcmp(v, "yes") ? "yes" : "no");
    } else if (f->choice) {
        for (n = 0; n < 64 && (c = f->choice(n)) != NULL; n++) {
            items[n] = c;
            if (!strcmp(c, v))
                cur = n;
        }
        i = choose(f->label, f->help, items, n, cur);
        if (i >= 0)
            field_set(p, f, items[i]);
    } else if (input(f->label, f->help, v, f->size < sizeof(v) && f->kind == F_TEXT ? f->size : sizeof(v), 0) == 0) {
        if (field_set(p, f, v) < 0)
            note(f->label, "That value is not valid. Nothing changed.");
    }
}

static int section_rows(const struct inst_profile *p, int s, char lines[MAXROWS][80], int *map)
{
    char v[256];
    unsigned u;
    int i, n = 0;

    if (s == SEC_USERS) {
        for (u = 0; u < p->nacc; u++) {
            snprintf(lines[n], 80, "%-16s %s", p->acc[u].name, p->acc[u].password[0] ? p->acc[u].shell : "NO PASSWORD");
            map[n++] = (int)u;
        }
        if (p->nacc < MKROOT_MAX_ACCOUNTS) {
            snprintf(lines[n], 80, "+ Add user");
            map[n++] = -1;
        }
        return n;
    }
    for (i = 0; i < nfields && s < SEC_COUNT; i++) {
        if (fields[i].section != s || field_hidden(p, &fields[i]))
            continue;
        field_get(p, &fields[i], v, sizeof(v));
        if (!v[0])
            snprintf(v, sizeof(v), "%s", fields[i].kind == F_DISK ? "NOT SELECTED" : "-");
        snprintf(lines[n], 80, "%-17s %.60s", fields[i].label, v);
        map[n++] = i;
    }
    return n;
}

static void draw_layout(const struct inst_profile *p, int y, int x, int w)
{
    struct inst_layout l;
    char err[160], line[160];

    if (!p->disk[0])
        return;
    if (inst_plan_ex(p->disk, p->esp_mib, p->swap_mib, p->root_mib, &l, err, sizeof(err)) < 0) {
        tui_style(TUI_ERR);
        tui_at(y, x, "%.*s", w, err);
        tui_style(TUI_BASE);
        return;
    }
    snprintf(line, sizeof(line), "boot %lu | swap %lu | root %lu MiB", (unsigned long)(l.esp_sectors / 2048),
             (unsigned long)(l.swap_sectors / 2048), (unsigned long)(l.root_sectors / 2048));
    tui_at(y, x, "%.*s", w, line);
}

static void draw_progress(int s, void *ctx)
{
    int i, gw = ww - 14, fill = s * gw / INST_STEPS;

    (void)ctx;
    for (i = 0; i < INST_STEPS; i++) {
        tui_style(i == s ? TUI_BOLD : TUI_BASE);
        tui_at(2 + i, 3, "%s %-*.*s", i < s ? "[x]" : i == s ? "[>]" : "[ ]", ww - 12, ww - 12, inst_step_names[i]);
    }
    tui_style(TUI_BASE);
    tui_at(11, 3, "[");
    for (i = 0; i < gw; i++)
        tui_putc(i < fill ? '#' : ' ');
    tui_at(11, 4 + gw, "] %3d%%", s * 100 / INST_STEPS);
    tui_flush();
}

static void draw_status(const char *line, void *ctx)
{
    (void)ctx;
    tui_at(13, 3, "%-*.*s", ww - 6, ww - 6, line);
    tui_flush();
}

static int confirm(const struct inst_profile *p, const struct inst_layout *l)
{
    static const char *const items[] = { "Cancel", "Erase the disk and install" };
    char line[512], net[48];
    unsigned u;
    size_t n;
    int sel = 0, ch;

    for (;;) {
        begin("Review", "Up/Down: move   Enter: choose   Esc: back");
        snprintf(line, sizeof(line), "Disk      %s: boot %lu, swap %lu, root %lu MiB", p->disk,
                 (unsigned long)(l->esp_sectors / 2048), (unsigned long)(l->swap_sectors / 2048),
                 (unsigned long)(l->root_sectors / 2048));
        text(2, line);
        snprintf(line, sizeof(line), "System    %s, %s, %s, %s", p->sys.hostname, p->sys.keymap, p->sys.locale,
                 p->sys.timezone);
        text(3, line);
        snprintf(net, sizeof(net), p->sys.net_static ? "static %s" : "DHCP", p->sys.ip);
        snprintf(line, sizeof(line), "Network   %s", net);
        text(4, line);
        n = (size_t)snprintf(line, sizeof(line), "Users    ");
        for (u = 0; u < p->nacc && n < sizeof(line); u++)
            n += (size_t)snprintf(line + n, sizeof(line) - n, " %s", p->acc[u].name);
        text(5, line);
        if (p->source == SOURCE_NETWORK)
            snprintf(line, sizeof(line), "Software  %s %s", p->base, p->extra);
        else
            snprintf(line, sizeof(line), "Software  live image");
        text(6, line);
        snprintf(line, sizeof(line), "Boot      timeout %us, recovery entry %s", p->timeout, p->recovery ? "yes" : "no");
        text(7, line);
        tui_style(TUI_ERR);
        text(9, "ALL DATA ON THIS DISK WILL BE ERASED.");
        list(11, 3, ww - 7, 2, items, 2, sel, 1);
        ch = tui_key();
        if (ch == '\n' || ch == '\r')
            return sel == 1;
        if (ch == 27 || ch == 'q')
            return 0;
        sel = step(sel, ch, 2);
    }
}

static int install(struct inst_profile *p)
{
    static const char *const after[] = { "Reboot", "Power off", "Return to the live system" };
    struct inst_layout lay;
    char err[160];
    int c;

    if (profile_check(p, err, sizeof(err)) < 0 ||
        inst_plan_ex(p->disk, p->esp_mib, p->swap_mib, p->root_mib, &lay, err, sizeof(err)) < 0) {
        note("Cannot install", err);
        return -1;
    }
    if (!confirm(p, &lay))
        return -1;
    begin("Installing", "Please wait. Do not power off the machine.");
    draw_progress(0, NULL);
    inst_set_status(draw_status, NULL);
    if (inst_run(p, &lay, draw_progress, NULL, err, sizeof(err)) != 0) {
        note("Installation failed", err);
        return -1;
    }
    c = p->finish == FINISH_ASK ? choose("Finished", "Remove the installation media.", after, 3, 0) : p->finish - 1;
    if (c == 0 || c == 1) {
        sync();
        inst_power(c);
        note("Finished", "That failed. Run reboot or poweroff from the live system.");
    }
    return 0;
}

static void file_action(struct inst_profile *p, int load)
{
    char path[128] = SAVE_PATH, err[160];

    if (input(load ? "Load settings" : "Save settings", "File path:", path, sizeof(path), 0) < 0 || !path[0])
        return;
    if (load) {
        if (profile_load(p, path, err, sizeof(err)) < 0)
            note("Load settings", err);
        else
            note("Load settings", "Settings loaded.");
    } else {
        note("Save settings", profile_save(p, path) < 0 ? "Cannot save the file." : "Saved. Passwords are not stored.");
    }
}

int ui_tui_run(struct inst_profile *p)
{
    static char lines[MAXROWS][80];
    const char *side[SIDE_COUNT], *items[MAXROWS];
    int map[MAXROWS], s = 0, row = 0, focus = 0, n, i, ch, enter;

    if (tui_open() < 0)
        return -1;
    for (i = 0; i < SIDE_COUNT; i++)
        side[i] = side_name(i);
    for (;;) {
        n = section_rows(p, s, lines, map);
        if (row >= n)
            row = 0;
        for (i = 0; i < n; i++)
            items[i] = lines[i];
        begin("Setup", "Up/Down: move   Right/Enter: open   Left/Esc: back");
        list(2, 2, SIDE - 3, wh - 3, side, SIDE_COUNT, s, !focus);
        for (i = 1; i < wh - 1; i++)
            tui_at(i, SIDE, "|");
        tui_style(TUI_TITLE);
        tui_at(1, SIDE + 2, "%s", side_name(s));
        tui_style(TUI_BASE);
        list(3, SIDE + 2, ww - SIDE - 5, wh - 7, items, n, focus ? row : -1, focus);
        if (s == SEC_STORAGE)
            draw_layout(p, wh - 3, SIDE + 2, ww - SIDE - 4);
        if (focus && s != SEC_USERS)
            bar(fields[map[row]].help);
        ch = tui_key();
        enter = ch == '\n' || ch == '\r';
        if (!focus) {
            s = step(s, ch, SIDE_COUNT);
            if (s < SEC_COUNT && (enter || ch == TUI_RIGHT || ch == '\t')) {
                focus = 1;
                row = 0;
            } else if (enter && s == A_REVIEW) {
                if (install(p) == 0)
                    break;
            } else if (enter && (s == A_SAVE || s == A_LOAD)) {
                file_action(p, s == A_LOAD);
            } else if ((enter && s == A_QUIT) || ch == 'q') {
                tui_close();
                return 1;
            }
        } else if (ch == TUI_LEFT || ch == 27 || ch == 'q' || ch == '\t') {
            focus = 0;
        } else if (enter) {
            if (s != SEC_USERS)
                edit_field(p, &fields[map[row]]);
            else if (map[row] < 0)
                add_user(p);
            else
                edit_user(p, (unsigned)map[row]);
        } else {
            row = step(row, ch, n);
        }
    }
    tui_close();
    return 0;
}
