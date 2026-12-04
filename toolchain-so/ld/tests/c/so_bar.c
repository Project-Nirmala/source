extern int foo_add(int, int);
extern int foo_val;
int bar(void) { return foo_add(1, 2) + foo_val; }
