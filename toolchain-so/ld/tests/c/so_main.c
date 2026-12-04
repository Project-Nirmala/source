extern int foo_val;
int foo_add(int, int);
extern int (*foo_fp)(int, int);
int bar(void);
int main(void)
{
	int r;

	r = foo_add(2, 3);
	r += foo_val;
	r += foo_fp(1, 1);
	r += bar();
	return r;
}
