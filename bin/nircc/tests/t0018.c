#include <stdio.h>
#define SET(v) { \
    int t;  /* local */ \
\
    /* \
     * multi line \
     */ \
    t = 41; \
    (v) = t + 1; \
}

static int one(void)
{
    return 1;
}

static int same(int (**p)(void))
{
    return *p == one && one == *p && !(*p != one);
}

int main(void)
{
    int (*f)(void) = one;
    int v;

    SET(v)
    goto done;
done: __attribute__((__unused__))
    printf("%d %d %d\n", v, same(&f), (*f)() + (**f)());
    return 0;
}
