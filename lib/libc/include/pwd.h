#ifndef _LIBC_PWD_H
#define _LIBC_PWD_H

#include <sys/types.h>

struct passwd {
    char *pw_name;
    char *pw_dir;
    char *pw_shell;
    char *pw_passwd;
    uid_t pw_uid;
    gid_t pw_gid;
    char *pw_gecos;
};

struct passwd *getpwnam(const char *name);
struct passwd *getpwuid(uid_t uid);
int getpwnam_r(const char *name, struct passwd *pwd, char *buf, size_t len, struct passwd **result);
int getpwuid_r(uid_t uid, struct passwd *pwd, char *buf, size_t len, struct passwd **result);

void setpwent(void);
void endpwent(void);
struct passwd *getpwent(void);
const char *user_from_uid(uid_t uid, int nouser);
int uid_from_user(const char *name, uid_t *uid);
int setpassent(int stayopen);
#endif
