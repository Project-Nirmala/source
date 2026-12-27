#include "cc.h"

#define ARENA_CHUNK 65536

struct chunk {
	struct chunk *next;
	size_t cap;
	size_t used;
	char *data;
};

static struct chunk *chunks;

const char *cur_file = "<input>";

void die(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "nircc: error: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(1);
}

void die_at(int line, const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "%s:%d: error: ", lex_file_name(line >> 20),
		line & 0xFFFFF);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(1);
}

void *xalloc(size_t n)
{
	struct chunk *c;
	size_t cap;
	void *p;

	n = (n + 7) & ~(size_t)7;
	c = chunks;
	if (!c || c->used + n > c->cap) {
		cap = n > ARENA_CHUNK ? n : ARENA_CHUNK;
		c = calloc(1, sizeof *c + cap);
		if (!c)
			die("out of memory");
		c->cap = cap;
		c->data = (char *)(c + 1);
		c->next = chunks;
		chunks = c;
	}
	p = c->data + c->used;
	c->used += n;
	return p;
}

char *xstrndup(const char *s, size_t n)
{
	char *p;

	p = xalloc(n + 1);
	memcpy(p, s, n);
	p[n] = '\0';
	return p;
}

char *xstrdup(const char *s)
{
	return xstrndup(s, strlen(s));
}

char *read_file(const char *path)
{
	FILE *f;
	char *buf;
	long len;

	f = fopen(path, "rb");
	if (!f)
		die("cannot open '%s'", path);
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)len + 1);
	if (!buf)
		die("out of memory");
	if (fread(buf, 1, (size_t)len, f) != (size_t)len)
		die("cannot read '%s'", path);
	{
		long i, j;

		for (i = j = 0; i < len; i++)
			if (buf[i] != '\r' || i + 1 == len || buf[i + 1] != '\n')
				buf[j++] = buf[i];
		len = j;
	}
	buf[len] = '\0';
	fclose(f);
	return buf;
}
