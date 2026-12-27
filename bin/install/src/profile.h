#ifndef INSTALL_PROFILE_H
#define INSTALL_PROFILE_H

#include <stddef.h>
#include "mkroot.h"

enum { SEC_SYSTEM, SEC_NETWORK, SEC_STORAGE, SEC_USERS, SEC_SOFTWARE, SEC_BOOT, SEC_FINISH, SEC_COUNT };
enum { F_CHOICE, F_TEXT, F_ENUM, F_BOOL, F_UINT, F_DISK };
enum { SOURCE_LIVE, SOURCE_NETWORK };
enum { FINISH_ASK, FINISH_REBOOT, FINISH_POWEROFF };

struct inst_profile {
    struct sysconfig sys;
    struct account acc[MKROOT_MAX_ACCOUNTS];
    unsigned nacc;
    char disk[16];
    unsigned esp_mib, swap_mib, root_mib;
    int source;
    char base[64];
    char extra[192];
    unsigned timeout;
    int serial;
    unsigned maxcpus;
    int recovery;
    int finish;
};

struct field {
    int section, kind;
    const char *key, *label, *help;
    size_t offset, size;
    unsigned min, max;
    const char *(*choice)(int i);
    int (*valid)(const char *s);
};

extern const struct field fields[];
extern const int nfields;
extern const char *const section_names[SEC_COUNT];

void profile_init(struct inst_profile *p);
void profile_wipe(struct inst_profile *p);
void field_get(const struct inst_profile *p, const struct field *f, char *out, size_t size);
int  field_set(struct inst_profile *p, const struct field *f, const char *value);
int  field_hidden(const struct inst_profile *p, const struct field *f);
const char *shell_choice(int i);
int  profile_add_user(struct inst_profile *p, const char *name);
void profile_remove_user(struct inst_profile *p, unsigned i);
int  profile_check(const struct inst_profile *p, char *err, size_t errsz);
int  profile_save(const struct inst_profile *p, const char *path);
int  profile_load(struct inst_profile *p, const char *path, char *err, size_t errsz);

#endif
