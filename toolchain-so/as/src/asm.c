#include "as.h"

#define MAXOPS 6

/* ---- input stack ---- */

struct input {
	struct input *next;
	char *buf;
	size_t len;
	size_t pos;
	const char *name;
	int line;
	int own;
};

static struct input *in_top;
static char **incdirs;
static int nincdirs;
static int in_comment;
static const char *file_sym_name;

struct macro {
	struct macro *next;
	char *name;
	char **params;
	char **defaults;
	int nparams;
	int vararg;
	char *body;
};

static struct macro *macros;
static long macro_counter;
static int macro_depth;

struct cond {
	int active;
	int taken;
	int parent;
};

static struct cond cstack[64];
static int ncond;

struct secstate {
	struct section *cur;
	struct section *prev;
};

static struct secstate sstack[32];
static int nsstack;
static struct section *prev_sec;
static int end_seen;

int cond_depth(void)
{
	return ncond;
}

void asm_add_incdir(const char *d)
{
	incdirs = xrealloc(incdirs, sizeof(*incdirs) * (size_t)(nincdirs + 1));
	incdirs[nincdirs++] = xstrdup(d);
}

static void push_input(char *buf, size_t len, const char *name, int own)
{
	struct input *i;

	i = xalloc(sizeof(*i));
	i->buf = buf;
	i->len = len;
	i->name = name;
	i->own = own;
	i->line = 0;
	i->next = in_top;
	in_top = i;
}

void set_mode(int m)
{
	mode = m;
}

/* returns a malloc'ed line, or NULL when all input is consumed */
static char *next_line(void)
{
	struct input *i;
	size_t s;
	size_t e;
	char *l;

	for (;;) {
		i = in_top;
		if (!i)
			return NULL;
		if (i->pos >= i->len) {
			in_top = i->next;
			if (in_top) {
				cur_file = in_top->name;
				cur_line = in_top->line;
			}
			if (i->own)
				free(i->buf);
			free(i);
			continue;
		}
		s = i->pos;
		e = s;
		while (e < i->len && i->buf[e] != '\n')
			e++;
		i->pos = e < i->len ? e + 1 : e;
		i->line++;
		cur_file = i->name;
		cur_line = i->line;
		l = xalloc(e - s + 2);
		memcpy(l, i->buf + s, e - s);
		return l;
	}
}

/* ---- text helpers ---- */

static void strip_comments(char *l)
{
	char *r;
	char *w;
	int q;

	r = w = l;
	q = 0;
	while (*r) {
		if (in_comment) {
			if (r[0] == '*' && r[1] == '/') {
				in_comment = 0;
				r += 2;
				*w++ = ' ';
			} else {
				r++;
			}
			continue;
		}
		if (q) {
			if (*r == '\\' && r[1]) {
				*w++ = *r++;
				*w++ = *r++;
				continue;
			}
			if (*r == q)
				q = 0;
			*w++ = *r++;
			continue;
		}
		if (*r == '"') {
			q = '"';
			*w++ = *r++;
			continue;
		}
		if (*r == '\'' && r[1] && r[1] != ' ') {
			/* character constant: copy 'c or '\x */
			*w++ = *r++;
			if (*r == '\\' && r[1]) {
				*w++ = *r++;
			}
			*w++ = *r++;
			continue;
		}
		if (r[0] == '/' && r[1] == '*') {
			in_comment = 1;
			r += 2;
			continue;
		}
		if (*r == '#')
			break;
		*w++ = *r++;
	}
	*w = 0;
}

static char *trim(char *s)
{
	char *e;

	while (*s == ' ' || *s == '\t' || *s == '\r')
		s++;
	e = s + strlen(s);
	while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'))
		e--;
	*e = 0;
	return s;
}

static int word_eq(const char *w, const char *s)
{
	return strcasecmp(w, s) == 0;
}

static int at_stmt_end(const char *p)
{
	skip_ws(&p);
	return *p == 0;
}

/* ---- string parsing ---- */

static int parse_string(const char **pp, struct frag *dummy, char **out, size_t *outlen)
{
	const char *p;
	char *buf;
	size_t n;
	size_t cap;
	int c;

	(void)dummy;
	p = *pp;
	skip_ws(&p);
	if (*p != '"') {
		err("expected a string");
		return 0;
	}
	p++;
	cap = 64;
	buf = xalloc(cap);
	n = 0;
	while (*p && *p != '"') {
		if (n + 2 >= cap) {
			cap *= 2;
			buf = xrealloc(buf, cap);
		}
		if (*p == '\\') {
			p++;
			c = (unsigned char)*p;
			switch (c) {
			case 'n': buf[n++] = '\n'; p++; break;
			case 't': buf[n++] = '\t'; p++; break;
			case 'r': buf[n++] = '\r'; p++; break;
			case 'b': buf[n++] = '\b'; p++; break;
			case 'f': buf[n++] = '\f'; p++; break;
			case 'v': buf[n++] = '\v'; p++; break;
			case 'a': buf[n++] = 7; p++; break;
			case 'e': buf[n++] = 27; p++; break;
			case 'x': {
				int v = 0;
				int k = 0;

				p++;
				while (k < 2 && isxdigit((unsigned char)*p)) {
					v = v * 16 + (isdigit((unsigned char)*p) ? *p - '0' :
						      tolower((unsigned char)*p) - 'a' + 10);
					p++;
					k++;
				}
				buf[n++] = (char)v;
				break;
			}
			default:
				if (c >= '0' && c <= '7') {
					int v = 0;
					int k = 0;

					while (k < 3 && *p >= '0' && *p <= '7') {
						v = v * 8 + (*p - '0');
						p++;
						k++;
					}
					buf[n++] = (char)v;
				} else if (c) {
					buf[n++] = (char)c;
					p++;
				}
				break;
			}
			continue;
		}
		buf[n++] = *p++;
	}
	if (*p != '"') {
		err("unterminated string");
	} else {
		p++;
	}
	*pp = p;
	*out = buf;
	*outlen = n;
	return 1;
}

/* ---- macros ---- */

static struct macro *macro_find(const char *name)
{
	struct macro *m;

	for (m = macros; m; m = m->next)
		if (strcmp(m->name, name) == 0)
			return m;
	return NULL;
}

static int is_block_start(const char *l)
{
	char w[32];
	const char *p;

	p = l;
	skip_ws(&p);
	if (*p != '.')
		return 0;
	parse_ident(&p, w, sizeof(w));
	return word_eq(w, ".macro") || word_eq(w, ".rept") || word_eq(w, ".irp") ||
	       word_eq(w, ".irpc") || word_eq(w, ".rep");
}

