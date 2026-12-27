#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tz.h>
#include "engine.h"
#include "profile.h"

const char *const section_names[SEC_COUNT] = { "System", "Network", "Storage", "Users", "Software", "Boot", "Finish" };

static const char *keymap_choice(int i) { return i < inst_nkeymaps ? inst_keymaps[i] : NULL; }
static const char *locale_choice(int i) { return i < inst_nlocales ? inst_locales[i] : NULL; }
static const char *tz_choice(int i) { return i < tz_count ? tz_table[i].name : NULL; }

static const char *motd_choice(int i)
{
    static const char *const v[] = { "default", "none", "custom" };
    return i < 3 ? v[i] : NULL;
}

static const char *net_choice(int i)
{
    static const char *const v[] = { "dhcp", "static" };
    return i < 2 ? v[i] : NULL;
}

static const char *source_choice(int i)
{
    static const char *const v[] = { "live", "network" };
    return i < 2 ? v[i] : NULL;
}

static const char *finish_choice(int i)
{
    static const char *const v[] = { "ask", "reboot", "poweroff" };
    return i < 3 ? v[i] : NULL;
}

const char *shell_choice(int i)
{
    static const char *const v[] = { "/bin/oksh", "/bin/dash" };
    return i < 2 ? v[i] : NULL;
}

static int valid_ip(const char *s) { return !*s || inst_valid_ipv4(s); }

static int only(const char *s, const char *extra)
{
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr(extra, *s)))
            return 0;
    return 1;
}

static int valid_pkgs(const char *s) { return only(s, " -_.@+"); }
static int valid_base(const char *s) { return *s && only(s, "-_.@+"); }

static int valid_repo(const char *s)
{
    if (!*s)
        return 1;
    return (!strncmp(s, "http://", 7) || !strncmp(s, "https://", 8)) && only(s, ":/._-~%+");
}

static int valid_motd(const char *s)
{
    for (; *s; s++)
        if (*s < 32 || *s > 126)
            return 0;
    return 1;
}

#define AT(m) offsetof(struct inst_profile, m), sizeof(((struct inst_profile *)0)->m)

const struct field fields[] = {
    { SEC_SYSTEM, F_TEXT, "hostname", "Hostname", "Machine name: a-z, 0-9 and '-'", AT(sys.hostname), 0, 0, NULL, inst_valid_hostname },
    { SEC_SYSTEM, F_CHOICE, "keymap", "Keyboard", "Console keyboard layout", AT(sys.keymap), 0, 0, keymap_choice, NULL },
    { SEC_SYSTEM, F_CHOICE, "locale", "Locale", "Value of LANG after login", AT(sys.locale), 0, 0, locale_choice, NULL },
    { SEC_SYSTEM, F_CHOICE, "timezone", "Time zone", "Value of TZ after login", AT(sys.timezone), 0, 0, tz_choice, NULL },
    { SEC_SYSTEM, F_ENUM, "motd", "Login message", "Message shown after login", AT(sys.motd_mode), 0, 0, motd_choice, NULL },
    { SEC_SYSTEM, F_TEXT, "motd_text", "Custom message", "One line of text", AT(sys.motd), 0, 0, NULL, valid_motd },
    { SEC_NETWORK, F_ENUM, "network", "Mode", "DHCP or a static IPv4 address", AT(sys.net_static), 0, 0, net_choice, NULL },
    { SEC_NETWORK, F_TEXT, "ip", "IP address", "For example 192.168.1.10", AT(sys.ip), 0, 0, NULL, valid_ip },
    { SEC_NETWORK, F_TEXT, "netmask", "Netmask", "For example 255.255.255.0", AT(sys.mask), 0, 0, NULL, valid_ip },
    { SEC_NETWORK, F_TEXT, "gateway", "Gateway", "Address of the router", AT(sys.gw), 0, 0, NULL, valid_ip },
    { SEC_NETWORK, F_TEXT, "dns", "DNS server", "Name server address", AT(sys.dns), 0, 0, NULL, valid_ip },
    { SEC_STORAGE, F_DISK, "disk", "Target disk", "ALL DATA ON THIS DISK WILL BE ERASED", AT(disk), 0, 0, NULL, NULL },
    { SEC_STORAGE, F_UINT, "esp_mib", "Boot size (MiB)", "EFI partition, 64-1024", AT(esp_mib), INST_MIN_ESP_MIB, INST_MAX_ESP_MIB, NULL, NULL },
    { SEC_STORAGE, F_UINT, "swap_mib", "Swap size (MiB)", "0 = no swap", AT(swap_mib), 0, 1048576, NULL, NULL },
    { SEC_STORAGE, F_UINT, "root_mib", "Root size (MiB)", "0 = all remaining space", AT(root_mib), 0, 1073741824, NULL, NULL },
    { SEC_SOFTWARE, F_ENUM, "source", "Install from", "Live image, or packages from the repository", AT(source), 0, 0, source_choice, NULL },
    { SEC_SOFTWARE, F_TEXT, "base", "Base set", "Meta package that forms the system", AT(base), 0, 0, NULL, valid_base },
    { SEC_SOFTWARE, F_TEXT, "packages", "Extra packages", "Space separated, for example: less tree lua", AT(extra), 0, 0, NULL, valid_pkgs },
    { SEC_SOFTWARE, F_TEXT, "repository", "Repository URL", "APPINDEX address, empty = default", AT(sys.repo), 0, 0, NULL, valid_repo },
    { SEC_BOOT, F_UINT, "timeout", "Menu timeout (s)", "Seconds before the default entry boots", AT(timeout), 0, 60, NULL, NULL },
    { SEC_BOOT, F_BOOL, "serial", "Serial console", "Show the boot menu on the serial port too", AT(serial), 0, 0, NULL, NULL },
    { SEC_BOOT, F_UINT, "maxcpus", "CPU limit", "0 = use every processor", AT(maxcpus), 0, 64, NULL, NULL },
    { SEC_BOOT, F_BOOL, "recovery", "Recovery entry", "Extra boot entry: one CPU and filesystem repair", AT(recovery), 0, 0, NULL, NULL },
    { SEC_FINISH, F_ENUM, "finish", "When finished", "Ask, reboot or power off", AT(finish), 0, 0, finish_choice, NULL },
};

