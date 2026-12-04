int foo_val = 7;
int foo_add(int a, int b) { return a + b + foo_val; }
int (*foo_fp)(int, int) = foo_add;
