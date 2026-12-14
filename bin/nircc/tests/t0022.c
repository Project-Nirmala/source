#include <stdio.h>

static const float table[4] = {
    0.0f,
    1.0f / ((1 << 1) - 1),
    1.0f / ((1 << 2) - 1),
    1.0f / ((1 << 3) - 1) * 2
};

int main(void)
{
    printf("%.4f %.4f %.4f %.4f\n", table[0], table[1], table[2], table[3]);
    return 0;
}
