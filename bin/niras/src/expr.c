#include "as.h"

int is_ident_start(int c)
{
	return isalpha(c) || c == '_' || c == '.';
}

int is_ident_char(int c)
{
	return isalnum(c) || c == '_' || c == '.' || c == '$';
}

void skip_ws(const char **pp)
{
	const char *p;

	p = *pp;
	while (*p == ' ' || *p == '\t')
		p++;
	*pp = p;
}

int parse_ident(const char **pp, char *buf, size_t n)
{
	const char *p;
	size_t k;

	p = *pp;
	k = 0;
	if (*p == '"') {
		p++;
		while (*p && *p != '"') {
			if (k + 1 < n)
				buf[k++] = *p;
			p++;
		}
		if (*p == '"')
			p++;
		buf[k] = 0;
		*pp = p;
		return 1;
	}
	if (!is_ident_start((unsigned char)*p))
		return 0;
	while (is_ident_char((unsigned char)*p)) {
		if (k + 1 < n)
			buf[k++] = *p;
		p++;
	}
	buf[k] = 0;
	*pp = p;
	return 1;
}

/* ---- AST construction ---- */

struct node *node_num(s64 n)
{
	struct node *e;

	e = xalloc(sizeof(*e));
	e->op = N_NUM;
	e->n = n;
	return e;
}

struct node *node_sym(struct sym *s, int spec)
{
	struct node *e;

	e = xalloc(sizeof(*e));
	e->op = N_SYM;
	e->s = s;
	e->spec = spec;
	return e;
}

static s64 fold(int op, s64 a, s64 b, int *ok)
{
	u64 ua;
	u64 ub;

	ua = (u64)a;
	ub = (u64)b;
	*ok = 1;
	switch (op) {
	case N_ADD: return (s64)(ua + ub);
	case N_SUB: return (s64)(ua - ub);
	case N_MUL: return (s64)(ua * ub);
	case N_DIV:
		if (b == 0) { *ok = 0; return 0; }
		return a / b;
	case N_MOD:
		if (b == 0) { *ok = 0; return 0; }
		return a % b;
	case N_SHL: return b >= 64 || b < 0 ? 0 : (s64)(ua << b);
	case N_SHR: return b >= 64 || b < 0 ? 0 : (s64)(ua >> b);
	case N_AND: return (s64)(ua & ub);
	case N_OR: return (s64)(ua | ub);
	case N_XOR: return (s64)(ua ^ ub);
	case N_EQ: return a == b ? -1 : 0;
	case N_NE: return a != b ? -1 : 0;
	case N_LT: return a < b ? -1 : 0;
	case N_LE: return a <= b ? -1 : 0;
	case N_GT: return a > b ? -1 : 0;
	case N_GE: return a >= b ? -1 : 0;
	case N_LAND: return a && b ? -1 : 0;
	case N_LOR: return a || b ? -1 : 0;
	}
	*ok = 0;
	return 0;
}

struct node *node_bin(int op, struct node *l, struct node *r)
{
	struct node *e;
	int ok;

	if (l && r && l->op == N_NUM && r->op == N_NUM) {
		s64 v = fold(op, l->n, r->n, &ok);
		if (ok)
			return node_num(v);
		err("division by zero");
		return node_num(0);
	}
	e = xalloc(sizeof(*e));
	e->op = op;
	e->l = l;
	e->r = r;
	return e;
}

static struct node *node_un(int op, struct node *l)
{
	struct node *e;

	if (l->op == N_NUM) {
		if (op == N_NEG)
			return node_num((s64)(0 - (u64)l->n));
		if (op == N_NOT)
			return node_num(~l->n);
		if (op == N_LNOT)
			return node_num(l->n ? 0 : -1);
	}
	e = xalloc(sizeof(*e));
	e->op = op;
	e->l = l;
	return e;
}

/* ---- parsing ---- */

