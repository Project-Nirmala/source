#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

extern int dyn_counter;
int dyn_add(int a, int b);

int main(int argc, char **argv)
{
    char *p = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    char *buf = malloc(64);

    if (p == MAP_FAILED)
        return 2;
    strcpy(p, "anon-ok");
    strcpy(buf, "heap-ok");
    printf("dyntest argc=%d %s %s\n", argc, p, buf);
    {
        int sum = dyn_add(2, 3);

        printf("add=%d counter=%d\n", sum, dyn_counter);
    }
    munmap(p, 8192);
    puts("DYNTEST PASS");
    return 0;
}
