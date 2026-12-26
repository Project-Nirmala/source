#include <ctype.h>
#include "cc.h"

#define MAX_COND 64
#define MAX_INCLUDE 64
#define MAX_EXPAND 128

struct sb {
	char *data;
	size_t len;
	size_t cap;
};

#define MAX_PARAMS 32
#define MAX_INC_DIRS 64

struct macro {
	char *name;
	char *value;
	char *params[MAX_PARAMS];
	int nparams;
	int is_func;
	int variadic;
	int busy;
	struct macro *next;
};

static const char *inc_dirs[MAX_INC_DIRS];
static int ninc;

void pp_add_include(const char *dir)
{
	if (ninc == MAX_INC_DIRS)
		die("too many include directories");
	inc_dirs[ninc++] = dir;
}

static struct macro *macros;
static int inc_depth;
static const char *pp_file = "<input>";

static void sb_add(struct sb *b, const char *s, size_t n)
{
	if (b->len + n + 1 > b->cap) {
		b->cap = (b->len + n + 1) * 2;
		b->data = realloc(b->data, b->cap);
		if (!b->data)
			die("out of memory");
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static struct macro *find_macro(const char *name, size_t n)
{
	struct macro *m;

	for (m = macros; m; m = m->next)
		if (strlen(m->name) == n && strncmp(m->name, name, n) == 0)
			return m;
	return NULL;
}

void pp_define(const char *name, const char *value)
{
	struct macro *m;

	m = find_macro(name, strlen(name));
	if (!m) {
		m = xalloc(sizeof *m);
		m->name = xstrdup(name);
		m->next = macros;
		macros = m;
	}
	m->value = xstrdup(value);
	m->is_func = 0;
	m->nparams = 0;
	m->variadic = 0;
}

static void pp_undef(const char *name, size_t n)
{
	struct macro **pp;

	for (pp = &macros; *pp; pp = &(*pp)->next)
		if (strlen((*pp)->name) == n
		    && strncmp((*pp)->name, name, n) == 0) {
			*pp = (*pp)->next;
			return;
		}
}

static const char *pending_undef[64];
static int npending_undef;

void pp_undef_name(const char *name)
{
	if (npending_undef == 64)
		die("too many -U options");
	pending_undef[npending_undef++] = name;
}

static void sb_init(struct sb *b)
{
	b->data = NULL;
	b->len = 0;
	b->cap = 0;
	sb_add(b, "", 0);
}

static const char *skip_str(const char *s)
{
	char quote;

	quote = *s++;
	while (*s && *s != quote) {
		if (*s == '\\' && s[1])
			s++;
		s++;
	}
	return *s ? s + 1 : s;
}

static int is_id_start(char c)
{
	return isalpha((unsigned char)c) || c == '_';
}

static int is_id_char(char c)
{
	return isalnum((unsigned char)c) || c == '_';
}

static const char *ws(const char *s)
{
	while (*s == ' ' || *s == '\t' || *s == '\f' || *s == '\v' || *s == '\r')
		s++;
	return s;
}

static char *trim_dup(const char *a, const char *b)
{
	char *r;

	while (a < b && (*a == ' ' || *a == '\t'))
		a++;
	while (b > a && (b[-1] == ' ' || b[-1] == '\t'))
		b--;
	r = xalloc((size_t)(b - a) + 1);
	memcpy(r, a, (size_t)(b - a));
	return r;
}

static const char *collect_args(const char *s, char **args, int *count,
				int line, int fixed)
{
	const char *start;
	int level;
	int n;

	level = 1;
	n = 0;
	start = ++s;
	while (*s) {
		if (*s == '"' || *s == '\'') {
			s = skip_str(s);
			continue;
		}
		if (*s == '(') {
			level++;
		} else if (*s == ')' || (*s == ',' && level == 1 && n != fixed)) {
			if (*s == ')' && --level == 0) {
				if (n == MAX_PARAMS)
					die_at(line, "too many macro arguments");
				args[n++] = trim_dup(start, s);
				*count = n;
				return s + 1;
			}
			if (*s == ',') {
				if (n == MAX_PARAMS)
					die_at(line, "too many macro arguments");
				args[n++] = trim_dup(start, s);
				start = s + 1;
			}
		}
		s++;
	}
	die_at(line, "unterminated macro invocation");
	return s;
}

static int param_index(struct macro *m, const char *s, size_t n)
{
	int i;

	for (i = 0; i < m->nparams; i++)
		if (strlen(m->params[i]) == n && strncmp(m->params[i], s, n) == 0)
			return i;
	return -1;
}

extern long time(long *t);

static void build_stamp(char *buf, int date)
{
	static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May",
	    "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	long t;
	long days;
	long secs;
	long z;
	long era;
	long doe;
	long yoe;
	long y;
	long doy;
	long mp;
	long d;
	long m;

	t = time(NULL);
	days = t / 86400;
	secs = t % 86400;
	if (secs < 0) {
		secs += 86400;
		days--;
	}
	if (!date) {
		sprintf(buf, "%02ld:%02ld:%02ld", secs / 3600, secs / 60 % 60,
			secs % 60);
		return;
	}
	z = days + 719468;
	era = (z >= 0 ? z : z - 146096) / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = yoe + era * 400;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	d = doy - (153 * mp + 2) / 5 + 1;
	m = mp < 10 ? mp + 3 : mp - 9;
	if (m <= 2)
		y++;
	sprintf(buf, "%s %2ld %ld", mon[m - 1], d, y);
}

static void expand(const char *s, struct sb *out, int depth, int line);

/* prefixes a macro name that must never be expanded again */
#define NOEXP '\001'

static void unpaint(struct sb *b)
{
	size_t i;
	size_t j;

	for (i = j = 0; i < b->len; i++)
		if (b->data[i] != NOEXP)
			b->data[j++] = b->data[i];
	b->len = j;
	if (b->data)
		b->data[j] = '\0';
}

static void stringize(struct sb *out, const char *a)
{
	sb_add(out, "\"", 1);
	while (*a) {
		if (*a == NOEXP) {
			a++;
			continue;
		}
		if (*a == '"' || *a == '\\')
			sb_add(out, "\\", 1);
		sb_add(out, a, 1);
		a++;
	}
	sb_add(out, "\"", 1);
}

static void substitute(struct macro *m, char **args, struct sb *out,
		       int depth, int line)
{
	const char *b;
	const char *start;
	const char *look;
	struct sb tmp;
	int i;
	int raw;
	int pasted;

	pasted = 0;
	b = m->value;
	while (*b) {
		if (*b == '"' || *b == '\'') {
			start = b;
			b = skip_str(b);
			sb_add(out, start, (size_t)(b - start));
			pasted = 0;
		} else if (*b == '#' && b[1] == '#') {
			while (out->len && (out->data[out->len - 1] == ' '
			       || out->data[out->len - 1] == '\t'))
				out->data[--out->len] = '\0';
			b = ws(b + 2);
			pasted = 1;
			if (m->variadic && is_id_start(*b)) {
				const char *e = b;

				while (is_id_char(*e))
					e++;
				i = param_index(m, b, (size_t)(e - b));
				if (i == m->nparams - 1 && !args[i][0]
				    && out->len && out->data[out->len - 1] == ',')
					out->data[--out->len] = '\0';
			}
		} else if (*b == '#') {
			look = ws(b + 1);
			i = is_id_start(*look) ? param_index(m, look,
			    (size_t)(0 + strspn(look, "abcdefghijklmnopqrstuvwxyz"
			    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"))) : -1;
			if (i < 0) {
				sb_add(out, b++, 1);
			} else {
				stringize(out, args[i]);
				b = look + strspn(look, "abcdefghijklmnopqrstuvwxyz"
				    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
			}
			pasted = 0;
		} else if (is_id_start(*b)) {
			start = b;
			while (is_id_char(*b))
				b++;
			i = param_index(m, start, (size_t)(b - start));
			if (i < 0) {
				sb_add(out, start, (size_t)(b - start));
			} else {
				look = ws(b);
				raw = pasted || (look[0] == '#' && look[1] == '#');
				if (raw) {
					const char *a;

					for (a = args[i]; *a; a++)
						if (*a != NOEXP)
							sb_add(out, a, 1);
				} else {
					sb_init(&tmp);
					expand(args[i], &tmp, depth + 1, line);
					sb_add(out, tmp.data, tmp.len);
					free(tmp.data);
				}
			}
			pasted = 0;
		} else {
			sb_add(out, b++, 1);
			pasted = 0;
		}
	}
}

static void expand(const char *s, struct sb *out, int depth, int line)
{
	const char *start;
	const char *p;
	const char *end;
	struct macro *m;
	struct sb body;
	char *args[MAX_PARAMS];
	int count;

	while (*s) {
		if (*s == '"' || *s == '\'') {
			start = s;
			s = skip_str(s);
			sb_add(out, start, (size_t)(s - start));
		} else if (*s == NOEXP) {
			start = s++;
			while (is_id_char(*s))
				s++;
			sb_add(out, start, (size_t)(s - start));
		} else if (is_id_start(*s)) {
			start = s;
			while (is_id_char(*s))
				s++;
			if (s - start == 8
			    && strncmp(start, "__LINE__", 8) == 0) {
				char num[16];

				sprintf(num, "%d", line);
				sb_add(out, num, strlen(num));
				continue;
			}
			if (s - start == 8
			    && strncmp(start, "__FILE__", 8) == 0) {
				stringize(out, pp_file);
				continue;
			}
			if (s - start == 7 && strncmp(start, "_Pragma", 7) == 0
			    && *ws(s) == '(') {
				p = ws(s) + 1;
				while (*p && *p != ')') {
					if (*p == '"')
						p = skip_str(p);
					else
						p++;
				}
				if (*p == ')')
					p++;
				s = p;
				continue;
			}
			if (s - start == 8
			    && (strncmp(start, "__DATE__", 8) == 0
			    || strncmp(start, "__TIME__", 8) == 0)) {
				char tbuf[32];

				build_stamp(tbuf, start[2] == 'D');
				stringize(out, tbuf);
				continue;
			}
			m = find_macro(start, (size_t)(s - start));
			if (m && m->busy) {
				char mark = NOEXP;

				sb_add(out, &mark, 1);
			}
			if (!m || m->busy || depth >= MAX_EXPAND) {
				sb_add(out, start, (size_t)(s - start));
				continue;
			}
			if (!m->is_func) {
				m->busy = 1;
				expand(m->value, out, depth + 1, line);
				m->busy = 0;
				continue;
			}
			p = ws(s);
			if (*p != '(') {
				sb_add(out, start, (size_t)(s - start));
				continue;
			}
			end = collect_args(p, args, &count, line,
			    m->variadic ? m->nparams - 1 : -1);
			if (count == 1 && !args[0][0] && m->nparams == 0)
				count = 0;
			if (m->variadic && count == m->nparams - 1) {
				args[count++] = xstrdup("");
			}
			if (count != m->nparams)
				die_at(line, "macro '%s' expects %d arguments",
				       m->name, m->nparams);
			sb_init(&body);
			substitute(m, args, &body, depth, line);
			m->busy = 1;
			expand(body.data, out, depth + 1, line);
			m->busy = 0;
			free(body.data);
			s = end;
		} else {
			sb_add(out, s, 1);
			s++;
		}
	}
}

static char *strip(const char *src)
{
	struct sb b;
	const char *p;
	char quote;
	int owed = 0;

	b.data = NULL;
	b.len = 0;
	b.cap = 0;
	sb_add(&b, "", 0);
	p = src;
	while (*p) {
		if (p[0] == '\\' && p[1] == '\n') {
			p += 2;
			owed++;
		} else if (p[0] == '/' && p[1] == '*') {
			p += 2;
			while (*p && !(p[0] == '*' && p[1] == '/')) {
				if (*p == '\n')
					owed++;
				p++;
			}
			if (*p)
				p += 2;
			sb_add(&b, " ", 1);
		} else if (p[0] == '/' && p[1] == '/') {
			while (*p && *p != '\n') {
				if (p[0] == '\\' && p[1] == '\n') {
					owed++;
					p++;
				}
				p++;
			}
			sb_add(&b, " ", 1);
		} else if (*p == '"' || *p == '\'') {
			quote = *p;
			sb_add(&b, p++, 1);
			while (*p && *p != quote && *p != '\n') {
				if (*p == '\\' && p[1])
					sb_add(&b, p++, 1);
				sb_add(&b, p++, 1);
			}
			if (*p == quote)
				sb_add(&b, p++, 1);
		} else if (*p == '\n') {
			sb_add(&b, p++, 1);
			for (; owed > 0; owed--)
				sb_add(&b, "\n", 1);
		} else {
			sb_add(&b, p++, 1);
		}
	}
	return b.data;
}

static const char *skip_ws(const char *s)
{
	while (*s == ' ' || *s == '\t' || *s == '\f' || *s == '\v' || *s == '\r')
		s++;
	return s;
}

static size_t ident_len(const char *s)
{
	size_t n;

	n = 0;
	while (isalnum((unsigned char)s[n]) || s[n] == '_')
		n++;
	return n;
}

struct ev {
	const char *p;
	int line;
	int noeval;
};

struct evv {
	unsigned long v;
	int u;
};

static struct evv ev_cond(struct ev *e);

static void ev_ws(struct ev *e)
{
	while (*e->p == ' ' || *e->p == '\t')
		e->p++;
}

static struct evv evv_make(unsigned long v, int u)
{
	struct evv r;

	r.v = v;
	r.u = u;
	return r;
}

static unsigned long ev_escape(struct ev *e)
{
	unsigned long v;
	int n;
	int digits;

	e->p++;
	switch (*e->p) {
	case 'n': e->p++; return 10;
	case 't': e->p++; return 9;
	case 'r': e->p++; return 13;
	case 'a': e->p++; return 7;
	case 'b': e->p++; return 8;
	case 'f': e->p++; return 12;
	case 'v': e->p++; return 11;
	case 'e': e->p++; return 27;
	case 'x':
		e->p++;
		v = 0;
		while (isxdigit((unsigned char)*e->p)) {
			v = v * 16 + (unsigned long)(isdigit((unsigned char)*e->p)
			    ? *e->p - '0'
			    : tolower((unsigned char)*e->p) - 'a' + 10);
			e->p++;
		}
		return v;
	case 'u':
	case 'U':
		digits = *e->p == 'u' ? 4 : 8;
		e->p++;
		v = 0;
		for (n = 0; n < digits && isxdigit((unsigned char)*e->p); n++) {
			v = v * 16 + (unsigned long)(isdigit((unsigned char)*e->p)
			    ? *e->p - '0'
			    : tolower((unsigned char)*e->p) - 'a' + 10);
			e->p++;
		}
		return v;
	default:
		break;
	}
	if (*e->p >= '0' && *e->p <= '7') {
		v = 0;
		for (n = 0; n < 3 && *e->p >= '0' && *e->p <= '7'; n++)
			v = v * 8 + (unsigned long)(*e->p++ - '0');
		return v;
	}
	v = (unsigned char)*e->p;
	e->p++;
	return v;
}

static struct evv ev_char(struct ev *e, int wide)
{
	unsigned long v;
	unsigned long acc;
	int count;

	e->p++;
	acc = 0;
	count = 0;
	while (*e->p != '\'') {
		if (*e->p == '\0')
			die_at(e->line, "bad character constant in #if");
		if (*e->p == '\\')
			v = ev_escape(e);
		else if (wide && (unsigned char)*e->p >= 0x80)
			v = utf8_decode(&e->p);
		else
			v = (unsigned char)*e->p++;
		if (wide)
			acc = v;
		else
			acc = ((acc << 8) | (v & 255)) & 0xFFFFFFFFUL;
		count++;
	}
	e->p++;
	if (count == 0)
		die_at(e->line, "empty character constant in #if");
	if (!wide) {
		if (count == 1)
			return evv_make((unsigned long)(long)(signed char)acc, 0);
		return evv_make((unsigned long)(long)(int)(unsigned int)acc, 0);
	}
	if (wide == 1)
		return evv_make((unsigned long)(long)(int)(unsigned int)acc, 0);
	return evv_make(acc, 0);
}

static struct evv ev_number(struct ev *e)
{
	unsigned long v;
	int base;
	int d;
	int u;
	int nondec;

	v = 0;
	base = 10;
	nondec = 0;
	if (e->p[0] == '0' && (e->p[1] == 'x' || e->p[1] == 'X')) {
		base = 16;
		e->p += 2;
		nondec = 1;
	} else if (e->p[0] == '0' && (e->p[1] == 'b' || e->p[1] == 'B')) {
		base = 2;
		e->p += 2;
		nondec = 1;
	} else if (e->p[0] == '0') {
		base = 8;
		nondec = 1;
	}
	for (;;) {
		if (isdigit((unsigned char)*e->p))
			d = *e->p - '0';
		else if (base == 16 && isxdigit((unsigned char)*e->p))
			d = tolower((unsigned char)*e->p) - 'a' + 10;
		else
			break;
		if (d >= base)
			die_at(e->line, "bad number in #if");
		v = v * (unsigned long)base + (unsigned long)d;
		e->p++;
	}
	u = 0;
	while (*e->p == 'u' || *e->p == 'U' || *e->p == 'l' || *e->p == 'L') {
		if (*e->p == 'u' || *e->p == 'U')
			u = 1;
		e->p++;
	}
	if (v > 0x7FFFFFFFFFFFFFFFUL && (nondec || !u))
		u = 1;
	return evv_make(v, u);
}

static struct evv ev_unary(struct ev *e)
{
	struct evv v;
	int depth;
	int wide;

	ev_ws(e);
	switch (*e->p) {
	case '!':
		e->p++;
		v = ev_unary(e);
		return evv_make(v.v == 0, 0);
	case '~':
		e->p++;
		v = ev_unary(e);
		return evv_make(~v.v, v.u);
	case '-':
		e->p++;
		v = ev_unary(e);
		return evv_make(0UL - v.v, v.u);
	case '+':
		e->p++;
		return ev_unary(e);
	case '(':
		e->p++;
		v = ev_cond(e);
		ev_ws(e);
		if (*e->p != ')')
			die_at(e->line, "missing ')' in #if");
		e->p++;
		return v;
	case '\'':
		return ev_char(e, 0);
	default:
		break;
	}
	wide = 0;
	if (e->p[0] == 'L' && e->p[1] == '\'') {
		wide = 1;
		e->p++;
	} else if ((e->p[0] == 'u' || e->p[0] == 'U') && e->p[1] == '\'') {
		wide = 2;
		e->p++;
	} else if (e->p[0] == 'u' && e->p[1] == '8' && e->p[2] == '\'') {
		wide = 0;
		e->p += 2;
		return ev_char(e, 0);
	}
	if (wide)
		return ev_char(e, wide);
	if (isdigit((unsigned char)*e->p))
		return ev_number(e);
	if (is_id_start(*e->p)) {
		while (is_id_char(*e->p))
			e->p++;
		ev_ws(e);
		if (*e->p == '(') {
			depth = 0;
			do {
				if (*e->p == '(')
					depth++;
				else if (*e->p == ')')
					depth--;
				e->p++;
			} while (*e->p && depth > 0);
		}
		return evv_make(0, 0);
	}
	die_at(e->line, "bad expression in #if");
	return evv_make(0, 0);
}

enum { EV_MUL = 1, EV_DIV, EV_MOD, EV_ADD, EV_SUB, EV_SHL, EV_SHR, EV_LT,
       EV_GT, EV_LE, EV_GE, EV_EQ, EV_NE, EV_AND, EV_XOR, EV_OR, EV_LAND,
       EV_LOR };

static int ev_op(const char *p, int *len, int *op)
{
	*len = 2;
	if (p[0] == '<' && p[1] == '<') { *op = EV_SHL; return 8; }
	if (p[0] == '>' && p[1] == '>') { *op = EV_SHR; return 8; }
	if (p[0] == '<' && p[1] == '=') { *op = EV_LE; return 7; }
	if (p[0] == '>' && p[1] == '=') { *op = EV_GE; return 7; }
	if (p[0] == '=' && p[1] == '=') { *op = EV_EQ; return 6; }
	if (p[0] == '!' && p[1] == '=') { *op = EV_NE; return 6; }
	if (p[0] == '&' && p[1] == '&') { *op = EV_LAND; return 2; }
	if (p[0] == '|' && p[1] == '|') { *op = EV_LOR; return 1; }
	*len = 1;
	switch (p[0]) {
	case '*': *op = EV_MUL; return 10;
	case '/': *op = EV_DIV; return 10;
	case '%': *op = EV_MOD; return 10;
	case '+': *op = EV_ADD; return 9;
	case '-': *op = EV_SUB; return 9;
	case '<': *op = EV_LT; return 7;
	case '>': *op = EV_GT; return 7;
	case '&': *op = EV_AND; return 5;
	case '^': *op = EV_XOR; return 4;
	case '|': *op = EV_OR; return 3;
	default: break;
	}
	return 0;
}

static struct evv ev_binary(struct ev *e, int min_prec)
{
	struct evv l;
	struct evv r;
	int prec;
	int len;
	int op;
	int u;
	long sl;
	long sr;

	l = ev_unary(e);
	for (;;) {
		ev_ws(e);
		prec = ev_op(e->p, &len, &op);
		if (prec == 0 || prec < min_prec)
			return l;
		e->p += len;
		if (op == EV_LAND || op == EV_LOR) {
			int skip;

			skip = op == EV_LAND ? l.v == 0 : l.v != 0;
			if (skip)
				e->noeval++;
			r = ev_binary(e, prec + 1);
			if (skip)
				e->noeval--;
			l = evv_make(op == EV_LAND ? (l.v && r.v) : (l.v || r.v), 0);
			continue;
		}
		r = ev_binary(e, prec + 1);
		u = l.u || r.u;
		sl = (long)l.v;
		sr = (long)r.v;
		switch (op) {
		case EV_MUL: l = evv_make(l.v * r.v, u); break;
		case EV_DIV:
		case EV_MOD:
			if (r.v == 0) {
				if (!e->noeval)
					die_at(e->line,
					       "division by zero in #if");
				l = evv_make(0, u);
			} else if (u) {
				l = evv_make(op == EV_DIV ? l.v / r.v : l.v % r.v, 1);
			} else {
				l = evv_make((unsigned long)(op == EV_DIV
				    ? sl / sr : sl % sr), 0);
			}
			break;
		case EV_ADD: l = evv_make(l.v + r.v, u); break;
		case EV_SUB: l = evv_make(l.v - r.v, u); break;
		case EV_SHL: l = evv_make(l.v << (r.v & 63), l.u); break;
		case EV_SHR:
			if (l.u)
				l = evv_make(l.v >> (r.v & 63), 1);
			else
				l = evv_make((unsigned long)(sl >> (r.v & 63)), 0);
			break;
		case EV_LT: l = evv_make(u ? l.v < r.v : sl < sr, 0); break;
		case EV_GT: l = evv_make(u ? l.v > r.v : sl > sr, 0); break;
		case EV_LE: l = evv_make(u ? l.v <= r.v : sl <= sr, 0); break;
		case EV_GE: l = evv_make(u ? l.v >= r.v : sl >= sr, 0); break;
		case EV_EQ: l = evv_make(l.v == r.v, 0); break;
		case EV_NE: l = evv_make(l.v != r.v, 0); break;
		case EV_AND: l = evv_make(l.v & r.v, u); break;
		case EV_XOR: l = evv_make(l.v ^ r.v, u); break;
		default: l = evv_make(l.v | r.v, u); break;
		}
	}
}

static struct evv ev_cond(struct ev *e)
{
	struct evv c;
	struct evv a;
	struct evv b;
	int u;

	c = ev_binary(e, 1);
	ev_ws(e);
	if (*e->p != '?')
		return c;
	e->p++;
	if (c.v == 0)
		e->noeval++;
	a = ev_cond(e);
	if (c.v == 0)
		e->noeval--;
	ev_ws(e);
	if (*e->p != ':')
		die_at(e->line, "missing ':' in #if");
	e->p++;
	if (c.v != 0)
		e->noeval++;
	b = ev_cond(e);
	if (c.v != 0)
		e->noeval--;
	u = a.u || b.u;
	return c.v ? evv_make(a.v, u) : evv_make(b.v, u);
}

static int eval_if(const char *s, int line)
{
	struct sb b;
	struct sb x;
	struct ev e;
	const char *p;
	size_t n;
	int paren;
	struct evv v;

	sb_init(&b);
	p = skip_ws(s);
	while (*p) {
		if (strncmp(p, "defined", 7) == 0 && !isalnum((unsigned char)p[7])
		    && p[7] != '_') {
			p = skip_ws(p + 7);
			paren = *p == '(';
			if (paren)
				p = skip_ws(p + 1);
			n = ident_len(p);
			sb_add(&b, find_macro(p, n) ? " 1 " : " 0 ", 3);
			p = skip_ws(p + n);
			if (paren && *p == ')')
				p++;
		} else if (is_id_start(*p)) {
			n = ident_len(p);
			sb_add(&b, p, n);
			p += n;
		} else {
			sb_add(&b, p++, 1);
		}
	}
	sb_init(&x);
	expand(b.data, &x, 0, line);
	unpaint(&x);
	e.p = x.data;
	e.line = line;
	e.noeval = 0;
	v = ev_cond(&e);
	ev_ws(&e);
	if (*e.p)
		die_at(line, "extra tokens in #if expression");
	free(b.data);
	free(x.data);
	return v.v != 0;
}

static void define_func(char *name, const char *a, int line)
{
	struct macro *m;
	size_t n;

	pp_define(name, "");
	m = find_macro(name, strlen(name));
	m->is_func = 1;
	a = skip_ws(a);
	while (*a && *a != ')') {
		if (a[0] == '.' && a[1] == '.' && a[2] == '.') {
			if (m->nparams == MAX_PARAMS)
				die_at(line, "bad macro parameter list");
			m->params[m->nparams++] = xstrdup("__VA_ARGS__");
			m->variadic = 1;
			a = skip_ws(a + 3);
			break;
		}
		n = ident_len(a);
		if (!n || m->nparams == MAX_PARAMS)
			die_at(line, "bad macro parameter list");
		m->params[m->nparams] = xalloc(n + 1);
		memcpy(m->params[m->nparams++], a, n);
		a = skip_ws(a + n);
		if (a[0] == '.' && a[1] == '.' && a[2] == '.') {
			m->variadic = 1;
			a = skip_ws(a + 3);
			break;
		}
		if (*a == ',')
			a = skip_ws(a + 1);
	}
	if (*a != ')')
		die_at(line, "bad macro parameter list");
	m->value = xstrdup(skip_ws(a + 1));
}

static int next_include_dir(const char *path)
{
	int i, start = 0;
	size_t len, best = 0;

	for (i = 0; i < ninc; i++) {
		len = strlen(inc_dirs[i]);
		if (len > best && !strncmp(path, inc_dirs[i], len) && path[len] == '/') {
			best = len;
			start = i + 1;
		}
	}
	return start;
}

static char *find_include(const char *dir, const char *name, int angle, int start,
			  char **found)
{
	char *path;
	FILE *f;
	int i;

	if (name[0] == '/') {
		f = fopen(name, "rb");
		if (f) {
			fclose(f);
			*found = xstrdup(name);
			return read_file(name);
		}
	}
	for (i = start >= 0 ? start : angle ? 0 : -1; i < ninc; i++) {
		if (i < 0)
			path = xalloc(strlen(dir) + strlen(name) + 2);
		else
			path = xalloc(strlen(inc_dirs[i]) + strlen(name) + 2);
		if (i < 0) {
			strcpy(path, dir);
			strcat(path, name);
		} else {
			sprintf(path, "%s/%s", inc_dirs[i], name);
		}
		f = fopen(path, "rb");
		if (f) {
			fclose(f);
			*found = path;
			return read_file(path);
		}
	}
	return NULL;
}

static char *dir_of(const char *path)
{
	char *d;
	char *slash;

	d = xstrdup(path);
	slash = strrchr(d, '/');
	if (slash)
		slash[1] = '\0';
	else
		d[0] = '\0';
	return d;
}

static int call_open(const char *s)
{
	struct macro *m;
	const char *start;
	const char *p;
	int depth;

	while (*s) {
		if (*s == '"' || *s == '\'') {
			s = skip_str(s);
			continue;
		}
		if (!is_id_start(*s)) {
			s++;
			continue;
		}
		start = s;
		while (is_id_char(*s))
			s++;
		m = find_macro(start, (size_t)(s - start));
		if (!m || !m->is_func)
			continue;
		p = ws(s);
		if (!*p)
			return 2;
		if (*p != '(')
			continue;
		depth = 0;
		while (*p) {
			if (*p == '"' || *p == '\'') {
				p = skip_str(p);
				continue;
			}
			if (*p == '(')
				depth++;
			else if (*p == ')' && --depth == 0)
				break;
			p++;
		}
		if (depth > 0)
			return 1;
		s = *p ? p + 1 : p;
	}
	return 0;
}

static void line_marker(struct sb *out, int line, const char *path)
{
	char num[24];

	sb_add(out, "# ", 2);
	sprintf(num, "%d", line);
	sb_add(out, num, strlen(num));
	sb_add(out, " \"", 2);
	while (*path) {
		if (*path == '"' || *path == '\\')
			sb_add(out, "\\", 1);
		sb_add(out, path, 1);
		path++;
	}
	sb_add(out, "\"\n", 2);
}

char *preprocess(const char *src, const char *path)
{
	struct sb out;
	struct sb line;
	struct sb tmp;
	char *text;
	const char *p;
	const char *q;
	const char *eol;
	char *incpath;
	char *incsrc;
	char *incout;
	char *incname;
	char *dir;
	char quote;
	size_t n;
	int active[MAX_COND];
	int taken[MAX_COND];
	int top;
	int lineno;
	int skipping;
	int extra;
	int co;
	const char *saved_file;
	const char *saved_cur;

	out.data = NULL;
	out.len = 0;
	out.cap = 0;
	sb_add(&out, "", 0);
	if (inc_depth == 0) {
		pp_define("__STDC__", "1");
		pp_define("__STDC_VERSION__", "201112L");
		pp_define("__STDC_UTF_16__", "1");
		pp_define("__STDC_UTF_32__", "1");
		pp_define("__STDC_NO_COMPLEX__", "1");
		pp_define("__STDC_NO_THREADS__", "1");
		pp_define("__STDC_HOSTED__", "1");
		pp_define("__NIRCC__", "1");
#ifdef NIRCC_GCC_COMPAT
		pp_define("__VERSION__", "\"4.2.1 nircc\"");
#endif
		pp_define("__linux__", "1");
		pp_define("__linux", "1");
		pp_define("__unix__", "1");
		pp_define("__unix", "1");
		pp_define("__ELF__", "1");
		pp_define("__CHAR_BIT__", "8");
		if (tg->bits == 64) {
			pp_define("__LP64__", "1");
			pp_define("_LP64", "1");
			pp_define("__SIZEOF_LONG__", "8");
			pp_define("__SIZEOF_POINTER__", "8");
		} else {
			pp_define("__ILP32__", "1");
			pp_define("__SIZEOF_LONG__", "4");
			pp_define("__SIZEOF_POINTER__", "4");
		}
		pp_define("__SIZEOF_INT__", "4");
		pp_define("__SIZEOF_SHORT__", "2");
		pp_define("__SIZEOF_LONG_LONG__", "8");
		pp_define("__ORDER_LITTLE_ENDIAN__", "1234");
		pp_define("__ORDER_BIG_ENDIAN__", "4321");
		pp_define("__BYTE_ORDER__", "__ORDER_LITTLE_ENDIAN__");
		pp_define("__SIZE_TYPE__", tg->bits == 64 ? "long unsigned int" : "unsigned int");
		pp_define("__PTRDIFF_TYPE__", tg->bits == 64 ? "long int" : "int");
		pp_define("__INTPTR_TYPE__", tg->bits == 64 ? "long int" : "int");
		pp_define("__UINTPTR_TYPE__", tg->bits == 64 ? "long unsigned int" : "unsigned int");
		pp_define("__INTMAX_TYPE__", tg->bits == 64 ? "long int" : "long long int");
		pp_define("__UINTMAX_TYPE__", tg->bits == 64 ? "long unsigned int" : "long long unsigned int");
		pp_define("__WCHAR_TYPE__", "int");
		pp_define("__WINT_TYPE__", "unsigned int");
		pp_define("__SIZEOF_SIZE_T__", tg->bits == 64 ? "8" : "4");
		pp_define("__SIZEOF_WCHAR_T__", "4");
		{
			int u;

			for (u = 0; u < npending_undef; u++)
				pp_undef(pending_undef[u], strlen(pending_undef[u]));
		}
		pp_define(tg->bits == 64 ? "__x86_64__" : "__i386__", "1");
	}
	saved_file = pp_file;
	saved_cur = cur_file;
	pp_file = path;
	cur_file = path;
	text = strip(src);
	dir = dir_of(path);
	top = 0;
	active[0] = 1;
	taken[0] = 1;
	lineno = 0;
	p = text;
	while (*p) {
		lineno++;
		eol = strchr(p, '\n');
		if (!eol)
			eol = p + strlen(p);
		line.data = NULL;
		line.len = 0;
		line.cap = 0;
		sb_add(&line, p, (size_t)(eol - p));
		q = skip_ws(line.data);
		skipping = !active[top];
		if (*q == '#') {
			q = skip_ws(q + 1);
			n = ident_len(q);
			if ((n == 5 && strncmp(q, "ifdef", 5) == 0)
			    || (n == 6 && strncmp(q, "ifndef", 6) == 0)) {
				const char *a;
				int found;

				a = skip_ws(q + n);
				found = find_macro(a, ident_len(a)) != NULL;
				if (n == 6)
					found = !found;
				if (top + 1 >= MAX_COND)
					die_at(lineno, "conditionals too deep");
				top++;
				active[top] = active[top - 1] && found;
				taken[top] = active[top];
			} else if (n == 2 && strncmp(q, "if", 2) == 0) {
				if (top + 1 >= MAX_COND)
					die_at(lineno, "conditionals too deep");
				top++;
				active[top] = active[top - 1]
				    && eval_if(q + 2, lineno);
				taken[top] = active[top];
			} else if (n == 4 && strncmp(q, "elif", 4) == 0) {
				if (top == 0)
					die_at(lineno, "#elif without #if");
				active[top] = active[top - 1] && !taken[top]
				    && eval_if(q + 4, lineno);
				taken[top] = taken[top] || active[top];
			} else if (n == 4 && strncmp(q, "else", 4) == 0) {
				if (top == 0)
					die_at(lineno, "#else without #if");
				active[top] = active[top - 1] && !taken[top];
				taken[top] = 1;
			} else if (n == 5 && strncmp(q, "endif", 5) == 0) {
				if (top == 0)
					die_at(lineno, "#endif without #if");
				top--;
			} else if (!skipping && n == 6
				   && strncmp(q, "define", 6) == 0) {
				const char *a;
				char *name;
				size_t nl;

				a = skip_ws(q + 6);
				nl = ident_len(a);
				if (!nl)
					die_at(lineno, "macro name missing");
				name = xalloc(nl + 1);
				memcpy(name, a, nl);
				if (a[nl] == '(')
					define_func(name, a + nl + 1, lineno);
				else
					pp_define(name, skip_ws(a + nl));
			} else if (!skipping && n == 5
				   && strncmp(q, "undef", 5) == 0) {
				const char *a;

				a = skip_ws(q + 5);
				pp_undef(a, ident_len(a));
			} else if (!skipping && ((n == 7 && strncmp(q, "include", 7) == 0)
				   || (n == 12 && strncmp(q, "include_next", 12) == 0))) {
				int next = n == 12;

				q = skip_ws(q + n);
				if (*q != '"' && *q != '<') {
					sb_init(&tmp);
					expand(q, &tmp, 0, lineno);
					unpaint(&tmp);
					q = skip_ws(tmp.data);
				}
				if (*q != '"' && *q != '<')
					die_at(lineno, "bad #include");
				quote = *q++ == '<' ? '>' : '"';
				n = 0;
				while (q[n] && q[n] != quote)
					n++;
				incname = xalloc(n + 1);
				memcpy(incname, q, n);
				if (inc_depth >= MAX_INCLUDE)
					die_at(lineno, "include nested too deep");
				incsrc = find_include(dir, incname, quote == '>',
						      next ? next_include_dir(path) : -1, &incpath);
				if (!incsrc)
					die_at(lineno, "cannot find '%s'", incname);
				inc_depth++;
				line_marker(&out, 1, incpath);
				incout = preprocess(incsrc, incpath);
				inc_depth--;
				free(incsrc);
				sb_add(&out, incout, strlen(incout));
				line_marker(&out, lineno, path);
			} else if (!skipping && n == 4
				   && strncmp(q, "line", 4) == 0) {
				int newline;
				const char *nm;
				size_t nl;

				sb_init(&tmp);
				expand(skip_ws(q + 4), &tmp, 0, lineno);
				unpaint(&tmp);
				q = skip_ws(tmp.data);
				if (!isdigit((unsigned char)*q))
					die_at(lineno, "bad #line");
				newline = 0;
				while (isdigit((unsigned char)*q))
					newline = newline * 10 + (*q++ - '0');
				q = skip_ws(q);
				if (*q == '"') {
					nm = ++q;
					while (*q && *q != '"')
						q++;
					nl = (size_t)(q - nm);
					pp_file = xstrndup(nm, nl);
				}
				line_marker(&out, newline - 1, pp_file);
				lineno = newline - 1;
			} else if (!skipping && n == 5
				   && strncmp(q, "error", 5) == 0) {
				die_at(lineno, "#error %s", skip_ws(q + 5));
			}
		} else if (!skipping) {
			extra = 0;
			while (*eol && (co = call_open(line.data))) {
				const char *nx;

				nx = eol + 1;
				if (co == 2) {
					const char *pk = nx;

					while (*pk == ' ' || *pk == '\t' || *pk == '\n'
					       || *pk == '\r')
						pk++;
					if (*pk != '(')
						break;
				}
				eol = strchr(nx, '\n');
				if (!eol)
					eol = nx + strlen(nx);
				sb_add(&line, " ", 1);
				sb_add(&line, nx, (size_t)(eol - nx));
				extra++;
			}
			lineno += extra;
			tmp.data = NULL;
			tmp.len = 0;
			tmp.cap = 0;
			sb_add(&tmp, "", 0);
			expand(line.data, &tmp, 0, lineno);
			unpaint(&tmp);
			sb_add(&out, tmp.data, tmp.len);
			free(tmp.data);
			while (extra-- > 0)
				sb_add(&out, "\n", 1);
		}
		sb_add(&out, "\n", 1);
		free(line.data);
		p = *eol ? eol + 1 : eol;
	}
	if (top != 0)
		die_at(lineno, "unterminated #if");
	pp_file = saved_file;
	cur_file = saved_cur;
	return out.data;
}