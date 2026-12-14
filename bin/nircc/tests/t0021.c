#include <stdio.h>

static const char *name(void)
{
    return __PRETTY_FUNCTION__;
}

int main(void)
{
    printf("%s %s %s\n", name(), __func__, __FUNCTION__);
    return 0;
}
