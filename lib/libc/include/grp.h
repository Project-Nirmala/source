#ifndef _LIBC_GRP_H
#define _LIBC_GRP_H

#include <sys/types.h>

struct group {
    char *gr_name;
    char *gr_passwd;
    gid_t gr_gid;
    char **gr_mem;
};

int getgrouplist(const char *user, gid_t gid, gid_t *groups, int *ngroups);
int initgroups(const char *user, gid_t gid);

struct group *getgrnam(const char *name);
struct group *getgrgid(gid_t gid);

void setgrent(void);
void endgrent(void);
struct group *getgrent(void);
#endif
