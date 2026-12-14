#include <stdio.h>

static int count(unsigned int n)
{
    int loops = 0;

    while (n-- && loops < 10)
        loops++;
    return loops;
}

int main(void)
{
    unsigned int u = 0;
    unsigned char c = 0;
    unsigned short s = 65535;
    int a, b, d;

    a = u-- == 0;
    b = c-- == 0;
    d = s++ == 65535;
    printf("%d %d %d %d %d %d\n", count(0), count(3), a, b, d, s);
    return 0;
}
