#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>

int main(int argc, char **argv)
{
    int want_u = 0, want_g = 0, want_n = 0, i;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (a[0] != '-' || !a[1]) {
            fprintf(stderr, "usage: id [-u | -g] [-n] [-r]\n");
            return 1;
        }
        for (a++; *a; a++) {
            if (*a == 'u')
                want_u = 1;
            else if (*a == 'g')
                want_g = 1;
            else if (*a == 'n')
                want_n = 1;
            else if (*a != 'r') {
                fprintf(stderr, "usage: id [-u | -g] [-n] [-r]\n");
                return 1;
            }
        }
    }
    if (want_u || want_g) {
        unsigned id = want_u ? (unsigned)getuid() : (unsigned)getgid();

        if (want_n && want_u) {
            struct passwd *pw = getpwuid(id);

            if (pw) {
                puts(pw->pw_name);
                return 0;
            }
        }
        printf("%u\n", id);
        return 0;
    }
    printf("uid=%u gid=%u\n", (unsigned)getuid(), (unsigned)getgid());
    return 0;
}
