#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <assert.h>
#include <signal.h>
#include <setjmp.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

struct S { char c; int i; long l; };

static int sum(int n, ...)
{
	va_list ap, ap2;
	int s = 0;
	va_start(ap, n);
	va_copy(ap2, ap);
	while (n--) s += va_arg(ap, int);
	va_end(ap);
	n = 2;
	while (n--) s += va_arg(ap2, int);
	va_end(ap2);
	return s;
}

static int cmp(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static void handler(int sig) { (void)sig; }

int main(void)
{
	int a[5];
	char buf[64];
	jmp_buf jb;
	int r;
	void (*old)(int);
	struct stat st;

	a[0] = 5; a[1] = 3; a[2] = 9; a[3] = 1; a[4] = 7;
	qsort(a, 5, sizeof a[0], cmp);
	printf("%d %d %d %d %d\n", a[0], a[1], a[2], a[3], a[4]);
	printf("sum=%d\n", sum(3, 10, 20, 30));
	printf("INT_MAX=%d UINT_MAX=%u LONG_MAX=%ld\n", INT_MAX, UINT_MAX, LONG_MAX);
	printf("offsetof l=%d size=%d\n", (int)offsetof(struct S, l), (int)sizeof(struct S));
	printf("SIZE_MAX==%d\n", SIZE_MAX == 0xffffffffffffffffUL);
	printf("%d %d\n", isdigit('7'), toupper('a'));
	sprintf(buf, "%s-%d", "x", 42);
	puts(buf);
	assert(strlen(buf) == 4);
	old = signal(SIGINT, handler);
	(void)old;
	r = setjmp(jb);
	if (r == 0) longjmp(jb, 3);
	printf("jmp=%d\n", r);
	errno = ENOENT;
	printf("errno=%d %s\n", errno, strerror(errno));
	printf("stat=%d\n", stat("/", &st));
	printf("dir=%d\n", S_ISDIR(st.st_mode) != 0);
	printf("%s %d\n", __FILE__, __LINE__);
	return 0;
}