static int is_block_end(const char *l, const char *endname)
{
	char w[32];
	const char *p;

	p = l;
	skip_ws(&p);
	if (*p != '.')
		return 0;
	parse_ident(&p, w, sizeof(w));
	if (word_eq(endname, ".endm"))
		return word_eq(w, ".endm") || word_eq(w, ".endmacro");
	return word_eq(w, ".endr");
}

static char *collect_block(const char *endname)
{
	char *l;
	char *body;
	size_t n;
	size_t cap;
	int depth;
	char *t;
	size_t k;

	cap = 256;
	body = xalloc(cap);
	n = 0;
	depth = 1;
	for (;;) {
		l = next_line();
		if (!l) {
			err("missing %s", endname);
			break;
		}
		t = xstrdup(l);
		strip_comments(t);
		if (is_block_start(t) && (word_eq(endname, ".endm") ? 0 : 1)) {
			/* nested rept inside rept */
			if (!word_eq(endname, ".endm"))
				depth++;
		} else if (word_eq(endname, ".endm")) {
			char w[32];
			const char *p = t;

			skip_ws(&p);
			if (*p == '.') {
				parse_ident(&p, w, sizeof(w));
				if (word_eq(w, ".macro"))
					depth++;
			}
		}
		if (is_block_end(t, endname)) {
			depth--;
			if (depth == 0) {
				free(t);
				free(l);
				break;
			}
		}
		free(t);
		k = strlen(l);
		if (n + k + 2 >= cap) {
			cap = (n + k) * 2 + 16;
			body = xrealloc(body, cap);
		}
		memcpy(body + n, l, k);
		n += k;
		body[n++] = '\n';
		body[n] = 0;
		free(l);
	}
	return body;
}

static char *subst_text(const char *body, char **names, char **vals, int n, long uid)
{
	char *out;
	size_t cap;
	size_t len;
	const char *p;
	int i;
	size_t k;

	cap = strlen(body) * 2 + 64;
	out = xalloc(cap);
	len = 0;
	for (p = body; *p; ) {
		const char *rep;
		size_t rl;
		char tmp[32];

		rep = NULL;
		rl = 0;
		if (*p == '\\') {
			if (p[1] == '@') {
				sprintf(tmp, "%ld", uid);
				rep = tmp;
				rl = strlen(tmp);
				p += 2;
			} else if (p[1] == '(' && p[2] == ')') {
				rep = "";
				p += 3;
			} else {
				for (i = 0; i < n; i++) {
					k = strlen(names[i]);
					if (strncmp(p + 1, names[i], k) == 0 &&
					    !is_ident_char((unsigned char)p[1 + k])) {
						rep = vals[i];
						rl = strlen(rep);
						p += 1 + k;
						break;
					}
				}
			}
		}
		if (!rep) {
			if (len + 2 >= cap) {
				cap *= 2;
				out = xrealloc(out, cap);
			}
			out[len++] = *p++;
			continue;
		}
		if (len + rl + 2 >= cap) {
			cap = (len + rl) * 2 + 16;
			out = xrealloc(out, cap);
		}
		memcpy(out + len, rep, rl);
		len += rl;
	}
	out[len] = 0;
	return out;
}

static void define_macro(const char *p)
{
	struct macro *m;
	char name[128];
	char w[128];
	int cap;

	skip_ws(&p);
	if (!parse_ident(&p, name, sizeof(name))) {
		err("macro needs a name");
		free(collect_block(".endm"));
		return;
	}
	m = xalloc(sizeof(*m));
	m->name = xstrdup(name);
	cap = 0;
	for (;;) {
		skip_ws(&p);
		if (*p == ',')
			p++;
		skip_ws(&p);
		if (!parse_ident(&p, w, sizeof(w)))
			break;
		if (m->nparams == cap) {
			cap = cap ? cap * 2 : 8;
			m->params = xrealloc(m->params, sizeof(char *) * (size_t)cap);
			m->defaults = xrealloc(m->defaults, sizeof(char *) * (size_t)cap);
		}
		m->params[m->nparams] = xstrdup(w);
		m->defaults[m->nparams] = NULL;
		skip_ws(&p);
		if (*p == ':') {
			p++;
			parse_ident(&p, w, sizeof(w));
			if (word_eq(w, "vararg"))
				m->vararg = 1;
			skip_ws(&p);
		}
		if (*p == '=') {
			const char *q;

			p++;
			skip_ws(&p);
			q = p;
			while (*q && *q != ',' && *q != ' ' && *q != '\t')
				q++;
			m->defaults[m->nparams] = xstrndup(p, (size_t)(q - p));
			p = q;
		}
		m->nparams++;
	}
	m->body = collect_block(".endm");
	m->next = macros;
	macros = m;
}

static void expand_macro(struct macro *m, const char *p)
{
	char **vals;
	char *text;
	int i;
	int n;

	vals = xalloc(sizeof(char *) * (size_t)(m->nparams + 1));
	n = 0;
	skip_ws(&p);
	while (*p && n < m->nparams) {
		const char *q;
		const char *eq;
		int idx;

		idx = n;
		q = p;
		/* keyword argument name=value */
		eq = p;
		while (is_ident_char((unsigned char)*eq))
			eq++;
		if (*eq == '=' && eq > p) {
			for (i = 0; i < m->nparams; i++)
				if (strlen(m->params[i]) == (size_t)(eq - p) &&
				    strncmp(m->params[i], p, (size_t)(eq - p)) == 0)
					break;
			if (i < m->nparams) {
				idx = i;
				p = eq + 1;
				q = p;
			}
		}
		if (*q == '"') {
			q++;
			while (*q && *q != '"')
				q++;
			if (*q)
				q++;
			vals[idx] = xstrndup(p + 1, (size_t)(q - p) - 2);
		} else {
			while (*q && *q != ',' && !(m->nparams > 0 && (*q == ' ' || *q == '\t') && !m->vararg))
				q++;
			vals[idx] = xstrndup(p, (size_t)(q - p));
		}
		if (idx == n)
			n++;
		else if (idx >= n)
			n = idx + 1;
		p = q;
		skip_ws(&p);
		if (*p == ',') {
			p++;
			skip_ws(&p);
		}
	}
	for (i = 0; i < m->nparams; i++)
		if (!vals[i])
			vals[i] = xstrdup(m->defaults[i] ? m->defaults[i] : "");
	if (++macro_depth > 200)
		die("macro `%s' nested too deeply", m->name);
	text = subst_text(m->body, m->params, vals, m->nparams, macro_counter++);
	push_input(text, strlen(text), cur_file, 1);
	in_top->line = 0;
	macro_depth--;
	(void)macro_depth;
}