static int spec_by_name(const char *n)
{
	static const struct { const char *name; int spec; } tab[] = {
		{ "PLT", SP_PLT }, { "GOT", SP_GOT }, { "GOTOFF", SP_GOTOFF },
		{ "GOTPCREL", SP_GOTPCREL }, { "GOTPC", SP_GOTPC },
		{ "TPOFF", SP_TPOFF }, { "NTPOFF", SP_NTPOFF },
		{ "GOTTPOFF", SP_GOTTPOFF }, { "GOTNTPOFF", SP_GOTNTPOFF },
		{ "INDNTPOFF", SP_INDNTPOFF }, { "TLSGD", SP_TLSGD },
		{ "TLSLD", SP_TLSLD }, { "TLSLDM", SP_TLSLDM },
		{ "DTPOFF", SP_DTPOFF }, { "TLSDESC", SP_TLSDESC },
		{ "SIZE", SP_SIZE }, { "PLTOFF", SP_PLTOFF }
	};
	char up[32];
	size_t i;
	size_t k;

	for (k = 0; n[k] && k < sizeof(up) - 1; k++)
		up[k] = (char)toupper((unsigned char)n[k]);
	up[k] = 0;
	for (i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
		if (strcmp(tab[i].name, up) == 0)
			return tab[i].spec;
	return -1;
}

static int digit_val(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return 99;
}

static int parse_char_escape(const char **pp)
{
	const char *p;
	int c;
	int n;
	int i;

	p = *pp;
	c = (unsigned char)*p++;
	switch (c) {
	case 'n': c = '\n'; break;
	case 't': c = '\t'; break;
	case 'r': c = '\r'; break;
	case 'b': c = '\b'; break;
	case 'f': c = '\f'; break;
	case 'v': c = '\v'; break;
	case 'a': c = 7; break;
	case 'e': c = 27; break;
	case 'x':
		n = 0;
		for (i = 0; i < 2 && digit_val((unsigned char)*p) < 16; i++)
			n = n * 16 + digit_val((unsigned char)*p++);
		c = n;
		break;
	default:
		if (c >= '0' && c <= '7') {
			n = c - '0';
			for (i = 0; i < 2 && *p >= '0' && *p <= '7'; i++)
				n = n * 8 + (*p++ - '0');
			c = n;
		}
		break;
	}
	*pp = p;
	return c & 0xff;
}

static struct node *parse_level(const char **pp, int lvl);

static struct node *parse_primary(const char **pp)
{
	const char *p;
	const char *q;
	char name[256];
	struct node *e;
	struct sym *s;
	u64 v;
	int base;
	int d;
	int spec;
	long n;

	skip_ws(pp);
	p = *pp;
	if (*p == '(') {
		p++;
		*pp = p;
		e = parse_level(pp, 0);
		skip_ws(pp);
		if (**pp != ')') {
			err("missing ')' in expression");
			return e;
		}
		(*pp)++;
		return e;
	}
	if (*p == '-') {
		*pp = p + 1;
		return node_un(N_NEG, parse_primary(pp));
	}
	if (*p == '+') {
		*pp = p + 1;
		return parse_primary(pp);
	}
	if (*p == '~') {
		*pp = p + 1;
		return node_un(N_NOT, parse_primary(pp));
	}
	if (*p == '!') {
		*pp = p + 1;
		return node_un(N_LNOT, parse_primary(pp));
	}
	if (*p == '\'') {
		p++;
		if (*p == '\\') {
			p++;
			v = (u64)parse_char_escape(&p);
		} else if (*p) {
			v = (unsigned char)*p++;
		} else {
			v = 0;
		}
		if (*p == '\'')
			p++;
		*pp = p;
		return node_num((s64)v);
	}
	if (isdigit((unsigned char)*p)) {
		q = p;
		base = 10;
		v = 0;
		if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit_val((unsigned char)p[2]) < 16) {
			base = 16;
			p += 2;
		} else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B') && (p[2] == '0' || p[2] == '1')) {
			base = 2;
			p += 2;
		} else if (p[0] == '0' && isdigit((unsigned char)p[1])) {
			base = 8;
			p++;
		}
		while ((d = digit_val((unsigned char)*p)) < base) {
			v = v * (u64)base + (u64)d;
			p++;
		}
		if (base == 10 && (*p == 'b' || *p == 'f') && !is_ident_char((unsigned char)p[1])) {
			n = 0;
			for (; q < p; q++)
				n = n * 10 + (*q - '0');
			*pp = p + 1;
			return node_sym(loclabel_ref(n, *p == 'f'), SP_NONE);
		}
		*pp = p;
		return node_num((s64)v);
	}
	if (*p == '.' && !is_ident_char((unsigned char)p[1])) {
		s = sym_new_tmp();
		sym_define_label(s);
		*pp = p + 1;
		return node_sym(s, SP_NONE);
	}
	if (*p == '"' || is_ident_start((unsigned char)*p)) {
		parse_ident(&p, name, sizeof(name));
		spec = SP_NONE;
		if (*p == '@' && isalpha((unsigned char)p[1])) {
			char sn[32];
			size_t k;

			k = 0;
			q = p + 1;
			while (isalnum((unsigned char)*q) && k < sizeof(sn) - 1)
				sn[k++] = *q++;
			sn[k] = 0;
			spec = spec_by_name(sn);
			if (spec < 0) {
				err("unknown relocation specifier `@%s'", sn);
				spec = SP_NONE;
			}
			p = q;
		}
		*pp = p;
		s = sym_get(name);
		if (s->kind == SY_ABS && spec == SP_NONE)
			return node_num(s->value);
		return node_sym(s, spec);
	}
	err("bad expression near `%.20s'", p);
	if (*p)
		p++;
	*pp = p;
	return node_num(0);
}