const int nfields = (int)(sizeof(fields) / sizeof(fields[0]));

static void account_set(struct account *a, const char *name, unsigned uid)
{
    memset(a, 0, sizeof(*a));
    snprintf(a->name, sizeof(a->name), "%s", name);
    if (uid)
        snprintf(a->home, sizeof(a->home), "/home/%s", name);
    else
        snprintf(a->home, sizeof(a->home), "/root");
    snprintf(a->shell, sizeof(a->shell), "%s", shell_choice(0));
    a->uid = a->gid = uid;
    a->admin = a->audio = 1;
}

void profile_init(struct inst_profile *p)
{
    memset(p, 0, sizeof(*p));
    inst_config_defaults(&p->sys);
    account_set(&p->acc[0], "root", 0);
    p->nacc = 1;
    p->esp_mib = INST_ESP_MIB;
    snprintf(p->base, sizeof(p->base), "base");
    p->timeout = 3;
    p->serial = 1;
    p->recovery = 1;
}

void profile_wipe(struct inst_profile *p)
{
    unsigned i;

    for (i = 0; i < MKROOT_MAX_ACCOUNTS; i++)
        memset(p->acc[i].password, 0, sizeof(p->acc[i].password));
}

void field_get(const struct inst_profile *p, const struct field *f, char *out, size_t size)
{
    const char *at = (const char *)p + f->offset;

    if (f->kind == F_ENUM)
        snprintf(out, size, "%s", f->choice(*(const int *)at));
    else if (f->kind == F_BOOL)
        snprintf(out, size, "%s", *(const int *)at ? "yes" : "no");
    else if (f->kind == F_UINT)
        snprintf(out, size, "%u", *(const unsigned *)at);
    else
        snprintf(out, size, "%s", at);
}

int field_set(struct inst_profile *p, const struct field *f, const char *value)
{
    char *at = (char *)p + f->offset, *end;
    const char *c;
    unsigned long n;
    int i;

    if (f->kind == F_ENUM || f->kind == F_CHOICE) {
        for (i = 0; (c = f->choice(i)) != NULL; i++)
            if (!strcmp(c, value)) {
                if (f->kind == F_ENUM)
                    *(int *)at = i;
                else
                    snprintf(at, f->size, "%s", c);
                return 0;
            }
        return -1;
    }
    if (f->kind == F_BOOL) {
        if (strcmp(value, "yes") && strcmp(value, "no"))
            return -1;
        *(int *)at = !strcmp(value, "yes");
        return 0;
    }
    if (f->kind == F_UINT) {
        n = strtoul(value, &end, 10);
        if (*value < '0' || *value > '9' || *end || n < f->min || n > f->max)
            return -1;
        *(unsigned *)at = (unsigned)n;
        return 0;
    }
    if (strlen(value) >= f->size || (f->valid && !f->valid(value)))
        return -1;
    snprintf(at, f->size, "%s", value);
    return 0;
}

int field_hidden(const struct inst_profile *p, const struct field *f)
{
    if (!strcmp(f->key, "motd_text"))
        return p->sys.motd_mode != MOTD_CUSTOM;
    if (f->section == SEC_NETWORK && strcmp(f->key, "network"))
        return !p->sys.net_static;
    if (!strcmp(f->key, "base") || !strcmp(f->key, "packages"))
        return p->source != SOURCE_NETWORK;
    return 0;
}