static void do_rept(const char *p, int kind)
{
	char *body;
	char name[128];
	char *out;
	size_t len;
	size_t cap;
	s64 count;
	s64 i;
	char *vals[256];
	int nv;
	char *names[1];
	char *v1[1];
	char *one;

	if (kind == 0) {
		count = parse_const_expr(&p);
		body = collect_block(".endr");
		if (count < 0)
			count = 0;
		cap = 256;
		out = xalloc(cap);
		len = 0;
		for (i = 0; i < count; i++) {
			size_t bl = strlen(body);

			if (len + bl + 2 >= cap) {
				cap = (len + bl) * 2 + 16;
				out = xrealloc(out, cap);
			}
			memcpy(out + len, body, bl);
			len += bl;
		}
		out[len] = 0;
		free(body);
		push_input(out, len, cur_file, 1);
		return;
	}
	skip_ws(&p);
	if (!parse_ident(&p, name, sizeof(name))) {
		err("expected a symbol name");
		free(collect_block(".endr"));
		return;
	}
	skip_ws(&p);
	if (*p == ',')
		p++;
	nv = 0;
	if (kind == 1) {
		while (nv < 256) {
			const char *q;

			skip_ws(&p);
			if (!*p)
				break;
			q = p;
			while (*q && *q != ',')
				q++;
			one = xstrndup(p, (size_t)(q - p));
			vals[nv++] = xstrdup(trim(one));
			free(one);
			p = q;
			if (*p == ',')
				p++;
		}
	} else {
		skip_ws(&p);
		while (*p && nv < 256) {
			vals[nv] = xalloc(2);
			vals[nv][0] = *p++;
			nv++;
		}
	}
	body = collect_block(".endr");
	cap = 256;
	out = xalloc(cap);
	len = 0;
	names[0] = name;
	for (i = 0; i < nv; i++) {
		char *t;
		size_t bl;

		v1[0] = vals[i];
		t = subst_text(body, names, v1, 1, macro_counter++);
		bl = strlen(t);
		if (len + bl + 2 >= cap) {
			cap = (len + bl) * 2 + 16;
			out = xrealloc(out, cap);
		}
		memcpy(out + len, t, bl);
		len += bl;
		free(t);
	}
	out[len] = 0;
	free(body);
	push_input(out, len, cur_file, 1);
}

/* ---- conditionals ---- */

static int cur_active(void)
{
	return ncond == 0 || cstack[ncond - 1].active;
}

static void cond_push(int v)
{
	if (ncond >= 64)
		die("conditionals nested too deeply");
	cstack[ncond].parent = cur_active();
	cstack[ncond].active = cstack[ncond].parent && v;
	cstack[ncond].taken = v;
	ncond++;
}

static int is_cond_directive(const char *w)
{
	return word_eq(w, ".if") || word_eq(w, ".ifdef") || word_eq(w, ".ifndef") ||
	       word_eq(w, ".ifc") || word_eq(w, ".ifnc") || word_eq(w, ".ifeq") ||
	       word_eq(w, ".ifne") || word_eq(w, ".ifgt") || word_eq(w, ".ifge") ||
	       word_eq(w, ".iflt") || word_eq(w, ".ifle") || word_eq(w, ".ifb") ||
	       word_eq(w, ".ifnb") || word_eq(w, ".ifeqs") || word_eq(w, ".ifnes");
}

static int eval_cond(const char *w, const char *p)
{
	s64 v;
	char a[256];
	char b[256];
	const char *q;
	char name[256];
	size_t k;
	struct sym *s;

	if (word_eq(w, ".ifdef") || word_eq(w, ".ifndef")) {
		skip_ws(&p);
		parse_ident(&p, name, sizeof(name));
		s = sym_lookup(name);
		v = s && s->kind != SY_UNDEF;
		if (!v && s && (s->bind != STB_LOCAL))
			v = 0;
		return word_eq(w, ".ifdef") ? (int)v : !v;
	}
	if (word_eq(w, ".ifb") || word_eq(w, ".ifnb")) {
		skip_ws(&p);
		v = *p == 0;
		return word_eq(w, ".ifb") ? (int)v : !v;
	}
	if (word_eq(w, ".ifc") || word_eq(w, ".ifnc") || word_eq(w, ".ifeqs") ||
	    word_eq(w, ".ifnes")) {
		skip_ws(&p);
		q = p;
		while (*q && *q != ',')
			q++;
		k = (size_t)(q - p);
		if (k >= sizeof(a))
			k = sizeof(a) - 1;
		memcpy(a, p, k);
		a[k] = 0;
		p = *q ? q + 1 : q;
		skip_ws(&p);
		strncpy(b, p, sizeof(b) - 1);
		b[sizeof(b) - 1] = 0;
		{
			char *ta = trim(a);
			char *tb = trim(b);

			if (*ta == '"' && ta[strlen(ta) - 1] == '"' && strlen(ta) > 1) {
				ta[strlen(ta) - 1] = 0;
				ta++;
			}
			if (*tb == '"' && tb[strlen(tb) - 1] == '"' && strlen(tb) > 1) {
				tb[strlen(tb) - 1] = 0;
				tb++;
			}
			v = strcmp(ta, tb) == 0;
		}
		return (word_eq(w, ".ifc") || word_eq(w, ".ifeqs")) ? (int)v : !v;
	}
	v = parse_const_expr(&p);
	if (word_eq(w, ".if") || word_eq(w, ".ifne")) return v != 0;
	if (word_eq(w, ".ifeq")) return v == 0;
	if (word_eq(w, ".ifgt")) return v > 0;
	if (word_eq(w, ".ifge")) return v >= 0;
	if (word_eq(w, ".iflt")) return v < 0;
	return v <= 0;
}

/* ---- directives ---- */

static void emit_data(int size, const char *p)
{
	struct node *e;
	s64 v;
	struct fixup *x;

	skip_ws(&p);
	if (!*p)
		return;
	for (;;) {
		skip_ws(&p);
		e = parse_expr(&p);
		if (node_const(e, &v)) {
			emit_int(size, (u64)v);
		} else {
			x = add_fixup(size, 0, 0, e, 0);
			x->sign = 3;
			emit_int(size, 0);
		}
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		break;
	}
	if (*p)
		err("junk at end of directive: `%s'", p);
}

static void emit_float(int size, const char *p)
{
	char *end;
	double d;
	float f;
	unsigned char b[8];

	for (;;) {
		skip_ws(&p);
		if (!*p)
			return;
		if (p[0] == '0' && (p[1] == 'f' || p[1] == 'd' || p[1] == 'e') && p[2] != 'x')
			p += 2;
		d = strtod(p, &end);
		if (end == p) {
			err("bad floating point constant");
			return;
		}
		p = end;
		if (size == 4) {
			f = (float)d;
			memcpy(b, &f, 4);
			emit_bytes(b, 4);
		} else {
			memcpy(b, &d, 8);
			emit_bytes(b, 8);
		}
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		return;
	}
}