static int op_at(const char *p, int lvl, int *len)
{
	*len = 1;
	switch (lvl) {
	case 0:
		if (p[0] == '&' && p[1] == '&') { *len = 2; return N_LAND; }
		if (p[0] == '|' && p[1] == '|') { *len = 2; return N_LOR; }
		return -1;
	case 1:
		if (p[0] == '=' && p[1] == '=') { *len = 2; return N_EQ; }
		if (p[0] == '!' && p[1] == '=') { *len = 2; return N_NE; }
		if (p[0] == '<' && p[1] == '>') { *len = 2; return N_NE; }
		if (p[0] == '<' && p[1] == '=') { *len = 2; return N_LE; }
		if (p[0] == '>' && p[1] == '=') { *len = 2; return N_GE; }
		if (p[0] == '<' && p[1] != '<') return N_LT;
		if (p[0] == '>' && p[1] != '>') return N_GT;
		return -1;
	case 2:
		if (p[0] == '+') return N_ADD;
		if (p[0] == '-') return N_SUB;
		return -1;
	case 3:
		if (p[0] == '|' && p[1] != '|') return N_OR;
		if (p[0] == '&' && p[1] != '&') return N_AND;
		if (p[0] == '^') return N_XOR;
		return -1;
	case 4:
		if (p[0] == '*') return N_MUL;
		if (p[0] == '/') return N_DIV;
		if (p[0] == '%') return N_MOD;
		if (p[0] == '<' && p[1] == '<') { *len = 2; return N_SHL; }
		if (p[0] == '>' && p[1] == '>') { *len = 2; return N_SHR; }
		return -1;
	}
	return -1;
}

static struct node *parse_level(const char **pp, int lvl)
{
	struct node *l;
	struct node *r;
	int op;
	int len;

	if (lvl > 4)
		return parse_primary(pp);
	l = parse_level(pp, lvl + 1);
	for (;;) {
		skip_ws(pp);
		op = op_at(*pp, lvl, &len);
		if (op < 0)
			break;
		*pp += len;
		r = parse_level(pp, lvl + 1);
		l = node_bin(op, l, r);
	}
	return l;
}

struct node *parse_expr(const char **pp)
{
	return parse_level(pp, 0);
}

struct node *parse_expr_term(const char **pp)
{
	return parse_level(pp, 4);
}

/* ---- evaluation ---- */

int sym_is_defined(const struct sym *s)
{
	return s->kind != SY_UNDEF;
}

u64 sym_offset(const struct sym *s)
{
	return s->frag ? s->frag->base + s->off : s->off;
}

static void vneg(struct val *v)
{
	struct sym *t;

	v->add = (s64)(0 - (u64)v->add);
	t = v->s1;
	v->s1 = v->s2;
	v->s2 = t;
}

