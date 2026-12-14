#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

static int wlen(const int *s)
{
	int n = 0;
	while (s[n])
		n++;
	return n;
}

static int ulen16(const unsigned short *s)
{
	int n = 0;
	while (s[n])
		n++;
	return n;
}

int main(void)
{
	static const unsigned int u32[] = U"x\U0001F600y";
	static const unsigned short u16[] = u"x\U0001F600y";
	const char *u8 = u8"\u00e9a";
	wchar_t w[] = L"hi\u00e9";
	double d;
	char c;
	unsigned long long big = 0xFFFFFFFFFFFFFFFFULL;
	long long neg = -1LL;
	unsigned u = 1;

	printf("%d %d\n", wlen((const int *)w), (int)sizeof(w));
	printf("%d %d\n", (int)(sizeof(u32) / sizeof(u32[0])), ulen16(u16));
	printf("%x %x %x\n", u16[1], u16[2], u32[1]);
	printf("%d %d %d\n", (unsigned char)u8[0], (unsigned char)u8[1], u8[2]);
	printf("%d %d %d\n", L'a', u'b', U'c');
	printf("%d %d\n", L'\u00e9', u'\u20ac');
	printf("%d\n", '\xff' < 0);
	c = '\377';
	printf("%d %d\n", c, 'ab');
	d = 0x1.8p1;
	printf("%g %g %g\n", d, 0x1p-3, 0x.1p4);
	printf("%d %d %d\n", 0b101, 0B11, 017);
	printf("%llu %lld\n", big, neg);
	printf("%d %d\n", (int)(big == (unsigned long long)neg), (int)(-1 < u));
	printf("%d %d\n", (int)sizeof(long long), (int)sizeof(1LL));
	printf("%d\n", (int)(sizeof("a" "b" L"c") / sizeof(int)));
	printf("%s\n", "con" "cat" "enated");
	return 0;
}