static void do_ascii(const char *p, int zero)
{
	char *s;
	size_t n;

	for (;;) {
		skip_ws(&p);
		if (!*p)
			break;
		if (!parse_string(&p, NULL, &s, &n))
			return;
		emit_bytes(s, n);
		if (zero)
			emit_byte(0);
		free(s);
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		break;
	}
}

static void do_fill_bytes(s64 count, int size, u64 val)
{
	struct frag *f;

	if (count <= 0)
		return;
	f = frag_new(F_FILL);
	f->fillcount = (u64)count;
	f->fillsize = size;
	f->fillval = val;
}

static void do_align(const char *p, int is_p2, int fillsize)
{
	s64 a;
	s64 fill;
	s64 maxs;
	int have_fill;
	struct frag *f;
	int i;

	skip_ws(&p);
	a = parse_const_expr(&p);
	fill = 0;
	maxs = 0;
	have_fill = 0;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		skip_ws(&p);
		if (*p != ',' && *p) {
			fill = parse_const_expr(&p);
			have_fill = 1;
		}
		skip_ws(&p);
		if (*p == ',') {
			p++;
			maxs = parse_const_expr(&p);
		}
	}
	if (is_p2) {
		if (a < 0 || a > 30) {
			err("bad alignment power %ld", (long)a);
			return;
		}
		a = (s64)1 << a;
	}
	if (a <= 1)
		return;
	if (a & (a - 1)) {
		err("alignment must be a power of two");
		return;
	}
	f = frag_new(F_ALIGN);
	f->align = (u64)a;
	f->maxskip = (u64)maxs;
	f->fillset = have_fill;
	f->fillbyte = (int)(fill & 0xff);
	f->fillsize = fillsize;
	if ((u64)a > cur_sec->align)
		cur_sec->align = (u64)a;
	(void)i;
}

static void apply_flag_chars(struct section *s, const char *fl, int *grp, int *mrg, int *lnk)
{
	const char *c;

	s->flags = 0;
	for (c = fl; *c; c++) {
		switch (*c) {
		case 'a': s->flags |= SHF_ALLOC; break;
		case 'w': s->flags |= SHF_WRITE; break;
		case 'x': s->flags |= SHF_EXECINSTR; break;
		case 'M': s->flags |= SHF_MERGE; *mrg = 1; break;
		case 'S': s->flags |= SHF_STRINGS; break;
		case 'G': s->flags |= SHF_GROUP; *grp = 1; break;
		case 'T': s->flags |= SHF_TLS; break;
		case 'R': s->flags |= SHF_GNU_RETAIN; break;
		case 'e': s->flags |= SHF_EXCLUDE; break;
		case 'o': s->flags |= SHF_LINK_ORDER; *lnk = 1; break;
		case '?': break;
		default:
			if (isdigit((unsigned char)*c)) {
				s->flags |= strtoul(c, NULL, 0);
				while (isdigit((unsigned char)c[1]))
					c++;
			} else {
				err("unknown section flag `%c'", *c);
			}
		}
	}
	s->is_code = (s->flags & SHF_EXECINSTR) != 0;
}

static void do_section(const char *p)
{
	char name[256];
	struct section *s;
	int created;
	u32 type;
	u64 flags;
	char *fl;
	size_t n;
	int grp;
	int mrg;
	int lnk;
	char tname[64];
	int has_flags;
	int same_grp;

	skip_ws(&p);
	{
		size_t k = 0;

		if (*p == '"') {
			if (!parse_ident(&p, name, sizeof(name))) {
				err("missing section name");
				return;
			}
		} else {
			while (*p && *p != ',' && *p != ' ' && *p != '\t' && k < sizeof(name) - 1)
				name[k++] = *p++;
			name[k] = 0;
			if (!k) {
				err("missing section name");
				return;
			}
		}
	}
	sec_defaults(name, &type, &flags);
	grp = mrg = lnk = 0;
	has_flags = 0;
	same_grp = 0;
	fl = NULL;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		skip_ws(&p);
		if (*p == '"') {
			if (!parse_string(&p, NULL, &fl, &n))
				return;
			fl[n] = 0;
			has_flags = 1;
			if (strchr(fl, '?'))
				same_grp = 1;
		}
	}
	if (has_flags) {
		struct section tmp;

		memset(&tmp, 0, sizeof(tmp));
		apply_flag_chars(&tmp, fl, &grp, &mrg, &lnk);
		flags = tmp.flags;
	}
	skip_ws(&p);
	if (*p == ',') {
		p++;
		skip_ws(&p);
		if (*p == '@' || *p == '%') {
			p++;
			parse_ident(&p, tname, sizeof(tname));
			if (word_eq(tname, "progbits")) type = SHT_PROGBITS;
			else if (word_eq(tname, "nobits")) type = SHT_NOBITS;
			else if (word_eq(tname, "note")) type = SHT_NOTE;
			else if (word_eq(tname, "init_array")) type = SHT_INIT_ARRAY;
			else if (word_eq(tname, "fini_array")) type = SHT_FINI_ARRAY;
			else if (word_eq(tname, "preinit_array")) type = SHT_PREINIT_ARRAY;
			else if (word_eq(tname, "unwind")) type = SHT_X86_64_UNWIND;
			else err("unknown section type `%s'", tname);
		}
	}
	s = sec_get(name, type, flags, &created);
	if (created) {
		s->type = type;
		s->flags = flags;
		s->is_code = (flags & SHF_EXECINSTR) != 0;
		if (type == SHT_INIT_ARRAY || type == SHT_FINI_ARRAY || type == SHT_PREINIT_ARRAY)
			s->entsize = (u64)(mode == 64 ? 8 : 4);
	}
	skip_ws(&p);
	if (mrg && *p == ',') {
		p++;
		s->entsize = (u64)parse_const_expr(&p);
		skip_ws(&p);
	}
	if (grp && *p == ',') {
		char gname[256];

		p++;
		skip_ws(&p);
		parse_ident(&p, gname, sizeof(gname));
		if (created) {
			s->group = xstrdup(gname);
			s->groupsym = sym_get(gname);

		}
		skip_ws(&p);
		if (*p == ',') {
			char w[32];

			p++;
			skip_ws(&p);
			parse_ident(&p, w, sizeof(w));
			if (word_eq(w, "comdat"))
				s->comdat = 1;
		}
		skip_ws(&p);
	}
	if (lnk && *p == ',') {
		char ln[256];

		p++;
		skip_ws(&p);
		parse_ident(&p, ln, sizeof(ln));
		s->linkname = xstrdup(ln);
		skip_ws(&p);
	}
	if (*p == ',') {
		char w[32];

		p++;
		skip_ws(&p);
		parse_ident(&p, w, sizeof(w));
		if (word_eq(w, "unique")) {
			skip_ws(&p);
			if (*p == ',') {
				p++;
				parse_const_expr(&p);
			}
		}
	}
	(void)same_grp;
	prev_sec = cur_sec;
	sec_switch(s);
	free(fl);
}