static int collapsible(const struct sym *a, const struct sym *b, int final)
{
	if (a->kind != SY_LABEL || b->kind != SY_LABEL || a->sec != b->sec)
		return 0;
	if (a->is_sect || b->is_sect)
		return 0;
	if (a->frag == b->frag)
		return 1;
	return final;
}

static int vsum(struct val *a, const struct val *b, int final)
{
	struct sym *pos[2];
	struct sym *neg[2];
	int np;
	int nn;
	int i;
	int j;

	np = nn = 0;
	if (a->s1) pos[np++] = a->s1;
	if (b->s1) pos[np++] = b->s1;
	if (a->s2) neg[nn++] = a->s2;
	if (b->s2) neg[nn++] = b->s2;
	a->add = (s64)((u64)a->add + (u64)b->add);
	if (b->spec && !a->spec)
		a->spec = b->spec;
	for (i = 0; i < np; i++) {
		for (j = 0; j < nn; j++) {
			if (!pos[i] || !neg[j])
				continue;
			if (pos[i] == neg[j]) {
				pos[i] = neg[j] = NULL;
			} else if (collapsible(pos[i], neg[j], final)) {
				a->add = (s64)((u64)a->add + (u64)sym_offset(pos[i]) -
					       (u64)sym_offset(neg[j]));
				pos[i] = neg[j] = NULL;
			}
		}
	}
	a->s1 = a->s2 = NULL;
	for (i = 0; i < np; i++) {
		if (!pos[i])
			continue;
		if (a->s1)
			return 0;
		a->s1 = pos[i];
	}
	for (j = 0; j < nn; j++) {
		if (!neg[j])
			continue;
		if (a->s2)
			return 0;
		a->s2 = neg[j];
	}
	return 1;
}

static int vconst(const struct val *v)
{
	return !v->s1 && !v->s2;
}

int eval_node(const struct node *e, int final, struct val *v)
{
	struct val a;
	struct val b;
	int ok;
	s64 r;

	memset(v, 0, sizeof(*v));
	switch (e->op) {
	case N_NUM:
		v->add = e->n;
		return 1;
	case N_SYM: {
		struct sym *s = e->s;

		if (s->kind == SY_ABS) {
			v->add = s->value;
			return 1;
		}
		if (s->kind == SY_EQU) {
			if (s->busy) {
				err("symbol `%s' is defined recursively", s->name);
				return 0;
			}
			s->busy = 1;
			ok = eval_node(s->expr, final, v);
			s->busy = 0;
			return ok;
		}
		v->s1 = s;
		v->spec = e->spec;
		return 1;
	}
	case N_NEG:
		if (!eval_node(e->l, final, v))
			return 0;
		vneg(v);
		return 1;
	case N_NOT:
		if (!eval_node(e->l, final, v) || !vconst(v))
			return 0;
		v->add = ~v->add;
		return 1;
	case N_LNOT:
		if (!eval_node(e->l, final, v) || !vconst(v))
			return 0;
		v->add = v->add ? 0 : -1;
		return 1;
	case N_ADD:
	case N_SUB:
		if (!eval_node(e->l, final, &a) || !eval_node(e->r, final, &b))
			return 0;
		if (e->op == N_SUB)
			vneg(&b);
		if (!vsum(&a, &b, final))
			return 0;
		*v = a;
		return 1;
	default:
		if (!eval_node(e->l, final, &a) || !eval_node(e->r, final, &b))
			return 0;
		if (!vconst(&a) || !vconst(&b))
			return 0;
		r = fold(e->op, a.add, b.add, &ok);
		if (!ok) {
			err("division by zero");
			return 0;
		}
		v->add = r;
		return 1;
	}
}

int node_const(const struct node *e, s64 *out)
{
	struct val v;

	if (e->op == N_NUM) {
		*out = e->n;
		return 1;
	}
	if (!eval_node(e, 0, &v) || v.s1 || v.s2)
		return 0;
	*out = v.add;
	return 1;
}

int expr_to_const(struct node *e, s64 *out)
{
	return node_const(e, out);
}

s64 parse_const_expr(const char **pp)
{
	struct node *e;
	s64 v;

	e = parse_expr(pp);
	if (!node_const(e, &v)) {
		err("expression is not constant");
		return 0;
	}
	return v;
}
