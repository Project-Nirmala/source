#include "ld.h"

/*
 * A subset of the GNU linker script language:
 *   ENTRY, OUTPUT_FORMAT, OUTPUT_ARCH, OUTPUT, TARGET, SEARCH_DIR, STARTUP,
 *   INPUT, GROUP, AS_NEEDED, EXTERN, NOCROSSREFS, FORCE_COMMON_ALLOCATION,
 *   SYMBOL = EXPR;  PROVIDE(SYMBOL = EXPR);  PROVIDE_HIDDEN, HIDDEN,
 *   SECTIONS { . = ADDRESS; ... }   (only the initial location counter is used)
 *   MEMORY / PHDRS / VERSION blocks are skipped.
 * Expressions are numbers (K/M suffixes), symbols and symbol+N, as for --defsym.
 */

struct tok {
	char *s;
	int str;
};

struct lex {
	struct tok *t;
	int n;
	int cap;
	int pos;
	const char *path;
};

static void push(struct lex *L, const char *s, size_t n, int str)
{
	if (L->n == L->cap) {
		L->cap = L->cap ? L->cap * 2 : 64;
		L->t = xrealloc(L->t, sizeof(*L->t) * (size_t)L->cap);
	}
	L->t[L->n].s = xalloc(n + 1);
	memcpy(L->t[L->n].s, s, n);
	L->t[L->n].str = str;
	L->n++;
}

static int wordch(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
	       c == '_' || c == '.' || c == '$' || c == '/' || c == '-' || c == '\\' ||
	       c == ':' || c == '*' || c == '?' || c == '[' || c == ']' || c == '~' || c == '@';
}

static void lex(struct lex *L, const unsigned char *b, size_t len)
{
	size_t i;
	size_t j;

	i = 0;
	while (i < len) {
		if (b[i] == ' ' || b[i] == '\t' || b[i] == '\n' || b[i] == '\r') {
			i++;
		} else if (b[i] == '/' && i + 1 < len && b[i + 1] == '*') {
			i += 2;
			while (i + 1 < len && !(b[i] == '*' && b[i + 1] == '/'))
				i++;
			i += 2;
		} else if (b[i] == '#') {
			while (i < len && b[i] != '\n')
				i++;
		} else if (b[i] == '"') {
			j = ++i;
			while (j < len && b[j] != '"')
				j++;
			push(L, (const char *)b + i, j - i, 1);
			i = j + 1;
		} else if (wordch(b[i])) {
			j = i;
			while (j < len && wordch(b[j]))
				j++;
			/* ".-" style operands are not supported; keep words intact */
			push(L, (const char *)b + i, j - i, 0);
			i = j;
		} else if ((b[i] == '+' || b[i] == '-') && i + 1 < len && b[i + 1] == '=') {
			push(L, (const char *)b + i, 2, 0);
			i += 2;
		} else {
			push(L, (const char *)b + i, 1, 0);
			i++;
		}
	}
}

static const char *peek(struct lex *L)
{
	return L->pos < L->n ? L->t[L->pos].s : NULL;
}

static const char *next(struct lex *L)
{
	return L->pos < L->n ? L->t[L->pos++].s : NULL;
}

static void expect(struct lex *L, const char *s)
{
	const char *t;

	t = next(L);
	if (!t || strcmp(t, s) != 0)
		die("%s: linker script syntax error: expected '%s', got '%s'", L->path, s, t ? t : "end of file");
}

static void skip_block(struct lex *L)
{
	int depth;
	const char *t;

	depth = 0;
	while ((t = next(L)) != NULL) {
		if (!strcmp(t, "{"))
			depth++;
		else if (!strcmp(t, "}") && --depth <= 0)
			return;
	}
}

static u64 num(const char *s, int *ok)
{
	char *end;
	u64 v;

	v = strtoul(s, &end, 0);
	*ok = *s != 0 && (*end == 0 || ((*end == 'K' || *end == 'k' || *end == 'M' || *end == 'm') && end[1] == 0));
	if (*end == 'K' || *end == 'k')
		v <<= 10;
	else if (*end == 'M' || *end == 'm')
		v <<= 20;
	return v;
}

static char *join_expr(struct lex *L)
{
	size_t cap;
	size_t n;
	char *r;
	const char *t;

	int depth;

	cap = 64;
	r = xalloc(cap);
	n = 0;
	depth = 0;
	while ((t = peek(L)) != NULL && strcmp(t, ";") != 0 && strcmp(t, "}") != 0 &&
	       !(depth == 0 && strcmp(t, ")") == 0)) {
		size_t k = strlen(t);

		if (!strcmp(t, "("))
			depth++;
		else if (!strcmp(t, ")"))
			depth--;

		if (n + k + 1 >= cap) {
			cap = (n + k) * 2 + 16;
			r = xrealloc(r, cap);
		}
		memcpy(r + n, t, k);
		n += k;
		r[n] = 0;
		L->pos++;
	}
	return r;
}

static void add_defsym(const char *name, const char *expr, int provide)
{
	char *s;

	s = xalloc(strlen(name) + strlen(expr) + 4);
	sprintf(s, "%s%s=%s", provide ? "?" : "", name, expr);
	defsyms = xrealloc(defsyms, sizeof(*defsyms) * (size_t)(ndefsyms + 1));
	defsyms[ndefsyms++] = s;
}