static void std_section(const char *name)
{
	u32 type;
	u64 flags;
	struct section *s;

	sec_defaults(name, &type, &flags);
	s = sec_get(name, type, flags, NULL);
	prev_sec = cur_sec;
	sec_switch(s);
}

static void sym_list(const char *p, void (*fn)(struct sym *))
{
	char name[256];
	struct sym *s;

	for (;;) {
		skip_ws(&p);
		if (!parse_ident(&p, name, sizeof(name)))
			break;
		s = sym_get(name);
		fn(s);
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		break;
	}
}

static void f_globl(struct sym *s) { s->bind = STB_GLOBAL; }
static void f_local(struct sym *s) { s->bind = STB_LOCAL; s->declared_local = 1; }
static void f_weak(struct sym *s) { s->bind = STB_WEAK; }
static void f_hidden(struct sym *s) { s->vis = STV_HIDDEN; }
static void f_internal(struct sym *s) { s->vis = STV_INTERNAL; }
static void f_protected(struct sym *s) { s->vis = STV_PROTECTED; }

static void do_type(const char *p)
{
	char name[256];
	char t[64];
	struct sym *s;
	const char *q;

	skip_ws(&p);
	parse_ident(&p, name, sizeof(name));
	s = sym_get(name);
	skip_ws(&p);
	if (*p == ',') {
		p++;
		skip_ws(&p);
	}
	if (*p == '@' || *p == '%')
		p++;
	if (*p == '"') {
		q = p + 1;
		if (*q == '@' || *q == '%')
			q++;
		p = q;
	}
	parse_ident(&p, t, sizeof(t));
	if (word_eq(t, "function") || word_eq(t, "STT_FUNC")) s->type = STT_FUNC;
	else if (word_eq(t, "object") || word_eq(t, "STT_OBJECT")) s->type = STT_OBJECT;
	else if (word_eq(t, "tls_object") || word_eq(t, "STT_TLS")) s->type = STT_TLS;
	else if (word_eq(t, "common")) s->type = STT_COMMON;
	else if (word_eq(t, "gnu_indirect_function") || word_eq(t, "STT_GNU_IFUNC")) s->type = STT_GNU_IFUNC;
	else if (word_eq(t, "notype")) s->type = STT_NOTYPE;
	else warn("unknown symbol type `%s'", t);
}

static void do_size(const char *p)
{
	char name[256];
	struct sym *s;

	skip_ws(&p);
	parse_ident(&p, name, sizeof(name));
	s = sym_get(name);
	skip_ws(&p);
	if (*p != ',') {
		err("missing size expression");
		return;
	}
	p++;
	s->sizeexpr = parse_expr(&p);
}

static void alloc_local_common(struct sym *s, u64 size, u64 align)
{
	struct section *save;
	struct section *bss;
	struct frag *f;

	save = cur_sec;
	bss = sec_get(".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, NULL);
	sec_switch(bss);
	if (align > 1) {
		f = frag_new(F_ALIGN);
		f->align = align;
		if (align > bss->align)
			bss->align = align;
	}
	sym_define_label(s);
	if (!s->type)
		s->type = STT_OBJECT;
	s->size = size;
	do_fill_bytes((s64)size, 1, 0);
	sec_switch(save);
}

static void do_comm(const char *p, int local)
{
	char name[256];
	struct sym *s;
	s64 size;
	s64 align;

	skip_ws(&p);
	parse_ident(&p, name, sizeof(name));
	s = sym_get(name);
	skip_ws(&p);
	if (*p != ',') {
		err("missing size in .comm");
		return;
	}
	p++;
	size = parse_const_expr(&p);
	align = 0;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		align = parse_const_expr(&p);
	}
	if (local || s->declared_local) {
		alloc_local_common(s, (u64)size, (u64)(align ? align : 1));
		return;
	}
	if (s->kind != SY_UNDEF && s->kind != SY_COMMON) {
		err("symbol `%s' is already defined", name);
		return;
	}
	s->kind = SY_COMMON;
	s->size = (u64)size;
	s->calign = (u64)(align ? align : 1);
	s->bind = s->bind == STB_WEAK ? STB_WEAK : STB_GLOBAL;
	s->type = STT_OBJECT;
}

static void do_set(const char *p, int equiv)
{
	char name[256];
	struct sym *s;
	struct node *e;
	s64 v;

	skip_ws(&p);
	if (!parse_ident(&p, name, sizeof(name))) {
		err("missing symbol name");
		return;
	}
	skip_ws(&p);
	if (*p == ',')
		p++;
	e = parse_expr(&p);
	s = sym_get(name);
	if (equiv && s->kind != SY_UNDEF) {
		err("symbol `%s' is already defined", name);
		return;
	}
	if (s->kind == SY_LABEL || s->kind == SY_COMMON) {
		err("symbol `%s' is already defined as a label", name);
		return;
	}
	if (node_const(e, &v)) {
		s->kind = SY_ABS;
		s->value = v;
		s->redef = 1;
	} else {
		struct val vv;

		if (e->op == N_SYM && e->s == s) {
			err("symbol `%s' is defined in terms of itself", name);
			return;
		}
		(void)vv;
		s->kind = SY_EQU;
		s->expr = e;
		s->redef = 1;
	}
}

static void do_include(const char *p, int binary)
{
	char *name;
	size_t n;
	char *path;
	unsigned char *data;
	size_t len;
	int i;
	s64 skip;
	s64 count;

	skip_ws(&p);
	if (!parse_string(&p, NULL, &name, &n))
		return;
	name[n] = 0;
	data = NULL;
	path = xstrdup(name);
	data = read_file(path, &len);
	for (i = 0; !data && i < nincdirs; i++) {
		free(path);
		path = xasprintf("%s/%s", incdirs[i], name);
		data = read_file(path, &len);
	}
	if (!data) {
		err("cannot open `%s'", name);
		return;
	}
	if (!binary) {
		push_input((char *)data, len, path, 1);
		return;
	}
	skip = 0;
	count = (s64)len;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		skip = parse_const_expr(&p);
		skip_ws(&p);
		if (*p == ',') {
			p++;
			count = parse_const_expr(&p);
		}
	}
	if (skip > (s64)len)
		skip = (s64)len;
	if (count > (s64)len - skip)
		count = (s64)len - skip;
	emit_bytes(data + skip, (size_t)count);
	free(data);
}

