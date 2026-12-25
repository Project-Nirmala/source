#ifndef _LIBC_SHADOW_H
#define _LIBC_SHADOW_H

struct spwd {
    char *sp_namp;
    char *sp_pwdp;    /* "salt$hash", as crypt() takes it */
};

struct spwd *getspnam(const char *name);
#endif
