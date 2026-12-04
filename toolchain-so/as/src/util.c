#include "as.h"

int nerrors;
int nwarnings;
int opt_nowarn;
const char *cur_file = "<command line>";
int cur_line;

static void where(FILE *f)
{
	if (cur_line > 0)
		fprintf(f, "%s:%d: ", cur_file, cur_line);
	else
		fprintf(f, "%s: ", cur_file);
}

void die(const char *fmt, ...)
{
	va_list ap;

	fputs("niras: ", stderr);
	where(stderr);
	fputs("fatal: ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(1);
}

void err(const char *fmt, ...)
{
	va_list ap;

	fputs("niras: ", stderr);
	where(stderr);
	fputs("error: ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	nerrors++;
}

void warn(const char *fmt, ...)
{
	va_list ap;

	if (opt_nowarn)
		return;
	fputs("niras: ", stderr);
	where(stderr);
	fputs("warning: ", stderr);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	nwarnings++;
}

void *xalloc(size_t n)
{
	void *p;

	p = calloc(n ? n : 1, 1);
	if (!p)
		die("out of memory");
	return p;
}

void *xrealloc(void *p, size_t n)
{
	p = realloc(p, n ? n : 1);
	if (!p)
		die("out of memory");
	return p;
}

char *xstrndup(const char *s, size_t n)
{
	char *p;

	p = xalloc(n + 1);
	memcpy(p, s, n);
	return p;
}

char *xstrdup(const char *s)
{
	return xstrndup(s, strlen(s));
}

char *xasprintf(const char *fmt, ...)
{
	va_list ap;
	char tmp[1024];
	char *p;
	int n;

	va_start(ap, fmt);
	n = vsprintf(tmp, fmt, ap);
	va_end(ap);
	if (n < 0 || n >= (int)sizeof(tmp))
		die("formatted string too long");
	p = xalloc((size_t)n + 1);
	memcpy(p, tmp, (size_t)n);
	return p;
}

unsigned char *read_file(const char *path, size_t *len)
{
	FILE *f;
	long n;
	unsigned char *p;

	f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 ||
	    fseek(f, 0, SEEK_SET) != 0)
		die("%s: cannot determine file size", path);
	p = xalloc((size_t)n + 1);
	if (fread(p, 1, (size_t)n, f) != (size_t)n)
		die("%s: read error", path);
	fclose(f);
	*len = (size_t)n;
	return p;
}

void put_le(unsigned char *p, int n, u64 v)
{
	int i;

	for (i = 0; i < n; i++) {
		p[i] = (unsigned char)(v & 0xff);
		v >>= 8;
	}
}

u64 get_le(const unsigned char *p, int n)
{
	u64 v;
	int i;

	v = 0;
	for (i = n - 1; i >= 0; i--)
		v = (v << 8) | p[i];
	return v;
}