static void do_uleb(const char *p, int sgn)
{
	s64 v;
	u64 u;
	int more;
	unsigned char b;

	for (;;) {
		skip_ws(&p);
		v = parse_const_expr(&p);
		u = (u64)v;
		do {
			b = (unsigned char)(u & 0x7f);
			if (sgn) {
				u = (u64)((s64)u >> 7);
				more = !((u == 0 && !(b & 0x40)) || (u == (u64)-1 && (b & 0x40)));
			} else {
				u >>= 7;
				more = u != 0;
			}
			if (more)
				b |= 0x80;
			emit_byte(b);
		} while (more);
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		break;
	}
}

static void do_ident(const char *p)
{
	struct section *save;
	struct section *c;
	char *s;
	size_t n;

	save = cur_sec;
	c = sec_get(".comment", SHT_PROGBITS, SHF_MERGE | SHF_STRINGS, NULL);
	c->entsize = 1;
	sec_switch(c);
	if (!c->first)
		emit_byte(0);
	if (parse_string(&p, NULL, &s, &n)) {
		emit_bytes(s, n);
		emit_byte(0);
		free(s);
	}
	sec_switch(save);
}

static void do_file(const char *p)
{
	char *s;
	size_t n;

	skip_ws(&p);
	if (isdigit((unsigned char)*p)) {
		return;
	}
	if (*p == '"' && parse_string(&p, NULL, &s, &n)) {
		s[n] = 0;
		file_sym_name = s;
	}
}

static void do_org(const char *p)
{
	s64 v;
	struct frag *f;

	v = parse_const_expr(&p);
	f = frag_new(F_ORG);
	f->orgoff = (u64)v;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		f->fillbyte = (int)(parse_const_expr(&p) & 0xff);
	}
}

static void do_fill(const char *p)
{
	s64 rep;
	s64 size;
	s64 val;

	skip_ws(&p);
	rep = parse_const_expr(&p);
	size = 1;
	val = 0;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		size = parse_const_expr(&p);
		skip_ws(&p);
		if (*p == ',') {
			p++;
			val = parse_const_expr(&p);
		}
	}
	if (size < 0 || size > 8) {
		err("bad .fill size");
		return;
	}
	if (size == 0)
		return;
	do_fill_bytes(rep, (int)size, (u64)val);
}

static void do_skip(const char *p)
{
	s64 n;
	s64 v;

	skip_ws(&p);
	n = parse_const_expr(&p);
	v = 0;
	skip_ws(&p);
	if (*p == ',') {
		p++;
		v = parse_const_expr(&p);
	}
	if (n < 0) {
		err("negative size");
		return;
	}
	do_fill_bytes(n, 1, (u64)v);
}

