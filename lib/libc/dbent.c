#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Return the next entry name from a colon-separated database. */
static char *next_name(FILE **f, const char *path)
{
    static char line[512];

    if (!*f && !(*f = fopen(path, "r")))
        return NULL;
    while (fgets(line, sizeof(line), *f)) {
        char *c = strchr(line, ':');

        if (c && c != line && line[0] != '#') {
            *c = 0;
            return line;
        }
    }
    return NULL;
}

static FILE *pwf, *grf;

void endpwent(void)
{
    if (pwf)
        fclose(pwf);
    pwf = NULL;
}

void setpwent(void)
{
    endpwent();
}

struct passwd *getpwent(void)
{
    char *name;

    while ((name = next_name(&pwf, "/etc/passwd"))) {
        struct passwd *pw = getpwnam(name);

        if (pw)
            return pw;
    }
    return NULL;
}

void endgrent(void)
{
    if (grf)
        fclose(grf);
    grf = NULL;
}

void setgrent(void)
{
    endgrent();
}

struct group *getgrent(void)
{
    char *name;

    while ((name = next_name(&grf, "/etc/group"))) {
        struct group *gr = getgrnam(name);

        if (gr)
            return gr;
    }
    return NULL;
}

char *getlogin(void)
{
    struct passwd *pw = getpwuid(getuid());

    return pw ? pw->pw_name : NULL;
}
