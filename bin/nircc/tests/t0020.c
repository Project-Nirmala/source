#include <stdio.h>

struct box { int w; int h; };

static void touch(int *p)
{
    *p += 1;
}

static void forward(int *p)
{
    return touch(p);
}

int main(void)
{
    struct box b;
    struct box *pb = &b;
    double scale = 1.5;
    int n = 0;

    b.w = 10;
    b.h = 7;
    pb->w *= scale;
    pb->h /= 2.0;
    forward(&n);
    printf("%d %d %d\n", b.w, b.h, n);
    return 0;
}