static void do_directive(char *w, const char *p)
{
	skip_ws(&p);
	if (cfi_is_directive(w)) {
		cfi_directive(w, &p);
		return;
	}
	if (word_eq(w, ".text")) { std_section(".text"); return; }
	if (word_eq(w, ".data")) { std_section(".data"); return; }
	if (word_eq(w, ".bss")) { std_section(".bss"); return; }
	if (word_eq(w, ".section") || word_eq(w, ".pushsection")) {
		if (word_eq(w, ".pushsection")) {
			if (nsstack >= 32)
				die("section stack overflow");
			sstack[nsstack].cur = cur_sec;
			sstack[nsstack].prev = prev_sec;
			nsstack++;
		}
		do_section(p);
		return;
	}
	if (word_eq(w, ".popsection")) {
		if (nsstack == 0) {
			err(".popsection without .pushsection");
			return;
		}
		nsstack--;
		sec_switch(sstack[nsstack].cur);
		prev_sec = sstack[nsstack].prev;
		return;
	}
	if (word_eq(w, ".previous")) {
		struct section *t;

		if (prev_sec) {
			t = cur_sec;
			sec_switch(prev_sec);
			prev_sec = t;
		}
		return;
	}
	if (word_eq(w, ".subsection")) { return; }
	if (word_eq(w, ".globl") || word_eq(w, ".global")) { sym_list(p, f_globl); return; }
	if (word_eq(w, ".local")) { sym_list(p, f_local); return; }
	if (word_eq(w, ".weak")) { sym_list(p, f_weak); return; }
	if (word_eq(w, ".hidden")) { sym_list(p, f_hidden); return; }
	if (word_eq(w, ".internal")) { sym_list(p, f_internal); return; }
	if (word_eq(w, ".protected")) { sym_list(p, f_protected); return; }
	if (word_eq(w, ".type")) { do_type(p); return; }
	if (word_eq(w, ".size")) { do_size(p); return; }
	if (word_eq(w, ".comm")) { do_comm(p, 0); return; }
	if (word_eq(w, ".lcomm")) { do_comm(p, 1); return; }
	if (word_eq(w, ".equ") || word_eq(w, ".set")) { do_set(p, 0); return; }
	if (word_eq(w, ".equiv") || word_eq(w, ".eqv")) { do_set(p, 1); return; }
	if (word_eq(w, ".byte")) { emit_data(1, p); return; }
	if (word_eq(w, ".short") || word_eq(w, ".word") || word_eq(w, ".value") ||
	    word_eq(w, ".2byte") || word_eq(w, ".hword")) { emit_data(2, p); return; }
	if (word_eq(w, ".long") || word_eq(w, ".int") || word_eq(w, ".4byte")) { emit_data(4, p); return; }
	if (word_eq(w, ".quad") || word_eq(w, ".8byte")) { emit_data(8, p); return; }
	if (word_eq(w, ".octa")) {
		s64 v = parse_const_expr(&p);

		emit_int(8, (u64)v);
		emit_int(8, v < 0 ? (u64)-1 : 0);
		return;
	}
	if (word_eq(w, ".float") || word_eq(w, ".single")) { emit_float(4, p); return; }
	if (word_eq(w, ".double")) { emit_float(8, p); return; }
	if (word_eq(w, ".ascii")) { do_ascii(p, 0); return; }
	if (word_eq(w, ".asciz") || word_eq(w, ".string")) { do_ascii(p, 1); return; }
	if (word_eq(w, ".zero")) {
		s64 n = parse_const_expr(&p);

		do_fill_bytes(n, 1, 0);
		return;
	}
	if (word_eq(w, ".skip") || word_eq(w, ".space")) { do_skip(p); return; }
	if (word_eq(w, ".fill")) { do_fill(p); return; }
	if (word_eq(w, ".org")) { do_org(p); return; }
	if (word_eq(w, ".align") || word_eq(w, ".balign")) { do_align(p, 0, 1); return; }
	if (word_eq(w, ".balignw")) { do_align(p, 0, 2); return; }
	if (word_eq(w, ".balignl")) { do_align(p, 0, 4); return; }
	if (word_eq(w, ".p2align")) { do_align(p, 1, 1); return; }
	if (word_eq(w, ".p2alignw")) { do_align(p, 1, 2); return; }
	if (word_eq(w, ".p2alignl")) { do_align(p, 1, 4); return; }
	if (word_eq(w, ".uleb128")) { do_uleb(p, 0); return; }
	if (word_eq(w, ".sleb128")) { do_uleb(p, 1); return; }
	if (word_eq(w, ".file")) { do_file(p); return; }
	if (word_eq(w, ".ident")) { do_ident(p); return; }
	if (word_eq(w, ".include")) { do_include(p, 0); return; }
	if (word_eq(w, ".incbin")) { do_include(p, 1); return; }
	if (word_eq(w, ".macro")) { define_macro(p); return; }
	if (word_eq(w, ".endm") || word_eq(w, ".endmacro")) { err("unexpected .endm"); return; }
	if (word_eq(w, ".endr")) { err("unexpected .endr"); return; }
	if (word_eq(w, ".exitm")) {
		/* drop the rest of the current macro expansion */
		if (in_top && in_top->own)
			in_top->pos = in_top->len;
		return;
	}
	if (word_eq(w, ".purgem")) {
		char n[128];
		struct macro **pm;

		skip_ws(&p);
		parse_ident(&p, n, sizeof(n));
		for (pm = &macros; *pm; pm = &(*pm)->next)
			if (strcmp((*pm)->name, n) == 0) {
				*pm = (*pm)->next;
				break;
			}
		return;
	}
	if (word_eq(w, ".rept") || word_eq(w, ".rep")) { do_rept(p, 0); return; }
	if (word_eq(w, ".irp")) { do_rept(p, 1); return; }
	if (word_eq(w, ".irpc")) { do_rept(p, 2); return; }
	if (word_eq(w, ".intel_syntax")) {
		char a[32];

		intel_syntax = 1;
		noprefix = 0;
		if (parse_ident(&p, a, sizeof(a)) && word_eq(a, "noprefix"))
			noprefix = 1;
		return;
	}
	if (word_eq(w, ".att_syntax")) { intel_syntax = 0; return; }
	if (word_eq(w, ".code64")) { if (mode != 64) err(".code64 in a 32-bit object"); return; }
	if (word_eq(w, ".code32")) { if (mode != 32) err(".code32 in a 64-bit object"); return; }
	if (word_eq(w, ".code16")) { err("16-bit code is not supported"); return; }
	if (word_eq(w, ".error")) {
		char *s;
		size_t n;

		if (parse_string(&p, NULL, &s, &n))
			err("%.*s", (int)n, s);
		else
			err(".error directive invoked");
		return;
	}
	if (word_eq(w, ".err")) { err(".err encountered"); return; }
	if (word_eq(w, ".warning")) {
		char *s;
		size_t n;

		if (parse_string(&p, NULL, &s, &n))
			warn("%.*s", (int)n, s);
		return;
	}
	if (word_eq(w, ".print")) {
		char *s;
		size_t n;

		if (parse_string(&p, NULL, &s, &n))
			fprintf(stderr, "%.*s\n", (int)n, s);
		return;
	}
	if (word_eq(w, ".end")) { end_seen = 1; return; }
	if (word_eq(w, ".abort")) { die(".abort detected"); return; }
	if (word_eq(w, ".loc") || word_eq(w, ".loc_mark_labels") || word_eq(w, ".arch") ||
	    word_eq(w, ".machine") || word_eq(w, ".attribute") || word_eq(w, ".version") ||
	    word_eq(w, ".weakref") || word_eq(w, ".symver") || word_eq(w, ".ltorg") ||
	    word_eq(w, ".list") || word_eq(w, ".nolist") || word_eq(w, ".eject") ||
	    word_eq(w, ".title") || word_eq(w, ".sbttl") || word_eq(w, ".psize") ||
	    word_eq(w, ".altmacro") || word_eq(w, ".noaltmacro") || word_eq(w, ".def") ||
	    word_eq(w, ".endef") || word_eq(w, ".ln") || word_eq(w, ".stabs") ||
	    word_eq(w, ".stabn") || word_eq(w, ".stabd") || word_eq(w, ".line") ||
	    word_eq(w, ".extern") || word_eq(w, ".linkonce") || word_eq(w, ".dc.a") ||
	    word_eq(w, ".mri") || word_eq(w, ".text_") || word_eq(w, ".data_"))
		return;
	err("unknown directive `%s'", w);
}

/* ---- statements ---- */

static void define_label_name(const char *name)
{
	struct sym *s;

	s = sym_get(name);
	sym_define_label(s);
}

static int try_assignment(const char *stmt)
{
	const char *p;
	char name[256];
	const char *q;

	p = stmt;
	if (!parse_ident(&p, name, sizeof(name)))
		return 0;
	q = p;
	skip_ws(&q);
	if (*q != '=' || q[1] == '=')
		return 0;
	q++;
	{
		char *tmp = xasprintf("%s,%s", name, q);

		do_set(tmp, 0);
		free(tmp);
	}
	return 1;
}

