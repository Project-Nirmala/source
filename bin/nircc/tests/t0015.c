#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdalign.h>
#include <stdnoreturn.h>
#include <iso646.h>
#include <stdbool.h>

_Static_assert(sizeof(int) == 4, "int is 32 bits");
_Static_assert(CHAR_BIT == 8, "byte");

struct pt {
	_Static_assert(sizeof(int) >= 4, "in struct");
	int x;
	int y;
};

struct anon {
	int tag;
	union {
		int i;
		struct {
			short lo;
			short hi;
		};
	};
};

alignas(16) static char g16[3];
_Alignas(64) int g64;

noreturn void stop(void)
{
	for (;;)
		;
}

#define TYPE_NAME(x) _Generic((x), \
	_Bool: "bool", \
	char: "char", \
	signed char: "schar", \
	unsigned char: "uchar", \
	short: "short", \
	unsigned short: "ushort", \
	int: "int", \
	unsigned int: "uint", \
	long: "long", \
	unsigned long: "ulong", \
	long long: "llong", \
	unsigned long long: "ullong", \
	float: "float", \
	double: "double", \
	long double: "ldouble", \
	char *: "char*", \
	const char *: "cchar*", \
	void *: "void*", \
	int *: "int*", \
	default: "other")

static int tag_of_int(void) { return 1; }

int main(void)
{
	struct anon a;
	int i;
	long l;
	char c;
	int arr[3];
	size_t sz;

	printf("%s %s %s %s\n", TYPE_NAME((_Bool)1), TYPE_NAME('a'), TYPE_NAME((char)1),
	       TYPE_NAME((signed char)1));
	printf("%s %s %s %s\n", TYPE_NAME((unsigned char)1), TYPE_NAME((short)1),
	       TYPE_NAME((unsigned short)1), TYPE_NAME(1));
	printf("%s %s %s %s\n", TYPE_NAME(1u), TYPE_NAME(1L), TYPE_NAME(1UL), TYPE_NAME(1LL));
	printf("%s %s %s %s\n", TYPE_NAME(1ULL), TYPE_NAME(1.0f), TYPE_NAME(1.0), TYPE_NAME(1.0L));
	printf("%s %s %s\n", TYPE_NAME("str"), TYPE_NAME(&i), TYPE_NAME((void *)0));
	printf("%s %s\n", TYPE_NAME(arr), TYPE_NAME(sizeof(int)));
	printf("%s %s\n", TYPE_NAME(i + c), TYPE_NAME(l + i));
	printf("%d\n", _Generic(tag_of_int, int (*)(void): 7, default: 9));

	a.tag = 1;
	a.i = 0x00020001;
	printf("%d %d %d\n", a.lo, a.hi, (int)sizeof(a));

	printf("%d %d %d %d\n", (int)alignof(char), (int)alignof(short), (int)alignof(int),
	       (int)alignof(long));
	printf("%d %d\n", (int)_Alignof(struct pt), (int)_Alignof(max_align_t));
	printf("%d %d\n", (int)((uintptr_t)g16 % 16), (int)((uintptr_t)&g64 % 64));

	sz = sizeof(struct pt);
	printf("%d\n", (int)sz);
	printf("%d %d\n", 1 and 0, 1 or 0);
	printf("%d\n", (int)(sizeof(intmax_t) + sizeof(uint_least16_t)));
	printf("%d %d\n", INT_MAX, (int)SCHAR_MIN);
	printf("%d %d %d\n", (int)offsetof(struct anon, i), true, false);
	(void)stop;
	return 0;
}