static void file_list(struct lex *L, int group)
{
	const char *t;

	expect(L, "(");
	if (group)
		item_add(IT_GROUP_START, NULL);
	while ((t = peek(L)) != NULL && strcmp(t, ")") != 0) {
		L->pos++;
		if (!strcmp(t, ",")) {
			continue;
		} else if (!strcmp(t, "AS_NEEDED")) {
			expect(L, "(");
			while ((t = peek(L)) != NULL && strcmp(t, ")") != 0) {
				L->pos++;
				if (!strcmp(t, ","))
					continue;
				if (t[0] == '-' && t[1] == 'l')
					item_add(IT_LIB, t + 2);
				else
					item_add(IT_FILE, t);
			}
			expect(L, ")");
		} else if (t[0] == '-' && t[1] == 'l') {
			item_add(IT_LIB, t + 2);
		} else {
			item_add(IT_FILE, t);
		}
	}
	expect(L, ")");
	if (group)
		item_add(IT_GROUP_END, NULL);
}

static void sections_block(struct lex *L)
{
	const char *t;
	int ok;
	u64 v;
	int depth;
	int first;
	int other;

	expect(L, "{");
	depth = 1;
	first = 1;
	other = 0;
	while ((t = peek(L)) != NULL && depth > 0) {
		if (!strcmp(t, "{")) {
			depth++;
			L->pos++;
		} else if (!strcmp(t, "}")) {
			depth--;
			L->pos++;
		} else if (first && depth == 1 && !strcmp(t, ".") && L->pos + 1 < L->n &&
			   !strcmp(L->t[L->pos + 1].s, "=")) {
			L->pos += 2;
			t = next(L);
			v = t ? num(t, &ok) : 0;
			if (ok && !have_ttext) {
				have_ttext = 1;
				opt_ttext = v;
			} else if (!ok) {
				warn("%s: SECTIONS location counter expression '%s' is not supported", L->path, t ? t : "");
			}
			first = 0;
			while ((t = peek(L)) != NULL && strcmp(t, ";") != 0)
				L->pos++;
			L->pos++;
		} else {
			first = 0;
			other = 1;
			L->pos++;
		}
	}
	if (other)
		warn("%s: SECTIONS contents are not interpreted; nirld's default section placement is used",
		     L->path);
}

void script_parse(const char *path, const unsigned char *buf, size_t len, int dolink)
{
	struct lex L;
	const char *t;
	int ok;

	(void)dolink;
	memset(&L, 0, sizeof(L));
	L.path = path;
	lex(&L, buf, len);
	while ((t = next(&L)) != NULL) {
		if (!strcmp(t, ";")) {
			continue;
		} else if (!strcmp(t, "ENTRY")) {
			expect(&L, "(");
			t = next(&L);
			if (t)
				opt_entry = xstrdup(t);
			expect(&L, ")");
		} else if (!strcmp(t, "OUTPUT_FORMAT")) {
			expect(&L, "(");
			while ((t = peek(&L)) != NULL && strcmp(t, ")") != 0) {
				if (strstr(t, "binary"))
					opt_binary = 1;
				L.pos++;
			}
			expect(&L, ")");
		} else if (!strcmp(t, "OUTPUT_ARCH") || !strcmp(t, "OUTPUT") || !strcmp(t, "TARGET") ||
			   !strcmp(t, "NOCROSSREFS") || !strcmp(t, "FORCE_COMMON_ALLOCATION") ||
			   !strcmp(t, "INHIBIT_COMMON_ALLOCATION")) {
			if (peek(&L) && !strcmp(peek(&L), "(")) {
				while ((t = next(&L)) != NULL && strcmp(t, ")") != 0)
					;
			}
		} else if (!strcmp(t, "SEARCH_DIR")) {
			expect(&L, "(");
			t = next(&L);
			if (t)
				add_libdir(t);
			expect(&L, ")");
		} else if (!strcmp(t, "STARTUP")) {
			expect(&L, "(");
			t = next(&L);
			if (t)
				item_add(IT_FILE, t);
			expect(&L, ")");
		} else if (!strcmp(t, "INPUT")) {
			file_list(&L, 0);
		} else if (!strcmp(t, "GROUP")) {
			file_list(&L, 1);
		} else if (!strcmp(t, "EXTERN")) {
			expect(&L, "(");
			while ((t = peek(&L)) != NULL && strcmp(t, ")") != 0) {
				if (strcmp(t, ",") != 0)
					gsym_get(t)->pull = 1;
				L.pos++;
			}
			expect(&L, ")");
		} else if (!strcmp(t, "SECTIONS")) {
			sections_block(&L);
		} else if (!strcmp(t, "MEMORY") || !strcmp(t, "PHDRS") || !strcmp(t, "VERSION")) {
			warn("%s: %s block ignored", path, t);
			skip_block(&L);
		} else if (!strcmp(t, "PROVIDE") || !strcmp(t, "PROVIDE_HIDDEN") || !strcmp(t, "HIDDEN")) {
			char *name;
			char *e;

			expect(&L, "(");
			name = xstrdup(next(&L) ? L.t[L.pos - 1].s : "");
			expect(&L, "=");
			e = join_expr(&L);
			add_defsym(name, e, strcmp(t, "HIDDEN") != 0);
			expect(&L, ")");
		} else if (peek(&L) && !strcmp(peek(&L), "=")) {
			char *name;
			char *e;

			name = xstrdup(t);
			L.pos++;
			e = join_expr(&L);
			if (!strcmp(name, ".")) {
				u64 v = num(e, &ok);

				if (ok && !have_ttext) {
					have_ttext = 1;
					opt_ttext = v;
				}
			} else {
				add_defsym(name, e, 0);
			}
		} else {
			die("%s: unsupported linker script command '%s'", path, t);
		}
	}
}

void script_load_file(const char *path)
{
	unsigned char *buf;
	size_t len;

	buf = read_file(path, &len);
	if (!buf)
		die("cannot open linker script %s", path);
	script_parse(path, buf, len, 0);
}