static void do_instruction(const char *p)
{
	char w[64];
	struct prefixes pfx;
	struct operand ops[MAXOPS];
	int n;
	int any;

	memset(&pfx, 0, sizeof(pfx));
	pfx.seg = -1;
	any = 0;
	for (;;) {
		skip_ws(&p);
		if (!*p) {
			break;
		}
		if (!parse_ident(&p, w, sizeof(w))) {
			err("bad instruction near `%.20s'", p);
			return;
		}
		any = 1;
		{
			size_t i;

			for (i = 0; w[i]; i++)
				w[i] = (char)tolower((unsigned char)w[i]);
		}
		if (is_prefix_word(w)) {
			const char *q = p;

			skip_ws(&q);
			if (*q == ':' || (*q == 0 && w[1] == 's' && w[2] == 0 && w[0] != 'l'))
				{ /* segment prefix as an operand-less word */ }
			if (!strcmp(w, "lock")) pfx.lock = 1;
			else if (!strcmp(w, "rep") || !strcmp(w, "repe") || !strcmp(w, "repz")) pfx.rep = 1;
			else if (!strcmp(w, "repne") || !strcmp(w, "repnz")) pfx.repne = 1;
			else if (!strcmp(w, "data16")) pfx.data16 = 1;
			else if (!strcmp(w, "addr32")) pfx.addr32 = 1;
			else if (!strcmp(w, "notrack")) pfx.notrack = 1;
			else if (!strcmp(w, "bnd")) pfx.bnd = 1;
			else if (!strcmp(w, "xacquire")) pfx.xacq = 1;
			else if (!strcmp(w, "xrelease")) pfx.xrel = 1;
			else if (!strcmp(w, "es")) pfx.seg = 0;
			else if (!strcmp(w, "cs")) pfx.seg = 1;
			else if (!strcmp(w, "ss")) pfx.seg = 2;
			else if (!strcmp(w, "ds")) pfx.seg = 3;
			else if (!strcmp(w, "fs")) pfx.seg = 4;
			else if (!strcmp(w, "gs")) pfx.seg = 5;
			if (at_stmt_end(p)) {
				/* a lone prefix is emitted as a byte */
				if (pfx.lock) emit_byte(0xf0);
				else if (pfx.rep) emit_byte(0xf3);
				else if (pfx.repne) emit_byte(0xf2);
				else if (pfx.data16) emit_byte(0x66);
				else if (pfx.addr32) emit_byte(0x67);
				else if (pfx.notrack) emit_byte(0x3e);
				else if (pfx.seg >= 0) {
					static const unsigned char sp[6] = { 0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65 };

					emit_byte(sp[pfx.seg]);
				}
				return;
			}
			continue;
		}
		break;
	}
	if (!any)
		return;
	if (!cur_sec) {
		std_section(".text");
	}
	n = parse_operands(&p, ops, MAXOPS);
	if (n < 0)
		return;
	skip_ws(&p);
	if (*p) {
		err("junk `%.20s' after expression", p);
		return;
	}
	insn_assemble(w, ops, n, &pfx);
}

static void process_statement(char *stmt)
{
	const char *p;
	char name[256];
	char w[128];
	struct macro *m;
	const char *q;

	p = stmt;
	/* labels */
	for (;;) {
		skip_ws(&p);
		if (isdigit((unsigned char)*p)) {
			const char *d;
			long n;

			d = p;
			n = 0;
			while (isdigit((unsigned char)*d))
				n = n * 10 + (*d++ - '0');
			q = d;
			skip_ws(&q);
			if (*q == ':' && q[1] != ':') {
				if (cur_active()) {
					if (!cur_sec)
						std_section(".text");
					loclabel_define(n);
				}
				p = q + 1;
				continue;
			}
			break;
		}
		if (*p == '"' || is_ident_start((unsigned char)*p)) {
			const char *s2;

			s2 = p;
			if (!parse_ident(&s2, name, sizeof(name)))
				break;
			q = s2;
			skip_ws(&q);
			if (*q == ':' && q[1] != ':') {
				if (cur_active()) {
					if (!cur_sec)
						std_section(".text");
					define_label_name(name);
				}
				p = q + 1;
				continue;
			}
		}
		break;
	}
	skip_ws(&p);
	if (!*p)
		return;
	/* conditionals are processed even when skipping */
	if (*p == '.') {
		const char *s3;

		s3 = p;
		parse_ident(&s3, w, sizeof(w));
		if (is_cond_directive(w)) {
			if (!cur_active())
				cond_push(0);
			else
				cond_push(eval_cond(w, s3));
			return;
		}
		if (word_eq(w, ".else")) {
			if (!ncond) { err(".else without .if"); return; }
			cstack[ncond - 1].active = cstack[ncond - 1].parent && !cstack[ncond - 1].taken;
			cstack[ncond - 1].taken = 1;
			return;
		}
		if (word_eq(w, ".elseif")) {
			if (!ncond) { err(".elseif without .if"); return; }
			if (cstack[ncond - 1].taken || !cstack[ncond - 1].parent) {
				cstack[ncond - 1].active = 0;
			} else {
				int v;

				v = eval_cond(".if", s3);
				cstack[ncond - 1].active = v;
				cstack[ncond - 1].taken = v;
			}
			return;
		}
		if (word_eq(w, ".endif")) {
			if (!ncond) { err(".endif without .if"); return; }
			ncond--;
			return;
		}
		if (!cur_active()) {
			if (word_eq(w, ".macro")) free(collect_block(".endm"));
			else if (word_eq(w, ".rept") || word_eq(w, ".irp") || word_eq(w, ".irpc"))
				free(collect_block(".endr"));
			return;
		}
		do_directive(w, s3);
		return;
	}
	if (!cur_active())
		return;
	if (try_assignment(p))
		return;
	{
		const char *s4;

		s4 = p;
		if (parse_ident(&s4, w, sizeof(w))) {
			m = macro_find(w);
			if (m) {
				expand_macro(m, s4);
				return;
			}
		}
	}
	do_instruction(p);
}

static void process_line(char *l)
{
	char *s;
	char *semi;
	char *start;
	int q;

	strip_comments(l);
	s = l;
	start = s;
	q = 0;
	for (; *s; s++) {
		if (q) {
			if (*s == '\\' && s[1])
				s++;
			else if (*s == q)
				q = 0;
			continue;
		}
		if (*s == '"')
			q = '"';
		else if (*s == ';') {
			*s = 0;
			semi = start;
			process_statement(semi);
			start = s + 1;
		}
	}
	process_statement(start);
}

void asm_string_init(void)
{
}

static void run_input(void)
{
	char *l;

	while (!end_seen && (l = next_line()) != NULL) {
		process_line(l);
		free(l);
	}
}

void asm_file(const char *path)
{
	unsigned char *data;
	size_t len;

	if (strcmp(path, "-") == 0) {
		size_t cap;
		size_t n;
		int c;

		cap = 4096;
		data = xalloc(cap + 1);
		n = 0;
		while ((c = getchar()) != EOF) {
			if (n + 1 >= cap) {
				cap *= 2;
				data = xrealloc(data, cap + 1);
			}
			data[n++] = (unsigned char)c;
		}
		len = n;
		path = "<stdin>";
	} else {
		data = read_file(path, &len);
		if (!data)
			die("cannot open `%s'", path);
	}
	if (!file_sym_name)
		file_sym_name = NULL;
	push_input((char *)data, len, xstrdup(path), 1);
	run_input();
}

const char *asm_source_name(void)
{
	return file_sym_name;
}

void asm_finish(void)
{
	if (ncond)
		err("missing .endif");
	if (!sec_find(".text"))
		sec_get(".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, NULL);
	if (!sec_find(".data"))
		sec_get(".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, NULL);
	if (!sec_find(".bss"))
		sec_get(".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, NULL);
}
