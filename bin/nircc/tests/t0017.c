#include <stdio.h>
#include <string.h>

#define STR(x) #x
#define XSTR(x) STR(x)
#define CAT(a, b) a ## b
#define LOG(fmt, ...) printf(fmt "\n", __VA_ARGS__)
#define COUNT(...) COUNT_(__VA_ARGS__, 4, 3, 2, 1)
#define COUNT_(a, b, c, d, n, ...) n
_Pragma("GCC diagnostic ignored \"-Wunused\"")

#if (-1 > 0u) && (0xFFFFFFFFFFFFFFFF > 0) && ('a' == 97) && (__STDC_VERSION__ == 201112L)
#define OK_PP 1
#else
#define OK_PP 0
#endif

_Thread_local int tl_counter = 5;
_Thread_local char tl_buf[4];

inline int twice(int x) { return 2 * x; }
extern inline int twice(int x);

static int vla_sum(int n, int a[n])
{
	int i, s = 0;
	for (i = 0; i < n; i++)
		s += a[i];
	return s;
}

static int vla_user(int n)
{
	int v[n];
	int i;
	for (i = 0; i < n; i++)
		v[i] = i * i;
	return vla_sum(n, v) + (int)sizeof(v);
}

#line 500 "renamed.c"
static int line_here(void) { return __LINE__; }

int main(void)
{
	int ab = 3;
	int i, acc = 0;

	printf("%d %d\n", OK_PP, CAT(a, b));
	printf("%s %s\n", XSTR(CAT(1, 2)), XSTR(__STDC_VERSION__));
	LOG("%d-%d", 1, 2);
	printf("%d %d %d\n", COUNT(a), COUNT(a, b), COUNT(a, b, c));
	tl_counter += 2;
	tl_buf[1] = 'z';
	printf("%d %c\n", tl_counter, tl_buf[1]);
	printf("%d\n", twice(21));
	printf("%d\n", vla_user(5));
	for (i = 0; i < 20000; i++) {
		char tmp[(i % 7 + 1) * 32];
		memset(tmp, 1, sizeof(tmp));
		acc += tmp[sizeof(tmp) - 1];
	}
	printf("%d\n", acc);
	printf("%d %s\n", line_here(), __FILE__);
	return 0;
}