int profile_add_user(struct inst_profile *p, const char *name)
{
    unsigned i, uid = 1000;

    if (p->nacc >= MKROOT_MAX_ACCOUNTS || !inst_valid_username(name))
        return -1;
    for (i = 1; i < p->nacc; i++) {
        if (!strcmp(p->acc[i].name, name))
            return -1;
        if (p->acc[i].uid >= uid)
            uid = p->acc[i].uid + 1;
    }
    account_set(&p->acc[p->nacc], name, uid);
    return (int)p->nacc++;
}

void profile_remove_user(struct inst_profile *p, unsigned i)
{
    if (i == 0 || i >= p->nacc)
        return;
    for (; i + 1 < p->nacc; i++)
        p->acc[i] = p->acc[i + 1];
    memset(&p->acc[--p->nacc], 0, sizeof(p->acc[0]));
}

int profile_check(const struct inst_profile *p, char *err, size_t errsz)
{
    struct inst_layout lay;
    unsigned i;

    for (i = 0; i < p->nacc; i++)
        if (!p->acc[i].password[0]) {
            snprintf(err, errsz, "No password is set for %s.", p->acc[i].name);
            return -1;
        }
    if (!p->disk[0]) {
        snprintf(err, errsz, "No target disk is selected.");
        return -1;
    }
    if (p->sys.motd_mode == MOTD_CUSTOM && !p->sys.motd[0]) {
        snprintf(err, errsz, "The custom login message is empty.");
        return -1;
    }
    if (inst_config_check(&p->sys, err, errsz) < 0)
        return -1;
    return inst_plan_ex(p->disk, p->esp_mib, p->swap_mib, p->root_mib, &lay, err, errsz);
}

int profile_save(const struct inst_profile *p, const char *path)
{
    char v[256];
    FILE *f = fopen(path, "w");
    unsigned i;
    int n;

    if (!f)
        return -1;
    for (n = 0; n < nfields; n++) {
        field_get(p, &fields[n], v, sizeof(v));
        fprintf(f, "%s=%s\n", fields[n].key, v);
    }
    for (i = 0; i < p->nacc; i++) {
        const struct account *a = &p->acc[i];

        if (i)
            fprintf(f, "user=%s\n", a->name);
        fprintf(f, "user.%s.shell=%s\n", a->name, a->shell);
        if (i)
            fprintf(f, "user.%s.admin=%s\nuser.%s.audio=%s\n", a->name, a->admin ? "yes" : "no", a->name,
                    a->audio ? "yes" : "no");
    }
    return fclose(f) ? -1 : 0;
}

static struct account *find_user(struct inst_profile *p, const char *name)
{
    unsigned i;

    for (i = 0; i < p->nacc; i++)
        if (!strcmp(p->acc[i].name, name))
            return &p->acc[i];
    return NULL;
}

static int load_line(struct inst_profile *p, char *key, const char *value)
{
    struct account *a;
    char *dot;
    int i;

    if (!strcmp(key, "user"))
        return find_user(p, value) || profile_add_user(p, value) > 0 ? 0 : -1;
    if (!strncmp(key, "password.", 9)) {
        a = find_user(p, key + 9);
        if (!a || !*value || strlen(value) >= sizeof(a->password))
            return -1;
        snprintf(a->password, sizeof(a->password), "%s", value);
        return 0;
    }
    if (!strncmp(key, "user.", 5) && (dot = strrchr(key + 5, '.')) != NULL) {
        *dot++ = 0;
        a = find_user(p, key + 5);
        if (!a)
            return -1;
        if (!strcmp(dot, "shell")) {
            for (i = 0; shell_choice(i); i++)
                if (!strcmp(shell_choice(i), value)) {
                    snprintf(a->shell, sizeof(a->shell), "%s", value);
                    return 0;
                }
            return -1;
        }
        if (strcmp(value, "yes") && strcmp(value, "no"))
            return -1;
        if (!strcmp(dot, "admin"))
            a->admin = !strcmp(value, "yes");
        else if (!strcmp(dot, "audio"))
            a->audio = !strcmp(value, "yes");
        else
            return -1;
        return 0;
    }
    for (i = 0; i < nfields; i++)
        if (!strcmp(fields[i].key, key))
            return field_set(p, &fields[i], value);
    return -1;
}

int profile_load(struct inst_profile *p, const char *path, char *err, size_t errsz)
{
    struct inst_profile t = *p;
    char line[320], *eq;
    FILE *f = fopen(path, "r");
    int n = 0, r = 0;

    if (!f) {
        snprintf(err, errsz, "Cannot open %s.", path);
        return -1;
    }
    while (r == 0 && fgets(line, sizeof(line), f)) {
        n++;
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#')
            continue;
        eq = strchr(line, '=');
        if (eq)
            *eq = 0;
        if (!eq || load_line(&t, line, eq + 1) < 0) {
            snprintf(err, errsz, "%s: line %d is not valid.", path, n);
            r = -1;
        }
    }
    fclose(f);
    if (r == 0)
        *p = t;
    profile_wipe(&t);
    memset(line, 0, sizeof(line));
    return r;
}
