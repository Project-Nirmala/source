#include "cc.h"

enum { S_LOCAL, S_GLOBAL, S_TYPEDEF, S_ENUM, S_FUNC };

struct sym {
	char *name;
	int kind;
	struct type *ty;
	int offset;
	int nparams;
	long ival;
	struct sym *next;
	char *label;
	int is_extern;
	int is_static;
	int used;
	int has_init;
	int is_tls;
	int is_vla;
	struct node *gnode;
	struct type *fty;
};

struct tag {
	char *name;
	struct type *ty;
	struct tag *next;
};

static struct token *cur;
static struct token *tok_base;

static struct tag *tags;
static struct node *cur_switch;

static struct sym *syms;
static struct sym *funcs;
static struct sym *scope_start;

struct node *g_globals;
struct node *g_strings;

static int frame;
static int brk_depth;
static int cont_depth;

static int nstatic;
static int const_probe;
static int const_failed;
static int in_params;
static struct node *vsave_head;
static int nvla;
static int cur_static;
static char *cur_fn;
static struct sym *ref_from;

struct fref {
	struct sym *from;
	struct sym *to;
	struct fref *next;
};

static struct fref *frefs;
static int refs_resolved;
static struct type *ty_valist;

static struct node *new_node(enum node_kind kind, int line)
{
	struct node *n;

	n = xalloc(sizeof *n);
	n->kind = kind;
	n->line = line;
	return n;
}

static void expect(enum tok_kind kind, const char *what)
{
	if (cur->kind != kind)
		die_at(cur->line, "expected %s", what);
	cur++;
}

static int accept(enum tok_kind kind)
{
	if (cur->kind != kind)
		return 0;
	cur++;
	return 1;
}

static void advance(void)
{
	cur++;
}

static struct sym *lookup(const char *name)
{
	struct sym *s;

	for (s = syms; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

static struct sym *find_func(const char *name);

static void note_ref(struct sym *to)
{
	struct fref *r;

	if (!to)
		return;
	if (!ref_from) {
		to->used = 1;
		return;
	}
	r = xalloc(sizeof(*r));
	r->from = ref_from;
	r->to = to;
	r->next = frefs;
	frefs = r;
}

int func_is_dead(const char *name)
{
	struct sym *s;
	struct fref *r;
	int changed;

	if (!refs_resolved) {
		refs_resolved = 1;
		for (s = funcs; s; s = s->next)
			if (!s->is_static)
				s->used = 1;
		do {
			changed = 0;
			for (r = frefs; r; r = r->next)
				if (r->from->used && !r->to->used) {
					r->to->used = 1;
					changed = 1;
				}
		} while (changed);
	}
	s = find_func(name);
	return s && s->is_static && !s->used;
}

static struct sym *find_func(const char *name)
{
	struct sym *s;

	for (s = funcs; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

static void add_func(char *name, struct type *ret, int nparams)
{
	struct sym *s;

	s = find_func(name);
	if (!s) {
		s = xalloc(sizeof *s);
		s->name = name;
		s->kind = S_FUNC;
		s->is_extern = 1;
		s->next = funcs;
		funcs = s;
	}
	s->ty = ret;
	s->nparams = nparams;
}

static struct sym *add_sym(char *name, int kind, int line, int offset,
			   struct type *ty)
{
	struct sym *s;

	for (s = syms; s != scope_start; s = s->next)
		if (strcmp(s->name, name) == 0)
			die_at(line, "redefinition of '%s'", name);
	s = xalloc(sizeof *s);
	s->name = name;
	s->kind = kind;
	s->offset = offset;
	s->ty = ty;
	s->next = syms;
	syms = s;
	return s;
}

static int same_type(struct type *a, struct type *b)
{
	if (a == b)
		return 1;
	if (a->kind != b->kind || a->size != b->size
	    || a->is_unsigned != b->is_unsigned)
		return 0;
	if (a->kind == TY_PTR || a->kind == TY_ARRAY)
		return same_type(a->base, b->base);
	return a->kind != TY_STRUCT;
}

static void add_typedef(char *name, int line, struct type *ty)
{
	struct sym *s;

	for (s = syms; s != scope_start; s = s->next)
		if (strcmp(s->name, name) == 0) {
			if (s->kind == S_TYPEDEF && same_type(s->ty, ty))
				return;
			die_at(line, "redefinition of '%s'", name);
		}
	add_sym(name, S_TYPEDEF, line, 0, ty);
}

static int alloc_local_al(struct type *ty, int al)
{
	int a;

	a = ty->align;
	if (al > a) {
		if (al > 16 || (tg->bits == 32 && al > 4))
			die_at(cur->line, "alignment %d is not supported for automatic variables", al);
		a = al;
	}
	frame = align_to(frame + ty->size, a);
	return -frame;
}

static int alloc_local(struct type *ty)
{
	return alloc_local_al(ty, 0);
}

static int g_alignas;
static int g_decl_align;
static int g_decl_tls;

static struct type *type_name(void);
static struct node *decay(struct node *n);
static struct node *slot_node(int off, struct type *ty, int line);
static struct node *expr(void);
static struct node *assign(void);
static struct node *binary(int min_prec);
static struct node *cast_expr(void);
static struct node *postfix_ops(struct node *n);
static struct node *compound_literal(struct type *t, int line);
static struct node *unary(void);
static struct node *stmt(void);
static struct node *block(void);
static struct node *local_decl(void);
static struct type *specifiers(int *storage);
static struct type *declarator(struct type *base, char **name);
static struct node *cond_expr(void);
static struct node *cond(void);

static void global_var(char *name, struct type *ty, int storage, int line);
static struct param *parse_params(int *nparams, int *variadic);
static struct type *decl_suffix(struct type *base);
static int has_vla(struct type *t);
static void skip_attrs(void);
static struct node *elem_lvalue(struct node *arr, long i, int line);
static void declare_func(char *name, struct type *ft, int line, int is_static);
static struct node *var_node(struct sym *s, int line);
static struct node *mk_opassign(int op, struct node *lhs, struct node *rhs,
				int line);
static struct node *assign_stmt(struct node *lhs, struct node *rhs, int line);

static long init_global(struct type *ty, int off, int line);
static struct node *local_init(struct sym *s, int line);

static int cur_variadic;
static int cur_nparams;
static int cur_va_off;
static int cur_ngp;
static int cur_nfp;
static int cur_nstack;
static int pgp;
static int pfp;
static int pstack;
static struct type *cur_fn_ret;

static struct node *num(long v)
{
	struct node *n;

	n = new_node(N_NUM, cur->line);
	n->ival = v;
	n->ty = (v > 2147483647L || v < -2147483647L - 1) ? ty_long : ty_int;
	return n;
}

static struct node *num_lit(struct token *t)
{
	struct node *n;
	unsigned long v;
	int f;
	int lng;
	int llong;
	int uns;
	int nondec;

	f = t->len;
	v = (unsigned long)t->ival;
	n = new_node(N_NUM, t->line);
	n->ival = t->ival;
	if (f & NUM_CHAR) {
		switch (t->enc) {
		case ENC_UTF8: n->ty = ty_uchar; break;
		case ENC_UTF16: n->ty = ty_ushort; break;
		case ENC_UTF32: n->ty = ty_uint; break;
		default: n->ty = ty_int; break;
		}
		return n;
	}
	lng = (f & NUM_LONG) != 0;
	llong = (f & NUM_LLONG) != 0;
	uns = (f & NUM_UNSIGNED) != 0;
	nondec = (f & NUM_NONDEC) != 0;
	if (!lng && !uns && v <= 0x7FFFFFFFUL)
		n->ty = ty_int;
	else if (!lng && (uns || nondec) && v <= 0xFFFFFFFFUL)
		n->ty = ty_uint;
	else if (!llong && !uns && v <= 0x7FFFFFFFFFFFFFFFUL)
		n->ty = ty_long;
	else if (!llong && (uns || nondec))
		n->ty = ty_ulong;
	else if (!uns && v <= 0x7FFFFFFFFFFFFFFFUL)
		n->ty = ty_llong;
	else
		n->ty = ty_ullong;
	return n;
}

static long dbits(double d)
{
	long l;

	memcpy(&l, &d, sizeof l);
	return l;
}

static double bitsd(long l)
{
	double d;

	memcpy(&d, &l, sizeof d);
	return d;
}

static long fbits(double d)
{
	float f;
	int i;

	f = (float)d;
	memcpy(&i, &f, sizeof i);
	return (long)i;
}

static struct node *conv(struct node *e, struct type *to)
{
	struct node *n;

	if (!is_fp(to) && !is_fp(e->ty))
		return e;
	if (is_fp(to) && is_fp(e->ty) && to->kind == e->ty->kind)
		return e;
	n = new_node(N_CAST, e->line);
	n->lhs = e;
	n->ty = to;
	return n;
}

static double parse_hexfloat(const char *s)
{
	double v;
	int exp;
	int seen_dot;
	int esign;
	int e;

	s += 2;
	v = 0;
	exp = 0;
	seen_dot = 0;
	for (; *s; s++) {
		if (*s == '.') {
			if (seen_dot)
				break;
			seen_dot = 1;
			continue;
		}
		if (!isxdigit((unsigned char)*s))
			break;
		v = v * 16 + (isdigit((unsigned char)*s) ? *s - '0'
		    : tolower((unsigned char)*s) - 'a' + 10);
		if (seen_dot)
			exp -= 4;
	}
	if (*s == 'p' || *s == 'P') {
		s++;
		esign = 1;
		if (*s == '+' || *s == '-') {
			if (*s == '-')
				esign = -1;
			s++;
		}
		e = 0;
		while (isdigit((unsigned char)*s)) {
			if (e < 100000)
				e = e * 10 + (*s - '0');
			s++;
		}
		exp += esign * e;
	}
	while (exp > 0 && v != 0) {
		v *= 2;
		exp--;
	}
	while (exp < 0 && v != 0) {
		v /= 2;
		exp++;
	}
	return v;
}

static struct node *fp_lit(struct token *t)
{
	struct node *n;
	char *end;
	double d;
	size_t len;
	int isf;
	int isl;
	int hex;

	hex = t->text[0] == '0' && (t->text[1] == 'x' || t->text[1] == 'X');
	d = hex ? parse_hexfloat(t->text) : strtod(t->text, &end);
	len = strlen(t->text);
	isf = len > 0 && (t->text[len - 1] == 'f' || t->text[len - 1] == 'F');
	isl = len > 0 && (t->text[len - 1] == 'l' || t->text[len - 1] == 'L');
	n = new_node(N_NUM, t->line);
	if (isf)
		d = (double)(float)d;
	n->ival = dbits(d);
	n->ty = isf ? ty_float : isl ? ty_ldouble : ty_double;
	return n;
}

static long trunc_to(struct type *t, long v)
{
	if (!t || !is_integer(t))
		return v;
	switch (t->size) {
	case 1:
		return t->is_unsigned ? (long)(unsigned char)v
		    : (long)(signed char)v;
	case 2:
		return t->is_unsigned ? (long)(unsigned short)v
		    : (long)(short)v;
	case 4:
		return t->is_unsigned ? (long)(unsigned int)v : (long)(int)v;
	default:
		return v;
	}
}

static long const_eval(struct node *n);

static long const_try(struct node *n, int *ok);

static int fp_eval(struct node *n, double *d)
{
	double a;
	double b;

	if (!is_fp(n->ty) && n->kind != N_NUM && n->kind != N_CAST) {
		int ok;
		long v = const_try(n, &ok);

		if (!ok)
			return 0;
		*d = n->ty->is_unsigned ? (double)(unsigned long)v : (double)v;
		return 1;
	}
	switch (n->kind) {
	case N_NUM:
		if (is_fp(n->ty))
			*d = bitsd(n->ival);
		else if (n->ty->is_unsigned)
			*d = (double)(unsigned long)n->ival;
		else
			*d = (double)n->ival;
		return 1;
	case N_NEG:
		if (!fp_eval(n->lhs, &a))
			return 0;
		*d = -a;
		return 1;
	case N_CAST:
		if (is_fp(n->ty)) {
			if (!fp_eval(n->lhs, &a))
				return 0;
			*d = n->ty->kind == TY_FLOAT ? (double)(float)a : a;
			return 1;
		}
		if (is_integer(n->ty) && is_fp(n->lhs->ty)) {
			if (!fp_eval(n->lhs, &a))
				return 0;
			*d = (double)(long)a;
			return 1;
		}
		if (is_integer(n->ty) && is_integer(n->lhs->ty)) {
			*d = (double)const_eval(n);
			return 1;
		}
		return 0;
	case N_BINOP:
		if (!fp_eval(n->lhs, &a) || !fp_eval(n->rhs, &b))
			return 0;
		switch (n->op) {
		case T_PLUS: *d = a + b; return 1;
		case T_MINUS: *d = a - b; return 1;
		case T_STAR: *d = a * b; return 1;
		case T_SLASH: *d = a / b; return 1;
		default: return 0;
		}
	default:
		return 0;
	}
}

static long const_addr(struct node *n)
{
	switch (n->kind) {
	case N_MEMBER:
		return const_addr(n->lhs) + n->offset;
	case N_DEREF:
		return const_eval(n->lhs);
	default:
		break;
	}
	if (const_probe) {
		const_failed = 1;
		return 0;
	}
	die_at(n->line, "constant expression required");
	return 0;
}

static long const_eval(struct node *n);

static long const_try(struct node *n, int *ok)
{
	long v;

	const_probe++;
	const_failed = 0;
	v = const_eval(n);
	const_probe--;
	*ok = !const_failed;
	const_failed = 0;
	return v;
}

static long const_eval(struct node *n)
{
	unsigned long ul;
	unsigned long ur;
	long l;
	long r;
	int u;

	switch (n->kind) {
	case N_NUM:
		if (is_fp(n->ty))
			return (long)bitsd(n->ival);
		return n->ival;
	case N_NEG:
		if (is_fp(n->ty)) {
			double dv;

			if (fp_eval(n, &dv))
				return (long)dv;
			break;
		}
		return trunc_to(n->ty, -const_eval(n->lhs));
	case N_NOT:
		return !const_eval(n->lhs);
	case N_CAST:
		if (is_fp(n->lhs->ty)) {
			double dv;

			if (!fp_eval(n->lhs, &dv))
				break;
			return trunc_to(n->ty, (long)dv);
		}
		return trunc_to(n->ty, const_eval(n->lhs));
	case N_BNOT:
		return trunc_to(n->ty, ~const_eval(n->lhs));
	case N_ADDR:
		return const_addr(n->lhs);
	case N_COND:
		return const_eval(n->lhs) ? const_eval(n->rhs)
		    : const_eval(n->body);
	case N_AND:
		return const_eval(n->lhs) && const_eval(n->rhs);
	case N_OR:
		return const_eval(n->lhs) || const_eval(n->rhs);
	case N_BINOP:
		if (is_fp(n->lhs->ty) || is_fp(n->rhs->ty)) {
			double da;
			double db;

			if (!fp_eval(n->lhs, &da) || !fp_eval(n->rhs, &db))
				break;
			switch (n->op) {
			case T_PLUS: return (long)(da + db);
			case T_MINUS: return (long)(da - db);
			case T_STAR: return (long)(da * db);
			case T_SLASH: return (long)(da / db);
			case T_LT: return da < db;
			case T_GT: return da > db;
			case T_LE: return da <= db;
			case T_GE: return da >= db;
			case T_EQ: return da == db;
			case T_NE: return da != db;
			default: break;
			}
			break;
		}
		l = const_eval(n->lhs);
		r = const_eval(n->rhs);
		u = (int)n->ival;
		ul = (unsigned long)l;
		ur = (unsigned long)r;
		switch (n->op) {
		case T_PLUS: return trunc_to(n->ty, l + r);
		case T_MINUS: return trunc_to(n->ty, l - r);
		case T_STAR: return trunc_to(n->ty, l * r);
		case T_SLASH:
			if (!r)
				die_at(n->line, "division by zero");
			return trunc_to(n->ty, u ? (long)(ul / ur) : l / r);
		case T_PERCENT:
			if (!r)
				die_at(n->line, "division by zero");
			return trunc_to(n->ty, u ? (long)(ul % ur) : l % r);
		case T_AMP: return l & r;
		case T_PIPE: return l | r;
		case T_CARET: return l ^ r;
		case T_SHL: return trunc_to(n->ty, l << r);
		case T_SHR:
			return u ? (long)(ul >> r) : l >> r;
		case T_LT: return u ? ul < ur : l < r;
		case T_GT: return u ? ul > ur : l > r;
		case T_LE: return u ? ul <= ur : l <= r;
		case T_GE: return u ? ul >= ur : l >= r;
		case T_EQ: return l == r;
		case T_NE: return l != r;
		default: break;
		}
		break;
	default:
		break;
	}
	if (const_probe) {
		const_failed = 1;
		return 0;
	}
	die_at(n->line, "constant expression required");
	return 0;
}

static void static_assert_decl(void)
{
	int line;
	long v;
	char *msg;

	line = cur->line;
	advance();
	expect(T_LPAREN, "'('");
	v = const_eval(cond());
	msg = "";
	if (accept(T_COMMA)) {
		if (cur->kind != T_STR)
			die_at(cur->line, "expected string literal");
		msg = cur->text;
		while (cur->kind == T_STR)
			advance();
	}
	expect(T_RPAREN, "')'");
	expect(T_SEMI, "';'");
	if (!v)
		die_at(line, "static assertion failed: %s", msg);
}

static int token_is_type(struct token *t)
{
	struct sym *s;

	switch (t->kind) {
	case T_KW_INT:
	case T_KW_CHAR:
	case T_KW_LONG:
	case T_KW_VOID:
	case T_KW_CONST:
	case T_KW_STRUCT:
	case T_KW_UNION:
	case T_KW_ENUM:
	case T_KW_TYPEDEF:
	case T_KW_STATIC:
	case T_KW_UNSIGNED:
	case T_KW_SIGNED:
	case T_KW_SHORT:
	case T_KW_EXTERN:
	case T_KW_FLOAT:
	case T_KW_DOUBLE:
	case T_KW_REGISTER:
	case T_KW_AUTO:
	case T_KW_INLINE:
	case T_KW_RESTRICT:
	case T_KW_BOOL:
	case T_KW_ATTRIBUTE:
	case T_KW_EXTENSION:
	case T_KW_ALIGNAS:
	case T_KW_ATOMIC:
	case T_KW_THREAD_LOCAL:
	case T_KW_NORETURN:
		return 1;
	case T_IDENT:
		s = lookup(t->text);
		return s && s->kind == S_TYPEDEF;
	default:
		return 0;
	}
}

static struct type *find_tag(const char *name)
{
	struct tag *t;

	for (t = tags; t; t = t->next)
		if (strcmp(t->name, name) == 0)
			return t->ty;
	return NULL;
}

static int last_spec_anon;

static void place_bits(struct type *t, struct type *mt, long width, int named,
		       long *bitpos, int *byteoff, int *shift)
{
	long unit;
	long start;

	unit = (long)mt->size * 8;
	*byteoff = 0;
	*shift = 0;
	if (t->is_union) {
		if (mt->size > t->size)
			t->size = mt->size;
	} else if (width == 0) {
		*bitpos = (*bitpos + unit - 1) / unit * unit;
	} else {
		start = *bitpos / unit * unit;
		if (*bitpos + width > start + unit) {
			start += unit;
			*bitpos = start;
		}
		*byteoff = (int)(start / 8);
		*shift = (int)(*bitpos - start);
		*bitpos += width;
		if ((*bitpos + 7) / 8 > t->size)
			t->size = (int)((*bitpos + 7) / 8);
	}
	if (named && mt->align > t->align)
		t->align = mt->align;
}

static int place_member(struct type *t, struct type *mt, int al,
			long *bitpos)
{
	int off;
	int a;

	a = mt->align > al ? mt->align : al;
	if (t->is_union) {
		if (mt->size > t->size)
			t->size = mt->size;
		off = 0;
	} else {
		off = align_to((int)((*bitpos + 7) / 8), a);
		*bitpos = ((long)off + mt->size) * 8;
		t->size = (int)((*bitpos + 7) / 8);
	}
	if (a > t->align)
		t->align = a;
	return off;
}

static struct type *struct_spec(void)
{
	struct type *t;
	struct tag *tg_;
	struct member *m;
	struct member *tail;
	struct type *base;
	struct type *mt;
	char *name;
	char *mname;
	int is_union;
	int anon;
	int line;
	long bitpos;
	long width;
	int byteoff;
	int shift;
	int memal;

	line = cur->line;
	is_union = cur->kind == T_KW_UNION;
	advance();
	skip_attrs();
	name = NULL;
	if (cur->kind == T_IDENT) {
		name = cur->text;
		advance();
	}
	t = name ? find_tag(name) : NULL;
	if (!t) {
		t = new_struct(is_union);
		if (name) {
			tg_ = xalloc(sizeof *tg_);
			tg_->name = name;
			tg_->ty = t;
			tg_->next = tags;
			tags = tg_;
		}
	}
	if (cur->kind != T_LBRACE) {
		if (!name)
			die_at(cur->line, "expected struct body");
		last_spec_anon = 0;
		return t;
	}
	if (t->members || t->size)
		die_at(line, "redefinition of '%s %s'",
		       is_union ? "union" : "struct", name);
	advance();
	tail = NULL;
	bitpos = 0;
	while (cur->kind != T_RBRACE) {
		if (cur->kind == T_EOF)
			die_at(cur->line, "expected '}'");
		if (cur->kind == T_KW_STATIC_ASSERT) {
			static_assert_decl();
			continue;
		}
		last_spec_anon = 0;
		base = specifiers(NULL);
		if (!base)
			die_at(cur->line, "expected member type");
		anon = last_spec_anon;
		memal = g_alignas;
		if (cur->kind == T_SEMI && !anon) {
			advance();
			continue;
		}
		for (;;) {
			width = -1;
			mname = NULL;
			mt = base;
			if (cur->kind != T_COLON && cur->kind != T_SEMI)
				mt = declarator(base, &mname);
			if (accept(T_COLON)) {
				width = const_eval(cond());
				if (!is_integer(mt) || width < 0
				    || width > (long)mt->size * 8)
					die_at(cur->line, "bad bit-field");
			}
			if (width >= 0) {
				place_bits(t, mt, width, mname != NULL,
					   &bitpos, &byteoff, &shift);
				if (!mname || width == 0) {
					if (!accept(T_COMMA))
						break;
					continue;
				}
			} else if (!mname && !(anon && (mt->kind == TY_STRUCT))) {
				die_at(cur->line, "bad member");
			} else if (mt->kind == TY_ARRAY && mt->len < 0) {
				if (cur[0].kind != T_SEMI)
					die_at(cur->line, "bad member");
			} else if ((mt->size == 0 && mt->kind != TY_ARRAY) || mt->kind == TY_FUNC) {
				die_at(cur->line, "bad member");
			}
			if (has_vla(mt))
				die_at(cur->line, "variable length array in a struct");
			m = xalloc(sizeof *m);
			m->name = mname;
			m->ty = mt;
			if (width >= 0) {
				m->offset = byteoff;
				m->bit_width = (int)width;
				m->bit_shift = shift;
			} else {
				m->offset = place_member(t, mt, memal, &bitpos);
			}
			if (tail)
				tail->next = m;
			else
				t->members = m;
			tail = m;
			if (!accept(T_COMMA))
				break;
		}
		expect(T_SEMI, "';'");
	}
	advance();
	skip_attrs();
	t->size = align_to(t->size, t->align);
	last_spec_anon = name == NULL;
	return t;
}

static struct type *enum_spec(void)
{
	struct sym *es;
	long val;
	char *name;
	int line;

	advance();
	if (cur->kind == T_IDENT)
		advance();
	if (cur->kind != T_LBRACE)
		return ty_int;
	advance();
	val = 0;
	while (cur->kind != T_RBRACE) {
		if (cur->kind != T_IDENT)
			die_at(cur->line, "expected enumerator");
		name = cur->text;
		line = cur->line;
		advance();
		if (accept(T_ASSIGN))
			val = const_eval(cond());
		es = add_sym(name, S_ENUM, line, 0, ty_int);
		es->ival = val;
		val++;
		if (!accept(T_COMMA))
			break;
	}
	expect(T_RBRACE, "'}'");
	return ty_int;
}

static struct type *finish_type(struct type *t, int uns, int sh, int lng,
				int dbl, int sg)
{
    if (dbl) {
        if (t != ty_double || uns || sh || lng > 1 || sg)
            die_at(cur->line, "invalid type specifier combination");
        return lng ? ty_ldouble : ty_double;
    }
    if (lng >= 3)
        die_at(cur->line, "too many 'long' specifiers");
    if (lng >= 2 && tg->bits == 32)
        die_at(cur->line, "'long long' is not supported with -m32");
    if (!t && (uns || sh))
        t = ty_int;
    if (!t)
        return NULL;
    if (sh && t->kind == TY_INT)
        return uns ? ty_ushort : ty_short;
    if (t->kind == TY_CHAR && !t->is_bool && sg && !uns)
        return ty_schar;
    if (t->kind == TY_LONG && lng >= 2)
        return uns ? ty_ullong : ty_llong;
    if (!uns)
        return t;
    if (t->kind == TY_CHAR)
        return ty_uchar;
    if (t->kind == TY_INT)
        return ty_uint;
    if (t->kind == TY_LONG)
        return ty_ulong;
    die_at(cur->line, "invalid use of unsigned");
    return t;
}

static int attr_weak;

static void skip_attrs(void)
{
	int depth;

	for (;;) {
		if (cur->kind == T_KW_EXTENSION || cur->kind == T_KW_RESTRICT) {
			advance();
		} else if (cur->kind == T_KW_ATTRIBUTE
			   || cur->kind == T_KW_ASM) {
			advance();
			if (cur->kind != T_LPAREN)
				continue;
			depth = 0;
			do {
				if (cur->kind == T_LPAREN)
					depth++;
				else if (cur->kind == T_RPAREN)
					depth--;
				else if (cur->kind == T_EOF)
					die_at(cur->line, "unterminated attribute");
				else if (cur->kind == T_IDENT && cur->text
					 && (strcmp(cur->text, "weak") == 0
					     || strcmp(cur->text, "__weak__") == 0))
					attr_weak = 1;
				advance();
			} while (depth > 0);
		} else {
			return;
		}
	}
}

static struct type *atomic_of(struct type *t)
{
    struct type *a;

    if (t->is_atomic || t->kind == TY_STRUCT || t->kind == TY_ARRAY
        || t->kind == TY_FUNC || t->kind == TY_VOID)
        return t;
    a = xalloc(sizeof *a);
    *a = *t;
    a->is_atomic = 1;
    return a;
}

static struct type *specifiers(int *storage)
{
    struct type *t;
    struct sym *s;
    int dummy;
    int uns;
    int sh;
    int lng;
    int dbl;
    int sg;
    int atomic;
    int cq;
    int al;
    long av;

    if (!storage) {
        dummy = 0;
        storage = &dummy;
    }
    t = NULL;
    uns = 0;
    sh = 0;
    lng = 0;
    dbl = 0;
    sg = 0;
    atomic = 0;
    cq = 0;
    al = 0;
    for (;;) {
        switch (cur->kind) {
        case T_KW_TYPEDEF: *storage |= 1; advance(); continue;
        case T_KW_STATIC: *storage |= 2; advance(); continue;
        case T_KW_EXTERN: *storage |= 4; advance(); continue;
        case T_KW_INLINE: *storage |= 8; advance(); continue;
        case T_KW_THREAD_LOCAL: *storage |= 16; advance(); continue;
        case T_KW_NORETURN: *storage |= 32; advance(); continue;
        case T_KW_REGISTER:
        case T_KW_AUTO:
        case T_KW_RESTRICT:
        case T_KW_EXTENSION: advance(); continue;
        case T_KW_CONST:
            if (!cur->ival)
                cq = 1;
            advance();
            continue;
        case T_KW_ATTRIBUTE: skip_attrs(); continue;
        case T_KW_ALIGNAS:
            advance();
            expect(T_LPAREN, "'('");
            if (token_is_type(cur)) {
                av = type_name()->align;
            } else {
                av = const_eval(cond());
            }
            expect(T_RPAREN, "')'");
            if (av < 0 || (av & (av - 1)) != 0)
                die_at(cur->line, "invalid alignment");
            if (av > al)
                al = (int)av;
            continue;
        case T_KW_ATOMIC:
            advance();
            if (cur->kind == T_LPAREN) {
                advance();
                t = type_name();
                expect(T_RPAREN, "')'");
            }
            atomic = 1;
            continue;
        case T_KW_UNSIGNED: uns = 1; advance(); continue;
        case T_KW_SIGNED:
            sg = 1;
            if (!t)
                t = ty_int;
            advance();
            continue;
        case T_KW_SHORT: sh = 1; advance(); continue;
        case T_KW_INT:
            if (!t)
                t = ty_int;
            advance();
            continue;
        case T_KW_CHAR: t = ty_char; advance(); continue;
        case T_KW_BOOL: t = ty_bool; advance(); continue;
        case T_KW_LONG:
            lng++;
            if (t != ty_double)
                t = ty_long;
            advance();
            continue;
        case T_KW_FLOAT: t = ty_float; advance(); continue;
        case T_KW_DOUBLE: t = ty_double; dbl = 1; advance(); continue;
        case T_KW_VOID: t = ty_void; advance(); continue;
        case T_KW_STRUCT:
        case T_KW_UNION:
            t = struct_spec();
            continue;
        case T_KW_ENUM:
            t = enum_spec();
            continue;
        case T_IDENT:
            if (!t && !uns && !sh) {
                s = lookup(cur->text);
                if (s && s->kind == S_TYPEDEF) {
                    t = s->ty;
                    advance();
                    continue;
                }
            }
            t = finish_type(t, uns, sh, lng, dbl, sg);
            if (t && atomic)
                t = atomic_of(t);
            if (t && cq)
                t = type_const(t);
            g_alignas = al;
            return t;
        default:
            t = finish_type(t, uns, sh, lng, dbl, sg);
            if (t && atomic)
                t = atomic_of(t);
            if (t && cq)
                t = type_const(t);
            g_alignas = al;
            return t;
        }
    }
}

static int is_grouping(struct token *t)
{
	struct sym *sy;

	if (t->kind == T_STAR || t->kind == T_LPAREN)
		return 1;
	if (t->kind == T_KW_ATTRIBUTE)
		return 1;
	if (t->kind != T_IDENT)
		return 0;
	sy = lookup(t->text);
	return !(sy && sy->kind == S_TYPEDEF);
}

static int has_vla(struct type *t)
{
	while (t && (t->kind == TY_PTR || t->kind == TY_ARRAY
		     || t->kind == TY_FUNC)) {
		if (t->is_vla)
			return 1;
		t = t->base;
	}
	return t && t->is_vla;
}

static int bracket_is_dynamic(void)
{
	struct token *t;
	struct sym *sy;
	int depth;

	depth = 0;
	for (t = cur; t->kind != T_EOF; t++) {
		if (t->kind == T_LBRACKET)
			depth++;
		else if (t->kind == T_RBRACKET) {
			if (depth == 0)
				break;
			depth--;
		} else if (t->kind == T_IDENT) {
			sy = lookup(t->text);
			if (!sy || sy->kind == S_LOCAL || sy->kind == S_GLOBAL)
				return 1;
		}
	}
	return 0;
}

static struct type *decl_suffix(struct type *base)
{
	struct type *inner;
	struct type *ft;
	struct param *pl;
	struct node *vexpr;
	long len;
	int np;
	int va;
	int qual;
	int ok;

	if (cur->kind == T_LBRACKET) {
		advance();
		len = -1;
		qual = 0;
		while (cur->kind == T_KW_RESTRICT || cur->kind == T_KW_CONST
		       || cur->kind == T_KW_STATIC) {
			qual = 1;
			advance();
		}
		if (qual) {
			int bd = 0;

			while (cur->kind != T_EOF
			       && !(cur->kind == T_RBRACKET && bd == 0)) {
				if (cur->kind == T_LBRACKET)
					bd++;
				else if (cur->kind == T_RBRACKET)
					bd--;
				advance();
			}
		} else if (cur->kind != T_RBRACKET) {
			if (in_params && bracket_is_dynamic()) {
				int bd = 0;

				while (cur->kind != T_EOF
				       && !(cur->kind == T_RBRACKET && bd == 0)) {
					if (cur->kind == T_LBRACKET)
						bd++;
					else if (cur->kind == T_RBRACKET)
						bd--;
					advance();
				}
			} else {
				vexpr = decay(cond());
				len = const_try(vexpr, &ok);
				if (!ok) {
					if (!cur_fn || in_params)
						die_at(cur->line, "constant expression required");
					if (!is_integer(vexpr->ty))
						die_at(cur->line, "array size must be an integer");
					expect(T_RBRACKET, "']'");
					inner = decl_suffix(base);
					if (inner->is_vla || has_vla(inner))
						die_at(cur->line, "multi-dimensional variable length arrays are not supported");
					inner = array_of(inner, 0);
					inner->is_vla = 1;
					inner->vla_len = vexpr;
					return inner;
				}
				if (len < 0)
					die_at(cur->line, "array size must be positive");
			}
		}
		expect(T_RBRACKET, "']'");
		inner = decl_suffix(base);
		if (inner->is_vla || has_vla(inner))
			die_at(cur->line, "multi-dimensional variable length arrays are not supported");
		return array_of(inner, len);
	}
	if (cur->kind == T_LPAREN) {
		pl = parse_params(&np, &va);
		ft = func_of(base);
		ft->params = pl;
		ft->nparams = np;
		ft->variadic = va;
		skip_attrs();
		return ft;
	}
	skip_attrs();
	return base;
}

static struct type *declarator(struct type *base, char **name)
{
	struct token *save;
	struct token *end;
	struct type *ty;
	int depth;

	skip_attrs();
	while (accept(T_STAR)) {
		base = ptr_to(base);
		while (cur->kind == T_KW_CONST || cur->kind == T_KW_RESTRICT
		       || cur->kind == T_KW_ATTRIBUTE || cur->kind == T_KW_ATOMIC
		       || cur->kind == T_KW_EXTENSION) {
			if (cur->kind == T_KW_CONST) {
				if (!cur->ival)
					base = type_const(base);
				advance();
			} else if (cur->kind == T_KW_ATOMIC) {
				advance();
			} else {
				skip_attrs();
			}
		}
	}
	if (cur->kind == T_LPAREN && is_grouping(cur + 1)) {
		save = cur + 1;
		depth = 0;
		do {
			if (cur->kind == T_LPAREN)
				depth++;
			else if (cur->kind == T_RPAREN)
				depth--;
			else if (cur->kind == T_EOF)
				die_at(cur->line, "expected ')'");
			advance();
		} while (depth > 0);
		base = decl_suffix(base);
		end = cur;
		cur = save;
		ty = declarator(base, name);
		expect(T_RPAREN, "')'");
		cur = end;
		return ty;
	}
	*name = NULL;
	if (cur->kind == T_IDENT) {
		*name = cur->text;
		advance();
	}
	return decl_suffix(base);
}

static struct type *type_name(void)
{
	struct type *base;
	char *name;

	base = specifiers(NULL);
	if (!base)
		die_at(cur->line, "expected type");
	return declarator(base, &name);
}

static struct node *decay(struct node *n)
{
	struct node *a;

	if (n->ty->kind == TY_FUNC && n->kind == N_DEREF)
		return n->lhs;
	if (n->ty->kind != TY_ARRAY)
		return n;
	a = new_node(N_ADDR, n->line);
	a->lhs = n;
	a->ty = ptr_to(n->ty->base);
	return a;
}

static int is_lvalue(struct node *n)
{
	return n->kind == N_VAR || n->kind == N_GVAR || n->kind == N_DEREF
	    || n->kind == N_MEMBER
	    || (n->kind == N_COMMA && n->rhs && n->rhs->kind == N_VAR);
}

static struct node *mk_deref(struct node *p, int line)
{
	struct node *n;

	p = decay(p);
	if (!is_ptr(p->ty))
		die_at(line, "cannot dereference a non-pointer");
	if (p->ty->base->kind == TY_VOID)
		die_at(line, "cannot dereference 'void *'");
	n = new_node(N_DEREF, line);
	n->lhs = p;
	n->ty = p->ty->base;
	return n;
}

static struct node *scale(struct node *r, struct type *ptr)
{
	struct node *n;
	struct node *c;
	int size;

	size = ptr->base->size ? ptr->base->size : 1;
	if (size == 1)
		return r;
	if (r->kind == N_NUM) {
		c = new_node(N_NUM, r->line);
		c->ival = r->ival * size;
		c->ty = r->ty;
		return c;
	}
	n = new_node(N_BINOP, r->line);
	n->op = T_STAR;
	n->lhs = r;
	n->rhs = num(size);
	n->ty = ty_long;
	return n;
}

static struct node *mk_binop(int op, struct node *l, struct node *r, int line)
{
    struct node *n;
    struct node *d;
    struct node *t;

    l = decay(l);
    r = decay(r);
    n = new_node(N_BINOP, line);
    n->op = op;
    if (op == T_PLUS && is_integer(l->ty) && is_ptr(r->ty)) {
        t = l;
        l = r;
        r = t;
    }
    if ((op == T_PLUS || op == T_MINUS) && is_ptr(l->ty)
        && is_integer(r->ty)) {
        n->lhs = l;
        n->rhs = scale(r, l->ty);
        n->ty = l->ty;
        return n;
    }
    if (op == T_MINUS && is_ptr(l->ty) && is_ptr(r->ty)) {
        n->lhs = l;
        n->rhs = r;
        n->ty = ty_long;
        if (l->ty->base->size > 1) {
            d = new_node(N_BINOP, line);
            d->op = T_SLASH;
            d->lhs = n;
            d->rhs = num(l->ty->base->size);
            d->ty = ty_long;
            return d;
        }
        return n;
    }
    n->lhs = l;
    n->rhs = r;
    if (is_fp(l->ty) || is_fp(r->ty)) {
        struct type *ft;

        if (!is_scalar(l->ty) || !is_scalar(r->ty)
            || is_ptr(l->ty) || is_ptr(r->ty))
            die_at(line, "invalid operands to floating-point operator");
        ft = is_fp(l->ty) && is_fp(r->ty) ? common_type(l->ty, r->ty)
            : is_fp(l->ty) ? l->ty : r->ty;
        n->lhs = conv(l, ft);
        n->rhs = conv(r, ft);
        n->ival = 0;
        if (op == T_LT || op == T_GT || op == T_LE || op == T_GE
            || op == T_EQ || op == T_NE) {
            n->ty = ty_int;
            return n;
        }
        if (op != T_PLUS && op != T_MINUS && op != T_STAR && op != T_SLASH)
            die_at(line, "invalid operands to floating-point operator");
        n->ty = ft;
        return n;
    }
    if (op == T_LT || op == T_GT || op == T_LE || op == T_GE
        || op == T_EQ || op == T_NE) {
        if (!is_scalar(l->ty) || !is_scalar(r->ty))
            die_at(line, "invalid operands to comparison");
        n->ty = ty_int;
        n->ival = (is_integer(l->ty) && is_integer(r->ty))
            ? common_type(l->ty, r->ty)->is_unsigned : 1;
        return n;
    }
    if (!is_integer(l->ty) || !is_integer(r->ty))
        die_at(line, "invalid operands to binary operator");
    n->ty = common_type(l->ty, r->ty);
    n->ival = n->ty->is_unsigned;
    if (gen_opt() >= 2 && l->kind == N_NUM && r->kind == N_NUM
        && !n->ty->is_unsigned && (n->ty->size == 4 || n->ty->size == 8)
        && (op == T_PLUS || op == T_MINUS || op == T_STAR || op == T_AMP
            || op == T_PIPE || op == T_CARET)) {
        n->ival = const_eval(n);
        if (n->ty->size == 4)
            n->ival = (long)(int)n->ival;
        n->kind = N_NUM;
        n->lhs = NULL;
        n->rhs = NULL;
    }
    return n;
}

static int nstmp;
static struct sym *cur_ret_sym;
static struct type *cur_ret_ty;

static struct sym *new_temp(struct type *ty, int line)
{
	char *nm;

	nm = xalloc(24);
	sprintf(nm, ".t%d", nstmp++);
	return add_sym(nm, S_LOCAL, line, alloc_local(ty), ty);
}

static struct node *addr_of_node(struct node *lv, int line)
{
	struct node *n;

	n = new_node(N_ADDR, line);
	n->lhs = lv;
	n->ty = ptr_to(lv->ty);
	return n;
}

static struct node *struct_arg(struct node *a, int line)
{
	struct sym *t;
	struct node *as;
	struct node *c;

	t = new_temp(a->ty, line);
	as = new_node(N_ASSIGN, line);
	as->lhs = var_node(t, line);
	as->rhs = a;
	as->ty = a->ty;
	c = new_node(N_COMMA, line);
	c->lhs = as;
	c->rhs = addr_of_node(var_node(t, line), line);
	c->ty = c->rhs->ty;
	return c;
}

static struct node *wrap_struct_call(struct node *call, struct type *ret,
				     int line)
{
	struct sym *t;
	struct node *ad;
	struct node *c;

	t = new_temp(ret, line);
	ad = addr_of_node(var_node(t, line), line);
	ad->next = call->body;
	call->body = ad;
	call->ival++;
	call->ty = ty_long;
	c = new_node(N_COMMA, line);
	c->lhs = call;
	c->rhs = var_node(t, line);
	c->ty = ret;
	return c;
}

static struct node *conv_args(struct node *first, struct type *fty)
{
	struct node head;
	struct node *t;
	struct node *a;
	struct node *nx;
	struct param *pr;

	head.next = NULL;
	t = &head;
	pr = fty && fty->nparams >= 0 ? fty->params : NULL;
	for (a = first; a; a = nx) {
		nx = a->next;
		if (pr) {
			a = conv(a, pr->ty);
			pr = pr->next;
		} else if (a->ty->kind == TY_FLOAT) {
			a = conv(a, ty_double);
		}
		a->next = NULL;
		t->next = a;
		t = a;
	}
	return head.next;
}

static struct node *call(void)
{
	struct node *n;
	struct node *a;
	struct node head;
	struct node *tail;
	struct sym *f;
	long count;

	n = new_node(N_CALL, cur->line);
	n->name = cur->text;
	f = find_func(cur->text);
	note_ref(f);
	n->ty = f ? f->ty : ty_int;
	n->is_extern = f ? (!f->is_static && f->is_extern) : 1;
	cur += 2;
	head.next = NULL;
	tail = &head;
	count = 0;
	if (cur->kind != T_RPAREN) {
		for (;;) {
			a = decay(assign());
			if (a->ty->kind == TY_STRUCT)
				a = struct_arg(a, a->line);
			if (!is_scalar(a->ty))
				die_at(a->line, "unsupported argument type");
			tail->next = a;
			tail = a;
			count++;
			if (!accept(T_COMMA))
				break;
		}
	}
	expect(T_RPAREN, "')'");
	if (f && f->nparams >= 0 && f->nparams != count)
		die_at(n->line, "'%s' expects %d arguments", n->name,
		       f->nparams);
	n->body = conv_args(head.next, f ? f->fty : NULL);
	n->ival = count;
	if (n->ty->kind == TY_STRUCT)
		return wrap_struct_call(n, n->ty, n->line);
	return n;
}

static int nstr;
static struct node *str_tail;
static struct node *gl_tail;

static int enc_size(int enc)
{
	if (enc == ENC_UTF16)
		return 2;
	if (enc == ENC_UTF32 || enc == ENC_WCHAR)
		return 4;
	return 1;
}

static struct type *enc_type(int enc)
{
	if (enc == ENC_UTF16)
		return ty_ushort;
	if (enc == ENC_UTF32)
		return ty_uint;
	if (enc == ENC_WCHAR)
		return ty_int;
	return ty_char;
}

static void put_unit(char *buf, size_t *pos, unsigned long v, int esz)
{
	int i;

	for (i = 0; i < esz; i++)
		buf[(*pos)++] = (char)((v >> (8 * i)) & 255);
}

static void widen_into(char *buf, size_t *pos, struct token *t, int enc)
{
	const char *p;
	const char *end;
	unsigned long v;

	p = t->text;
	end = t->text + t->len;
	while (p < end) {
		v = utf8_decode(&p);
		if (enc == ENC_UTF16 && v >= 0x10000UL) {
			v -= 0x10000UL;
			put_unit(buf, pos, 0xD800UL | (v >> 10), 2);
			put_unit(buf, pos, 0xDC00UL | (v & 0x3FFUL), 2);
		} else {
			put_unit(buf, pos, v, enc_size(enc));
		}
	}
}

static int str_run_enc(struct token *t)
{
	struct token *k;
	int enc;

	enc = ENC_PLAIN;
	for (k = t; k->kind == T_STR; k++) {
		if (k->enc == ENC_PLAIN)
			continue;
		if (k->enc == ENC_UTF8) {
			if (enc == ENC_PLAIN)
				enc = ENC_UTF8;
			continue;
		}
		if (enc != ENC_PLAIN && enc != ENC_UTF8 && enc != k->enc)
			die_at(k->line, "unsupported non-standard concatenation of string literals");
		enc = k->enc;
	}
	return enc;
}

static int str_init_fits(struct type *base)
{
	struct token *tok;
	int enc;
	int esz;

	tok = cur->kind == T_LBRACE ? cur + 1 : cur;
	if (tok->kind != T_STR || !is_integer(base))
		return 0;
	if (cur->kind == T_LBRACE && tok[1].kind != T_RBRACE) {
		while (tok->kind == T_STR)
			tok++;
		if (tok->kind != T_RBRACE)
			return 0;
	}
	tok = cur->kind == T_LBRACE ? cur + 1 : cur;
	enc = str_run_enc(tok);
	esz = enc_size(enc);
	if (base->size != esz)
		return 0;
	return esz > 1 || base->kind == TY_CHAR;
}

static struct node *add_string(struct token *t)
{
	struct node *s;
	struct token *k;
	char *buf;
	size_t cap;
	size_t pos;
	int enc;
	int esz;
	int count;

	enc = str_run_enc(t);
	esz = enc_size(enc);
	cap = 0;
	for (k = t; k->kind == T_STR; k++)
		cap += (size_t)k->len * (size_t)(esz == 1 ? 1 : 2 * esz) + 8;
	buf = xalloc(cap + 8);
	pos = 0;
	for (k = t; k->kind == T_STR; k++) {
		if (esz == 1 || k->enc == enc) {
			memcpy(buf + pos, k->text, (size_t)k->len);
			pos += (size_t)k->len;
		} else {
			widen_into(buf, &pos, k, enc);
		}
		t = k;
	}
	count = (int)(pos / (size_t)esz);
	cur = t;
	s = new_node(N_STR, cur->line);
	s->text = buf;
	s->ival = count;
	s->name = xalloc(24);
	sprintf(s->name, ".LC%d", nstr++);
	s->ty = array_of(enc_type(enc), count + 1);
	if (str_tail)
		str_tail->next = s;
	else
		g_strings = s;
	str_tail = s;
	return s;
}

static struct node *str_ref(struct node *s, int line)
{
	struct node *e;

	e = new_node(N_STR, line);
	e->name = s->name;
	e->ty = s->ty;
	return e;
}

static void add_global_node(struct node *n)
{
	if (gl_tail)
		gl_tail->next = n;
	else
		g_globals = n;
	gl_tail = n;
}

static struct node *cond_expr(void);

static struct node *init_head;
static struct node *init_tail; 

static void init_add(struct node *e, int off)
{
    e->next = NULL;
    e->offset = off;
    if (init_tail)
        init_tail->next = e;
    else
        init_head = e;
    init_tail = e;
}

static int sym_addr(struct node *e, struct node **base, long *off);

static int lv_addr(struct node *n, struct node **base, long *off)
{
    switch (n->kind) {
    case N_GVAR:
    case N_STR:
        *base = n;
        *off = 0;
        return 1;
    case N_MEMBER:
        if (n->ival || !lv_addr(n->lhs, base, off))
            return 0;
        *off += n->offset;
        return 1;
    case N_DEREF:
        return sym_addr(n->lhs, base, off);
    default:
        return 0;
    }
}

static int sym_addr(struct node *e, struct node **base, long *off)
{
    long d;

    switch (e->kind) {
    case N_FUNCADDR:
        *base = e;
        *off = 0;
        return 1;
    case N_ADDR:
        return lv_addr(e->lhs, base, off);
    case N_CAST:
        return e->lhs && e->ty->size == tg->word
            && sym_addr(decay(e->lhs), base, off);
    case N_BINOP:
        if ((e->op != T_PLUS && e->op != T_MINUS)
            || !sym_addr(e->lhs, base, off))
            return 0;
        d = const_eval(e->rhs);
        *off += e->op == T_PLUS ? d : -d;
        return 1;
    default:
        return 0;
    }
}

static struct node *sym_ref(struct node *b, long off, int line)
{
    struct node *e;
    char *nm;

    e = new_node(N_STR, line);
    if (off) {
        nm = xalloc(strlen(b->name) + 24);
        sprintf(nm, "%s%+ld", b->name, off);
    } else {
        nm = b->name;
    }
    e->name = nm;
    e->ty = b->ty;
    return e;
}

static void global_var(char *name, struct type *ty, int storage, int line)
{
    struct node *g;
    struct sym *old;
    struct sym *sy;
    long count;
    int galign;
    int gtls;

    galign = g_decl_align;
    gtls = g_decl_tls;
    g_decl_align = 0;
    g_decl_tls = 0;
    old = NULL;
    for (sy = syms; sy != scope_start; sy = sy->next)
        if (strcmp(sy->name, name) == 0) {
            old = sy;
            break;
        }
    if (old && old->kind != S_GLOBAL)
        die_at(line, "redefinition of '%s'", name);
    if (old) {
        if (ty->kind == TY_ARRAY && ty->len >= 0 && old->ty->kind == TY_ARRAY
            && old->ty->len < 0)
            old->ty = ty;
        if (storage & 4)
            return;
        if (cur->kind != T_ASSIGN && old->gnode)
            return;
        if (cur->kind == T_ASSIGN && old->has_init)
            die_at(line, "redefinition of '%s'", name);
    }
    if (storage & 4) {
        sy = add_sym(name, S_GLOBAL, line, 0, ty);
        sy->is_extern = 1;
        sy->is_tls = gtls;
        return;
    }
    g = new_node(N_DECL, line);
    g->name = name;
    g->label = (storage & 2) != 0;
    g->offset = galign;
    g->ival = gtls;
    if (accept(T_ASSIGN)) {
        g->op = 1;
        if (!old) {
            old = add_sym(name, S_GLOBAL, line, 0, ty);
            old->is_extern = 0;
        }
        if (storage & 2)
            old->is_static = 1;
        init_head = NULL;
        init_tail = NULL;
        count = init_global(ty, 0, line);
        if (ty->kind == TY_ARRAY && ty->len < 0)
            ty = array_of(ty->base, count);
        g->init = init_head;
    } else if (ty->kind == TY_ARRAY && ty->len < 0) {
        die_at(line, "array size missing");
    }
    g->ty = ty;
    if (old && old->gnode) {
        old->gnode->op = g->op;
        old->gnode->init = g->init;
        old->gnode->ty = ty;
        old->ty = ty;
        old->has_init = g->op;
        return;
    }
    if (!old)
        old = add_sym(name, S_GLOBAL, line, 0, ty);
    old->ty = ty;
    old->is_extern = 0;
    old->is_tls = gtls;
    if (storage & 2)
        old->is_static = 1;
    old->has_init = g->op;
    old->gnode = g;
    add_global_node(g);
}

static struct node *member_lvalue(struct node *base, struct member *m,
                  int line)
{
    struct node *n;

    n = new_node(N_MEMBER, line);
    n->lhs = base;
    n->offset = m->offset;
    n->ty = m->ty;
    return n;
}

static struct node *indirect_call(struct node *callee, int line)
{
    struct node *n;
    struct node *a;
    struct node head;
    struct node *t;
    long count;

    if (callee->ty->kind == TY_FUNC && callee->kind == N_DEREF)
        callee = callee->lhs;
    callee = decay(callee);
    if (!is_ptr(callee->ty) || callee->ty->base->kind != TY_FUNC)
        die_at(line, "called object is not a function");
    advance();
    n = new_node(N_CALL, line);
    n->lhs = callee;
    n->ty = callee->ty->base->base;
    head.next = NULL;
    t = &head;
    count = 0;
    if (cur->kind != T_RPAREN) {
        for (;;) {
            a = decay(assign());
            if (a->ty->kind == TY_STRUCT)
                a = struct_arg(a, a->line);
            t->next = a;
            t = a;
            count++;
            if (!accept(T_COMMA))
                break;
        }
    }
    expect(T_RPAREN, "')'");
    n->body = conv_args(head.next, callee->ty->base);
    n->ival = count;
    if (n->ty->kind == TY_STRUCT)
        return wrap_struct_call(n, n->ty, line);
    return n;
}

static int is_builtin(const char *name)
{
	if (strncmp(name, "__builtin_", 10) == 0)
		name += 10;
	return strcmp(name, "va_start") == 0 || strcmp(name, "va_arg") == 0
	    || strcmp(name, "va_end") == 0 || strcmp(name, "va_copy") == 0;
}

static struct node *va_copy_node(struct node *dst, struct node *src, int line)
{
	struct node *n;
	struct node *c;
	struct node *a;
	long i;

	if (tg->bits == 32) {
		n = new_node(N_ASSIGN, line);
		n->lhs = dst;
		n->rhs = src;
		n->ty = dst->ty;
		return n;
	}
	n = NULL;
	for (i = 0; i < 3; i++) {
		a = new_node(N_ASSIGN, line);
		a->lhs = elem_lvalue(dst, i, line);
		a->rhs = elem_lvalue(src, i, line);
		a->ty = a->lhs->ty;
		if (!n) {
			n = a;
			continue;
		}
		c = new_node(N_COMMA, line);
		c->lhs = n;
		c->rhs = a;
		c->ty = a->ty;
		n = c;
	}
	return n;
}

static struct node *builtin_va(void)
{
	struct node *n;
	struct node *ap;
	struct node *last;
	struct node *t;
	struct type *ty;
	char *name;
	int line;

	line = cur->line;
	name = cur->text;
	if (strncmp(name, "__builtin_", 10) == 0)
		name += 10;
	advance();
	expect(T_LPAREN, "'('");
	if (strcmp(name, "va_copy") == 0) {
		ap = assign();
		expect(T_COMMA, "','");
		last = assign();
		expect(T_RPAREN, "')'");
		return va_copy_node(ap, last, line);
	}
	if (strcmp(name, "va_end") == 0) {
		assign();
		expect(T_RPAREN, "')'");
		return num(0);
	}
	ap = assign();
	expect(T_COMMA, "','");
	if (strcmp(name, "va_arg") == 0) {
		ty = type_name();
		expect(T_RPAREN, "')'");
		if (tg->bits == 64) {
			n = new_node(N_VAARG, line);
			n->lhs = decay(ap);
			n->ty = ty;
			return n;
		}
		t = mk_opassign(T_PLUS, ap, num(4), line);
		t = mk_binop(T_MINUS, t, num(4), line);
		n = new_node(N_CAST, line);
		n->lhs = t;
		n->ty = ptr_to(ty);
		return mk_deref(n, line);
	}
	last = assign();
	expect(T_RPAREN, "')'");
	if (!cur_variadic)
		die_at(line, "va_start in a function that is not variadic");
	if (tg->bits == 64) {
		n = new_node(N_VASTART, line);
		n->lhs = decay(ap);
		n->ival = 8 * cur_ngp;
		n->op = 48 + 16 * cur_nfp;
		n->offset = 16 + 8 * cur_nstack;
		n->label = cur_va_off;
		n->ty = ty_int;
		return n;
	}
	t = new_node(N_ADDR, line);
	t->lhs = last;
	t->ty = ptr_to(last->ty);
	n = new_node(N_CAST, line);
	n->lhs = t;
	n->ty = ptr_to(ty_char);
	t = new_node(N_ASSIGN, line);
	t->lhs = ap;
	t->rhs = mk_binop(T_PLUS, n, num(4), line);
	t->ty = ap->ty;
	return t;
}

static struct node *generic_sel(void)
{
	struct node *ctrl;
	struct node *result;
	struct node *dflt;
	struct node *e;
	struct type *ct;
	struct type *at;
	int line;

	line = cur->line;
	advance();
	expect(T_LPAREN, "'('");
	ctrl = decay(assign());
	ct = type_unqual(ctrl->ty);
	if (ct->kind == TY_FUNC)
		ct = ptr_to(ct);
	expect(T_COMMA, "','");
	result = NULL;
	dflt = NULL;
	for (;;) {
		if (accept(T_KW_DEFAULT)) {
			expect(T_COLON, "':'");
			e = assign();
			if (dflt)
				die_at(line, "duplicate default in _Generic");
			dflt = e;
		} else {
			at = type_name();
			expect(T_COLON, "':'");
			e = assign();
			if (type_compat(ct, at)) {
				if (result)
					die_at(line, "multiple _Generic associations match");
				result = e;
			}
		}
		if (!accept(T_COMMA))
			break;
	}
	expect(T_RPAREN, "')'");
	if (!result)
		result = dflt;
	if (!result)
		die_at(line, "no _Generic association matches the controlling expression");
	return result;
}

static struct node *primary(void)
{
	struct sym *f;
    struct node *n;
    struct sym *s;

    if (cur->kind == T_KW_GENERIC)
        return generic_sel();
    if (cur->kind == T_NUM) {
        n = num_lit(cur);
        advance();
        return n;
    }
    if (cur->kind == T_FNUM) {
        if (tg->bits != 64)
            die_at(cur->line, "floating point needs -m64");
        n = fp_lit(cur);
        advance();
        return n;
    }
    if (cur->kind == T_STR) {
        n = add_string(cur);
        advance();
        return n;
    }
    if (cur->kind == T_LPAREN) {
        advance();
        n = expr();
        expect(T_RPAREN, "')'");
        return n;
    }
    if (cur->kind == T_IDENT) {
        if (cur[1].kind == T_LPAREN && is_builtin(cur->text))
            return builtin_va();
        s = lookup(cur->text);
        if (!s && cur_fn && (strcmp(cur->text, "__func__") == 0 || strcmp(cur->text, "__FUNCTION__") == 0 || strcmp(cur->text, "__PRETTY_FUNCTION__") == 0)) {
            struct token ft[2];
            struct token *save;

            ft[0].kind = T_STR;
            ft[0].text = cur_fn;
            ft[0].len = (int)strlen(cur_fn);
            ft[0].line = cur->line;
            ft[1].kind = T_EOF;
            save = cur;
            n = add_string(ft);
            cur = save;
            advance();
            return n;
        }
        if (cur[1].kind == T_LPAREN && (!s || s->kind == S_FUNC))
            return call();
        if (!s && (f = find_func(cur->text))) {
            note_ref(f);
            n = new_node(N_FUNCADDR, cur->line);
            n->name = f->name;
            n->ty = ptr_to(func_of(f->ty));
            n->is_extern = !f->is_static && f->is_extern;
            advance();
            return n;
        }
        if (!s)
            die_at(cur->line, "undeclared identifier '%s'",
                   cur->text);
        if (s->kind == S_FUNC) {
            note_ref(find_func(s->name));
            n = new_node(N_FUNCADDR, cur->line);
            n->name = s->name;
            n->ty = ptr_to(func_of(s->ty));
            n->is_extern = !s->is_static && s->is_extern;
            advance();
            return n;
        }
        if (s->kind == S_ENUM) {
            n = num(s->ival);
            advance();
            return n;
        }
        if (s->kind != S_LOCAL && s->kind != S_GLOBAL)
            die_at(cur->line, "'%s' is not a variable", cur->text);
        if (s->kind == S_LOCAL && s->is_vla) {
            n = new_node(N_DEREF, cur->line);
            n->lhs = slot_node(s->offset, ptr_to(s->ty->base), cur->line);
            n->ty = s->ty;
            advance();
            return n;
        }
        n = new_node(s->kind == S_LOCAL ? N_VAR : N_GVAR, cur->line);
        n->name = s->label ? s->label : s->name;
        n->offset = s->offset;
        n->ty = s->ty;
        if (s->kind == S_GLOBAL)
            n->ival = s->is_tls;
        if (s->kind == S_GLOBAL)
            /* under -fPIC, a non-static global may be copy-relocated by
             * the executable that loads this .so, so even code in the
             * same file that defines it must go through the GOT to see
             * the executable's copy rather than its own; only file-local
             * (static) data can be addressed directly */
            n->is_extern = !s->is_static;
        advance();
        return n;
    }
    die_at(cur->line, "expected expression (at token kind %d '%s', after '%s')", (int)cur->kind, cur->text ? cur->text : "", cur > tok_base && cur[-1].text ? cur[-1].text : "");
    return NULL;
}

static struct node *mk_binop(int op, struct node *l, struct node *r, int line);

static struct node *bf_unit(struct node *bf)
{
	struct node *u;

	u = new_node(N_MEMBER, bf->line);
	*u = *bf;
	u->ival = 0;
	u->label = 0;
	u->next = NULL;
	return u;
}

static struct node *bf_assign(struct node *bf, struct node *val, int line)
{
	unsigned long mask;
	struct node *keep;
	struct node *ins;
	struct node *n;

	mask = bf->ival >= 64 ? ~0UL : ((1UL << bf->ival) - 1);
	keep = mk_binop(T_AMP, bf_unit(bf), num((long)~(mask << bf->label)), line);
	ins = mk_binop(T_SHL, mk_binop(T_AMP, val, num((long)mask), line),
		       num(bf->label), line);
	n = new_node(N_ASSIGN, line);
	n->lhs = bf_unit(bf);
	n->rhs = mk_binop(T_PIPE, keep, ins, line);
	n->ty = bf->ty;
	return n;
}

static int side_effect_free(struct node *n)
{
	if (!n)
		return 1;
	switch (n->kind) {
	case N_NUM:
	case N_VAR:
	case N_GVAR:
		return 1;
	case N_MEMBER:
	case N_DEREF:
	case N_CAST:
	case N_ADDR:
		return side_effect_free(n->lhs);
	case N_BINOP:
		return side_effect_free(n->lhs) && side_effect_free(n->rhs);
	default:
		return 0;
	}
}

static struct node *mk_opassign(int op, struct node *lhs, struct node *rhs,
				int line)
{
	if (lhs->ty->is_atomic)
		die_at(line, "read-modify-write on _Atomic objects is not supported (__STDC_NO_ATOMICS__)");
	struct node *n;

	if (lhs->kind == N_MEMBER && lhs->ival)
		return bf_assign(lhs, mk_binop(op, lhs, rhs, line), line);
	if (!is_lvalue(lhs) || !is_scalar(lhs->ty))
		die_at(line, "invalid assignment target");
	rhs = decay(rhs);
	if (is_fp(lhs->ty)) {
		if (op != T_PLUS && op != T_MINUS && op != T_STAR && op != T_SLASH)
			die_at(line, "invalid operands to floating-point operator");
		rhs = conv(rhs, lhs->ty);
	} else if (is_fp(rhs->ty)) {
		if (!side_effect_free(lhs))
			die_at(line, "unsupported compound assignment");
		n = new_node(N_ASSIGN, line);
		n->lhs = lhs;
		n->rhs = conv(mk_binop(op, lhs, rhs, line), lhs->ty);
		n->ty = lhs->ty;
		return n;
	}
	if (is_ptr(lhs->ty) && (op == T_PLUS || op == T_MINUS))
		rhs = scale(rhs, lhs->ty);
	n = new_node(N_OPASSIGN, line);
	n->op = op;
	n->lhs = lhs;
	n->rhs = rhs;
	n->ty = lhs->ty;
	return n;
}

static struct member *find_member(struct type *t, const char *name, int *extra)
{
	struct member *m;
	struct member *r;
	int sub;

	for (m = t->members; m; m = m->next) {
		if (m->name) {
			if (strcmp(m->name, name) == 0)
				return m;
		} else if (m->ty->kind == TY_STRUCT) {
			sub = 0;
			r = find_member(m->ty, name, &sub);
			if (r) {
				*extra += m->offset + sub;
				return r;
			}
		}
	}
	return NULL;
}

static struct node *member_of(struct node *base, int line)
{
	struct node *n;
	struct member *m;
	int extra;

	if (base->ty->kind != TY_STRUCT)
		die_at(line, "member access on non-struct");
	if (cur->kind != T_IDENT)
		die_at(cur->line, "expected member name");
	extra = 0;
	m = find_member(base->ty, cur->text, &extra);
	if (!m)
		die_at(cur->line, "no member named '%s'", cur->text);
	advance();
	n = new_node(N_MEMBER, line);
	n->lhs = base;
	n->offset = m->offset + extra;
	n->ty = m->ty;
	n->ival = m->bit_width;
	n->label = m->bit_shift;
	return n;
}

static struct node *postfix_ops(struct node *n)
{
	struct node *idx;
	int line;

	for (;;) {
		line = cur->line;
		if (cur->kind == T_LPAREN) {
			n = indirect_call(n, line);
			continue;
		}
		if (cur->kind == T_DOT) {
			advance();
			n = member_of(n, line);
			continue;
		}
		if (cur->kind == T_ARROW) {
			advance();
			n = member_of(mk_deref(n, line), line);
			continue;
		}
		if (cur->kind == T_INC || cur->kind == T_DEC) {
			idx = mk_opassign(cur->kind == T_INC ? T_PLUS : T_MINUS,
					  n, num(1), line);
			if (idx->kind == N_OPASSIGN)
				idx->kind = N_POSTINC;
			advance();
			n = idx;
			continue;
		}
		if (cur->kind != T_LBRACKET)
			return n;
		advance();
		idx = expr();
		expect(T_RBRACKET, "']'");
		n = mk_deref(mk_binop(T_PLUS, n, idx, line), line);
	}
}

static struct node *postfix(void)
{
	return postfix_ops(primary());
}

static struct node *cast_expr(void)
{
	struct node *n;
	struct type *t;
	int line;

	if (cur->kind == T_LPAREN && token_is_type(cur + 1)) {
		line = cur->line;
		advance();
		t = type_name();
		expect(T_RPAREN, "')'");
		if (cur->kind == T_LBRACE)
			return postfix_ops(compound_literal(t, line));
		n = new_node(N_CAST, line);
		n->lhs = decay(cast_expr());
		if (t->kind != TY_VOID && (!is_scalar(n->lhs->ty) || !is_scalar(t)))
			die_at(line, "invalid cast");
		n->ty = t;
		return n;
	}
	return unary();
}

static struct node *unary(void)
{
	struct node *n;
	struct node *o;
	struct type *t;
	enum tok_kind k;
	int line;

	line = cur->line;
	switch (cur->kind) {
	case T_MINUS:
		advance();
		o = decay(cast_expr());
		if (!is_integer(o->ty) && !is_fp(o->ty))
			die_at(line, "invalid operand to unary '-'");
		n = new_node(N_NEG, line);
		n->lhs = o;
		n->ty = promote(o->ty);
		return n;
	case T_PLUS:
		advance();
		o = decay(cast_expr());
		if (!is_integer(o->ty) && !is_fp(o->ty))
			die_at(line, "invalid operand to unary '+'");
		return o;
	case T_TILDE:
		advance();
		o = decay(cast_expr());
		if (!is_integer(o->ty))
			die_at(line, "invalid operand to '~'");
		n = new_node(N_BNOT, line);
		n->lhs = o;
		n->ty = promote(o->ty);
		return n;
	case T_INC:
	case T_DEC:
		k = cur->kind;
		advance();
		o = unary();
		return mk_opassign(k == T_INC ? T_PLUS : T_MINUS,
				   o, num(1), line);
	case T_BANG:
		advance();
		n = new_node(N_NOT, line);
		n->lhs = decay(cast_expr());
		if (!is_scalar(n->lhs->ty))
			die_at(line, "invalid operand to '!'");
		n->ty = ty_int;
		return n;
	case T_STAR:
		advance();
		return mk_deref(cast_expr(), line);
	case T_AMP:
		advance();
		o = cast_expr();
		if (o->kind == N_FUNCADDR)
			return o;
		if (!is_lvalue(o))
			die_at(line, "cannot take the address of this expression");
		n = new_node(N_ADDR, line);
		n->lhs = o;
		n->ty = ptr_to(o->ty);
		return n;
	case T_KW_SIZEOF:
		advance();
		if (cur->kind == T_LPAREN && token_is_type(cur + 1)) {
			advance();
			t = type_name();
			expect(T_RPAREN, "')'");
		} else {
			t = unary()->ty;
		}
		if (t->is_vla) {
			n = mk_binop(T_STAR, t->vla_len, num(t->base->size), line);
			n->ty = ty_ulong;
			return n;
		}
		if (t->kind == TY_VOID || t->size == 0)
			die_at(line, "sizeof applied to an incomplete type (kind %d size %d, after %s)", (int)t->kind, (int)t->size, cur > tok_base && cur[-1].text ? cur[-1].text : "?");
		n = num(t->size);
		n->ty = ty_ulong;
		return n;
	case T_KW_ALIGNOF:
		advance();
		if (cur->kind == T_LPAREN && token_is_type(cur + 1)) {
			advance();
			t = type_name();
			expect(T_RPAREN, "')'");
		} else {
			t = unary()->ty;
		}
		if (t->kind == TY_VOID || t->kind == TY_FUNC)
			die_at(line, "_Alignof applied to an invalid type");
		n = num(t->align);
		n->ty = ty_ulong;
		return n;
	default:
		return postfix();
	}
}

static int prec_of(enum tok_kind k)
{
	switch (k) {
	case T_OROR: return 1;
	case T_ANDAND: return 2;
	case T_PIPE: return 3;
	case T_CARET: return 4;
	case T_AMP: return 5;
	case T_EQ: case T_NE: return 6;
	case T_LT: case T_GT: case T_LE: case T_GE: return 7;
	case T_SHL: case T_SHR: return 8;
	case T_PLUS: case T_MINUS: return 9;
	case T_STAR: case T_SLASH: case T_PERCENT: return 10;
	default: return 0;
	}
}

static struct node *binary(int min_prec)
{
	struct node *lhs;
	struct node *rhs;
	struct node *n;
	enum tok_kind op;
	int p;
	int line;

	lhs = cast_expr();
	for (;;) {
		p = prec_of(cur->kind);
		if (p == 0 || p < min_prec)
			return lhs;
		op = cur->kind;
		line = cur->line;
		advance();
		rhs = binary(p + 1);
		if (op == T_ANDAND || op == T_OROR) {
			n = new_node(op == T_ANDAND ? N_AND : N_OR, line);
			n->lhs = decay(lhs);
			n->rhs = decay(rhs);
			if (!is_scalar(n->lhs->ty) || !is_scalar(n->rhs->ty))
				die_at(line, "invalid operands to logical operator");
			n->ty = ty_int;
			lhs = n;
		} else {
			lhs = mk_binop(op, lhs, rhs, line);
		}
	}
}

static int assign_op(enum tok_kind k)
{
	switch (k) {
	case T_ADDASSIGN: return T_PLUS;
	case T_SUBASSIGN: return T_MINUS;
	case T_MULASSIGN: return T_STAR;
	case T_DIVASSIGN: return T_SLASH;
	case T_MODASSIGN: return T_PERCENT;
	case T_ANDASSIGN: return T_AMP;
	case T_ORASSIGN: return T_PIPE;
	case T_XORASSIGN: return T_CARET;
	case T_SHLASSIGN: return T_SHL;
	case T_SHRASSIGN: return T_SHR;
	default: return 0;
	}
}

static struct node *cond(void)
{
	struct node *c;
	struct node *n;
	struct node *a;
	struct node *b;

	c = binary(1);
	if (cur->kind != T_QUESTION)
		return c;
	n = new_node(N_COND, cur->line);
	advance();
	a = decay(expr());
	expect(T_COLON, "':'");
	b = decay(cond());
	n->lhs = decay(c);
	n->rhs = a;
	n->body = b;
	if (is_ptr(a->ty))
		n->ty = a->ty;
	else if (is_ptr(b->ty))
		n->ty = b->ty;
	else
		n->ty = common_type(a->ty, b->ty);
	if (is_fp(n->ty)) {
		n->rhs = conv(a, n->ty);
		n->body = conv(b, n->ty);
	}
	return n;
}

static struct node *assign(void)
{
	struct node *lhs;
	struct node *n;
	int line;
	int op;

	lhs = cond();
	if (assign_op(cur->kind)) {
		line = cur->line;
		op = assign_op(cur->kind);
		advance();
		return mk_opassign(op, lhs, assign(), line);
	}
	if (cur->kind != T_ASSIGN)
		return lhs;
	line = cur->line;
	if (!is_lvalue(lhs) || lhs->ty->kind == TY_ARRAY)
		die_at(line, "invalid assignment target");
	advance();
	if (lhs->kind == N_MEMBER && lhs->ival)
		return bf_assign(lhs, decay(assign()), line);
	n = new_node(N_ASSIGN, line);
	n->lhs = lhs;
	n->rhs = decay(assign());
	if (lhs->ty->kind == TY_STRUCT) {
		if (n->rhs->ty != lhs->ty)
			die_at(line, "incompatible struct assignment");
	} else if (!is_scalar(n->rhs->ty))
		die_at(line, "invalid assignment value");
	else
		n->rhs = conv(n->rhs, lhs->ty);
	n->ty = lhs->ty;
	return n;
}

static struct node *expr(void)
{
	struct node *n;
	struct node *c;

	n = assign();
	while (cur->kind == T_COMMA) {
		c = new_node(N_COMMA, cur->line);
		advance();
		c->lhs = n;
		c->rhs = decay(assign());
		c->ty = c->rhs->ty;
		n = c;
	}
	return n;
}

static struct node *cond_expr(void)
{
	struct node *n;

	n = decay(expr());
	if (!is_scalar(n->ty))
		die_at(n->line, "scalar value required");
	return n;
}

static struct node *block(void)
{
	struct node *n;
	struct node head;
	struct node *tail;
	struct sym *saved;
	struct sym *saved_start;

	n = new_node(N_BLOCK, cur->line);
	cur++;
	saved = syms;
	saved_start = scope_start;
	scope_start = syms;
	head.next = NULL;
	tail = &head;
	while (!accept(T_RBRACE)) {
		if (cur->kind == T_EOF)
			die_at(cur->line, "expected '}'");
		tail->next = stmt();
		tail = tail->next;
	}
	syms = saved;
	scope_start = saved_start;
	n->body = head.next;
	return n;
}

static struct node *var_node(struct sym *s, int line)
{
	struct node *n;

	n = new_node(N_VAR, line);
	n->name = s->name;
	n->offset = s->offset;
	n->ty = s->ty;
	return n;
}

static struct node *elem_lvalue(struct node *arr, long i, int line)
{
	struct node *idx;

	idx = new_node(N_NUM, line);
	idx->ival = i;
	idx->ty = ty_int;
	return mk_deref(mk_binop(T_PLUS, arr, idx, line), line);
}

static struct node *assign_stmt(struct node *lhs, struct node *rhs, int line)
{
	struct node *a;
	struct node *st;

	a = new_node(N_ASSIGN, line);
	a->lhs = lhs;
	a->rhs = rhs;
	a->ty = lhs->ty;
	st = new_node(N_EXPR_STMT, line);
	st->lhs = a;
	return st;
}

struct init_ctx {
	int global;
	struct sym *s;
	struct node *head;
	struct node *tail;
	struct node *pending;
	int line;
};

static long init_val(struct init_ctx *c, struct type *ty, int off);
static void init_bitfield(struct init_ctx *c, struct member *m, int off);

static struct node *init_lvalue(struct init_ctx *c, struct type *ty, int off)
{
	struct member m;

	memset(&m, 0, sizeof m);
	m.offset = off;
	m.ty = ty;
	return member_lvalue(var_node(c->s, c->line), &m, c->line);
}

static void init_emit(struct init_ctx *c, struct node *lhs, struct node *rhs)
{
	struct node *a;

	a = new_node(N_ASSIGN, c->line);
	a->lhs = lhs;
	a->rhs = is_scalar(lhs->ty) ? conv(rhs, lhs->ty) : rhs;
	a->ty = lhs->ty;
	a->next = NULL;
	if (c->tail)
		c->tail->next = a;
	else
		c->head = a;
	c->tail = a;
}

static void init_zero(struct init_ctx *c, int size)
{
	int off;
	int w;
	struct type *ty;

	off = 0;
	while (off < size) {
		if (size - off >= ty_long->size) {
			ty = ty_long;
		} else if (size - off >= 4) {
			ty = ty_int;
		} else if (size - off >= 2) {
			ty = ty_short;
		} else {
			ty = ty_char;
		}
		w = ty->size;
		init_emit(c, init_lvalue(c, ty, off), num(0));
		off += w;
	}
}

static long init_string(struct init_ctx *c, struct type *ty, int off)
{
	struct node *str;
	struct node *e;
	struct type *et;
	long i;
	long n;
	long v;
	int esz;
	int k;

	str = add_string(cur);
	advance();
	et = ty->base;
	esz = str->ty->base->size;
	n = str->ival + 1;
	if (ty->len >= 0 && n > ty->len)
		n = ty->len;
	for (i = 0; i < n; i++) {
		if (i == str->ival) {
			v = 0;
		} else if (esz == 1) {
			v = (signed char)str->text[i];
		} else {
			v = 0;
			for (k = esz - 1; k >= 0; k--)
				v = (v << 8) | (unsigned char)str->text[i * esz + k];
		}
		e = num(v);
		e->ty = et;
		if (c->global)
			init_add(e, off + (int)(i * esz));
		else
			init_emit(c, init_lvalue(c, et, off + (int)(i * esz)), e);
	}
	return str->ival + 1;
}

static void init_designated(struct init_ctx *c, struct type *ty, int off,
			    struct member **nextm, long *nexti)
{
	struct member *m;
	struct type *t2;
	struct member *bfm;
	int o2;
	int extra;
	long idx;

	bfm = NULL;
	extra = 0;
	if (cur->kind == T_DOT) {
		advance();
		if (cur->kind != T_IDENT || ty->kind != TY_STRUCT)
			die_at(cur->line, "bad designator");
		extra = 0;
		m = find_member(ty, cur->text, &extra);
		if (!m)
			die_at(cur->line, "no member named '%s'", cur->text);
		advance();
		t2 = m->ty;
		o2 = off + m->offset + extra;
		if (m->bit_width)
			bfm = m;
		if (nextm)
			*nextm = ty->is_union ? NULL : m->next;
	} else {
		advance();
		idx = const_eval(cond());
		expect(T_RBRACKET, "']'");
		if (ty->kind != TY_ARRAY)
			die_at(cur->line, "array designator on non-array");
		t2 = ty->base;
		o2 = off + (int)idx * t2->size;
		if (nexti)
			*nexti = idx + 1;
	}
	if (cur->kind == T_DOT || cur->kind == T_LBRACKET) {
		init_designated(c, t2, o2, NULL, NULL);
	} else if (bfm) {
		expect(T_ASSIGN, "'='");
		init_bitfield(c, bfm, off + extra);
	} else {
		expect(T_ASSIGN, "'='");
		init_val(c, t2, o2);
	}
}

static void init_bitfield(struct init_ctx *c, struct member *m, int off)
{
	struct node *e;
	struct node *lv;
	struct node *it;
	unsigned long mask;
	unsigned long v;

	mask = m->bit_width >= 64 ? ~0UL : ((1UL << m->bit_width) - 1);
	if (c->global) {
		v = (unsigned long)const_eval(decay(cond())) & mask;
		for (it = init_head; it; it = it->next)
			if (it->offset == off + m->offset
			    && it->ty->size == m->ty->size)
				break;
		if (!it) {
			it = num(0);
			it->ty = m->ty;
			init_add(it, off + m->offset);
		}
		it->ival |= (long)(v << m->bit_shift);
		return;
	}
	if (c->pending) {
		e = c->pending;
		c->pending = NULL;
	} else {
		e = decay(assign());
	}
	lv = init_lvalue(c, m->ty, off + m->offset);
	lv->ival = m->bit_width;
	lv->label = m->bit_shift;
	e = bf_assign(lv, e, c->line);
	e->next = NULL;
	if (c->tail)
		c->tail->next = e;
	else
		c->head = e;
	c->tail = e;
}

static void init_struct(struct init_ctx *c, struct type *ty, int off,
			int elided)
{
	struct member *m;

	m = ty->members;
	for (;;) {
		if (cur->kind == T_RBRACE)
			break;
		if (cur->kind == T_DOT) {
			if (elided)
				break;
			init_designated(c, ty, off, &m, NULL);
		} else {
			while (m && !m->name && m->bit_width)
				m = m->next;
			if (!m) {
				if (elided)
					break;
				die_at(cur->line, "too many initializers");
			}
			if (m->bit_width)
				init_bitfield(c, m, off);
			else
				init_val(c, m->ty, off + m->offset);
			m = ty->is_union ? NULL : m->next;
		}
		if (cur->kind != T_COMMA)
			break;
		if (elided && !m)
			break;
		advance();
	}
}

static long init_array(struct init_ctx *c, struct type *ty, int off,
		       int elided)
{
	long i;
	long max;

	i = 0;
	max = 0;
	for (;;) {
		if (cur->kind == T_RBRACE)
			break;
		if (cur->kind == T_LBRACKET) {
			if (elided)
				break;
			init_designated(c, ty, off, NULL, &i);
		} else {
			if (ty->len >= 0 && i >= ty->len) {
				if (elided)
					break;
				die_at(cur->line, "too many initializers");
			}
			init_val(c, ty->base, off + (int)i * ty->base->size);
			i++;
		}
		if (i > max)
			max = i;
		if (cur->kind != T_COMMA)
			break;
		if (elided && ty->len >= 0 && i >= ty->len)
			break;
		advance();
	}
	return max;
}

static long init_val(struct init_ctx *c, struct type *ty, int off)
{
	struct node *e;
	struct node *b;
	long o;
	long n;

	n = 0;
	if (ty->kind == TY_ARRAY && str_init_fits(ty->base)) {
		if (cur->kind == T_STR)
			return init_string(c, ty, off);
		if (cur->kind == T_LBRACE) {
			advance();
			n = init_string(c, ty, off);
			advance();
			return n;
		}
	}
	if (cur->kind == T_LBRACE) {
		advance();
		if (ty->kind == TY_STRUCT) {
			init_struct(c, ty, off, 0);
		} else if (ty->kind == TY_ARRAY) {
			n = init_array(c, ty, off, 0);
		} else {
			init_val(c, ty, off);
			accept(T_COMMA);
		}
		expect(T_RBRACE, "'}'");
		return n;
	}
	if (ty->kind == TY_STRUCT) {
		if (!c->global && !c->pending) {
			e = decay(assign());
			if (e->ty == ty) {
				init_emit(c, init_lvalue(c, ty, off), e);
				return 0;
			}
			c->pending = e;
		}
		init_struct(c, ty, off, 1);
		return 0;
	}
	if (ty->kind == TY_ARRAY)
		return init_array(c, ty, off, 1);
	if (c->global) {
		e = decay(cond());
		if (sym_addr(e, &b, &o)) {
			e = sym_ref(b, o, c->line);
		} else if (is_fp(ty) || is_fp(e->ty)) {
			double dv;

			if (!fp_eval(e, &dv))
				die_at(c->line, "constant expression required");
			if (is_fp(ty)) {
				e = num(0);
				e->ty = ty;
				e->ival = ty->kind == TY_FLOAT ? fbits(dv) : dbits(dv);
			} else {
				e = num((long)dv);
				e->ty = ty;
			}
		} else {
			e = num(const_eval(e));
			e->ty = ty;
		}
		init_add(e, off);
	} else {
		if (c->pending) {
			e = c->pending;
			c->pending = NULL;
		} else {
			e = decay(assign());
		}
		init_emit(c, init_lvalue(c, ty, off), e);
	}
	return 0;
}

static void init_sort(void)
{
	struct node *it;
	struct node *sorted;
	struct node *nx;
	struct node **pp;
	int ok;

	ok = 1;
	for (it = init_head; it && it->next; it = it->next)
		if (it->next->offset <= it->offset)
			ok = 0;
	if (ok)
		return;
	sorted = NULL;
	for (it = init_head; it; it = nx) {
		nx = it->next;
		for (pp = &sorted; *pp && (*pp)->offset <= it->offset;
		     pp = &(*pp)->next)
			;
		it->next = *pp;
		*pp = it;
	}
	for (it = sorted; it && it->next; ) {
		if (it->next->offset == it->offset)
			it->next = it->next->next;
		else
			it = it->next;
	}
	init_head = sorted;
	init_tail = NULL;
	for (it = sorted; it; it = it->next)
		init_tail = it;
}

static long init_global(struct type *ty, int off, int line)
{
	struct init_ctx c;
	long n;

	memset(&c, 0, sizeof c);
	c.global = 1;
	c.line = line;
	n = init_val(&c, ty, off);
	init_sort();
	return n;
}

static struct node *local_init_chain(struct sym *s, int line);

static struct node *local_init(struct sym *s, int line)
{
	struct node *blk;
	struct node *st;
	struct node *a;
	struct node head;
	struct node *t;

	blk = new_node(N_BLOCK, line);
	head.next = NULL;
	t = &head;
	for (a = local_init_chain(s, line); a; ) {
		struct node *nx = a->next;

		a->next = NULL;
		st = new_node(N_EXPR_STMT, line);
		st->lhs = a;
		t->next = st;
		t = st;
		a = nx;
	}
	blk->body = head.next;
	return blk;
}

static struct node *compound_literal(struct type *ty, int line)
{
	struct sym *s;
	struct node *chain;
	struct node *e;
	struct node *c;
	char *nm;

	nm = xalloc(24);
	sprintf(nm, ".cl%d", nstmp++);
	s = add_sym(nm, S_LOCAL, line,
		    (ty->kind == TY_ARRAY && ty->len < 0) ? 0 : alloc_local(ty),
		    ty);
	chain = local_init_chain(s, line);
	e = NULL;
	while (chain) {
		struct node *nx = chain->next;

		chain->next = NULL;
		if (e) {
			c = new_node(N_COMMA, line);
			c->lhs = e;
			c->rhs = chain;
			c->ty = chain->ty;
			e = c;
		} else {
			e = chain;
		}
		chain = nx;
	}
	c = new_node(N_COMMA, line);
	c->lhs = e;
	c->rhs = var_node(s, line);
	c->ty = s->ty;
	if (!e)
		return c->rhs;
	return c;
}

static struct node *local_init_chain(struct sym *s, int line)
{
	struct init_ctx c;
	struct token *save;
	struct type *ty;
	long n;

	ty = s->ty;
	memset(&c, 0, sizeof c);
	c.s = s;
	c.line = line;
	if (ty->kind == TY_ARRAY && ty->len < 0) {
		save = cur;
		n = init_val(&c, ty, 0);
		cur = save;
		s->ty = array_of(ty->base, n);
		s->offset = alloc_local(s->ty);
		ty = s->ty;
		memset(&c, 0, sizeof c);
		c.s = s;
		c.line = line;
	}
	if (cur->kind == T_LBRACE || cur->kind == T_STR)
		init_zero(&c, ty->size);
	init_val(&c, ty, 0);
	return c.head;
}

static struct node *slot_node(int off, struct type *ty, int line)
{
	struct node *n;

	n = new_node(N_VAR, line);
	n->name = ".vla";
	n->offset = off;
	n->ty = ty;
	return n;
}

static struct node *vla_decl(char *name, struct type *ty, int line)
{
	struct sym *s;
	struct node *blk;
	struct node *st;
	struct node *as;
	struct node *al;
	struct node *rec;
	char *nm;
	int lenoff;
	int saveoff;
	int ptroff;

	nm = xalloc(24);
	sprintf(nm, ".vlen%d", nvla++);
	lenoff = alloc_local(ty_long);
	add_sym(nm, S_LOCAL, line, lenoff, ty_long);
	saveoff = alloc_local(ty_long);
	ptroff = alloc_local(ptr_to(ty->base));
	blk = new_node(N_BLOCK, line);
	as = new_node(N_ASSIGN, line);
	as->lhs = slot_node(lenoff, ty_long, line);
	as->rhs = ty->vla_len;
	as->ty = ty_long;
	st = new_node(N_EXPR_STMT, line);
	st->lhs = as;
	al = new_node(N_VLA, line);
	al->offset = ptroff;
	al->label = saveoff;
	al->lhs = mk_binop(T_STAR, slot_node(lenoff, ty_long, line),
			   num(ty->base->size), line);
	al->lhs->ty = ty_long;
	st->next = al;
	blk->body = st;
	ty->vla_len = slot_node(lenoff, ty_long, line);
	rec = new_node(N_VAR, line);
	rec->offset = saveoff;
	rec->next = vsave_head;
	vsave_head = rec;
	s = add_sym(name, S_LOCAL, line, ptroff, ty);
	s->is_vla = 1;
	return blk;
}

static struct node *local_decl(void)
{
	struct node *blk;
	struct node *n;
	struct node head;
	struct node *t;
	struct sym *s;
	struct type *base;
	struct type *ty;
	char *name;
	int storage;
	int line;
	int declal;

	line = cur->line;
	storage = 0;
	base = specifiers(&storage);
	if (!base)
		die_at(line, "expected type");
	declal = g_alignas;
	blk = new_node(N_BLOCK, line);
	head.next = NULL;
	t = &head;
	if (accept(T_SEMI))
		return blk;
	for (;;) {
		ty = declarator(base, &name);
		if (!name)
			die_at(line, "expected variable name");
		if (has_vla(ty)) {
			if ((storage & 7) || ty->kind != TY_ARRAY
			    || !ty->is_vla || ty->vla_len == NULL)
				die_at(line, "unsupported use of a variable length array");
			if (cur->kind == T_ASSIGN)
				die_at(line, "variable length array cannot be initialized");
			n = vla_decl(name, ty, line);
			t->next = n;
			t = n;
			if (!accept(T_COMMA))
				break;
			continue;
		}
		if (storage & 1) {
			add_typedef(name, line, ty);
			if (!accept(T_COMMA))
				break;
			continue;
		}
		if (ty->kind == TY_FUNC) {
			declare_func(name, ty, line, (storage & 2) != 0);
			if (!accept(T_COMMA))
				break;
			continue;
		}
		if (storage & 4) {
			if (!lookup(name)) {
				s = add_sym(name, S_GLOBAL, line, 0, ty);
				s->is_extern = 1;
				s->is_tls = (storage & 16) != 0;
			}
			if (!accept(T_COMMA))
				break;
			continue;
		}
		if (ty->kind == TY_VOID)
			die_at(line, "variable '%s' has type void", name);
		if (storage & 2) {
			char *lbl;

			lbl = xalloc(24);
			sprintf(lbl, ".LS%d", nstatic++);
			g_decl_align = declal;
			g_decl_tls = (storage & 16) != 0;
			global_var(lbl, ty, 2, line);
			{
				struct sym *gs = lookup(lbl);
				if (gs && gs->ty)
					ty = gs->ty;
			}
			s = add_sym(name, S_GLOBAL, line, 0, ty);
			s->label = lbl;
			s->is_tls = (storage & 16) != 0;
			if (!accept(T_COMMA))
				break;
			continue;
		}
		if (ty->kind == TY_ARRAY && ty->len < 0 && cur->kind != T_ASSIGN)
			die_at(line, "array size missing for '%s'", name);
		s = add_sym(name, S_LOCAL, line,
			    ty->len < 0 ? 0 : alloc_local_al(ty, declal), ty);
		if (accept(T_ASSIGN)) {
			if (ty->kind == TY_ARRAY || ty->kind == TY_STRUCT) {
				n = local_init(s, line);
				t->next = n;
				t = n;
				if (!accept(T_COMMA))
					break;
				continue;
			}
			n = new_node(N_DECL, line);
			n->offset = s->offset;
			n->ty = ty;
			if (accept(T_LBRACE)) {
				n->rhs = decay(assign());
				accept(T_COMMA);
				expect(T_RBRACE, "'}'");
			} else {
				n->rhs = decay(assign());
			}
			if (!is_scalar(n->rhs->ty))
				die_at(line, "invalid initializer");
			n->rhs = conv(n->rhs, ty);
			t->next = n;
			t = n;
		}
		if (!accept(T_COMMA))
			break;
	}
	expect(T_SEMI, "';'");
	blk->body = head.next;
	return blk;
}

static struct node *stmt(void)
{
	struct node *n;
	struct node *c;
	struct node *fdecl;
	struct sym *fsaved;
	struct sym *fsaved_start;

	if (cur->kind == T_LBRACE)
		return block();
	if (accept(T_SEMI)) {
		n = new_node(N_BLOCK, cur->line);
		return n;
	}
	if (accept(T_KW_IF)) {
		n = new_node(N_IF, cur->line);
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		n->rhs = stmt();
		if (accept(T_KW_ELSE))
			n->body = stmt();
		return n;
	}
	if (accept(T_KW_WHILE)) {
		n = new_node(N_WHILE, cur->line);
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		return n;
	}
	if (accept(T_KW_DO)) {
		n = new_node(N_DO, cur->line);
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		expect(T_KW_WHILE, "'while'");
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		expect(T_SEMI, "';'");
		return n;
	}
	if (accept(T_KW_FOR)) {
		n = new_node(N_FOR, cur->line);
		expect(T_LPAREN, "'('");
		fdecl = NULL;
		if (token_is_type(cur)) {
			fsaved = syms;
			fsaved_start = scope_start;
			scope_start = syms;
			fdecl = local_decl();
		} else if (!accept(T_SEMI)) {
			n->init = expr();
			expect(T_SEMI, "';'");
		}
		if (!accept(T_SEMI)) {
			n->lhs = cond_expr();
			expect(T_SEMI, "';'");
		}
		if (!accept(T_RPAREN)) {
			n->step = expr();
			expect(T_RPAREN, "')'");
		}
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		if (fdecl) {
			syms = fsaved;
			scope_start = fsaved_start;
			fdecl->next = n;
			c = new_node(N_BLOCK, n->line);
			c->body = fdecl;
			return c;
		}
		return n;
	}
	if (cur->kind == T_KW_SWITCH) {
		advance();
		n = new_node(N_SWITCH, cur->line);
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		c = cur_switch;
		cur_switch = n;
		brk_depth++;
		n->rhs = stmt();
		brk_depth--;
		cur_switch = c;
		return n;
	}
	if (cur->kind == T_KW_CASE || cur->kind == T_KW_DEFAULT) {
		if (!cur_switch)
			die_at(cur->line, "case outside switch");
		n = new_node(N_CASE, cur->line);
		if (cur->kind == T_KW_DEFAULT) {
			advance();
			n->op = 1;
			cur_switch->init = n;
		} else {
			advance();
			n->ival = const_eval(cond());
			if (!cur_switch->cases) {
				cur_switch->cases = n;
			} else {
				c = cur_switch->cases;
				while (c->cnext)
					c = c->cnext;
				c->cnext = n;
			}
		}
		expect(T_COLON, "':'");
		n->lhs = cur->kind == T_RBRACE ? new_node(N_BLOCK, cur->line)
		    : stmt();
		return n;
	}
	if (cur->kind == T_KW_GOTO) {
		advance();
		n = new_node(N_GOTO, cur->line);
		if (cur->kind != T_IDENT)
			die_at(cur->line, "expected label");
		n->name = cur->text;
		advance();
		expect(T_SEMI, "';'");
		return n;
	}
	if (cur->kind == T_IDENT && cur[1].kind == T_COLON) {
		n = new_node(N_LABEL, cur->line);
		n->name = cur->text;
		advance();
		advance();
		skip_attrs();
		n->lhs = cur->kind == T_RBRACE ? new_node(N_BLOCK, cur->line)
		    : stmt();
		return n;
	}
	if (cur->kind == T_KW_BREAK || cur->kind == T_KW_CONTINUE) {
		if (cur->kind == T_KW_BREAK && !brk_depth)
			die_at(cur->line, "break outside loop or switch");
		if (cur->kind == T_KW_CONTINUE && !cont_depth)
			die_at(cur->line, "continue outside loop");
		n = new_node(cur->kind == T_KW_BREAK ? N_BREAK : N_CONTINUE,
			     cur->line);
		cur++;
		expect(T_SEMI, "';'");
		return n;
	}
	if (accept(T_KW_RETURN)) {
		n = new_node(N_RETURN, cur->line);
		if (cur_ret_sym && cur->kind != T_SEMI) {
			struct node *e;
			struct node *as;
			struct node *st;

			e = decay(expr());
			if (e->ty != cur_ret_ty)
				die_at(n->line, "incompatible struct return value");
			as = new_node(N_ASSIGN, n->line);
			as->lhs = mk_deref(var_node(cur_ret_sym, n->line), n->line);
			as->rhs = e;
			as->ty = e->ty;
			st = new_node(N_EXPR_STMT, n->line);
			st->lhs = as;
			st->next = n;
			expect(T_SEMI, "';'");
			e = new_node(N_BLOCK, n->line);
			e->body = st;
			return e;
		}
		if (cur->kind != T_SEMI) {
			n->lhs = decay(expr());
			if (n->lhs->ty->kind == TY_VOID && cur_fn_ret && cur_fn_ret->kind == TY_VOID) {
				struct node *st = new_node(N_EXPR_STMT, n->line);
				struct node *blk = new_node(N_BLOCK, n->line);

				st->lhs = n->lhs;
				st->next = n;
				n->lhs = NULL;
				expect(T_SEMI, "';'");
				blk->body = st;
				return blk;
			}
			if (!is_scalar(n->lhs->ty))
				die_at(n->line, "invalid return value");
			if (cur_fn_ret && cur_fn_ret->kind != TY_STRUCT)
				n->lhs = conv(n->lhs, cur_fn_ret);
		}
		expect(T_SEMI, "';'");
		return n;
	}
	if (cur->kind == T_KW_STATIC_ASSERT) {
		static_assert_decl();
		return new_node(N_BLOCK, cur->line);
	}
	if (token_is_type(cur))
		return local_decl();
	n = new_node(N_EXPR_STMT, cur->line);
	n->lhs = expr();
	expect(T_SEMI, "';'");
	return n;
}

static struct param *parse_params(int *nparams, int *variadic)
{
    struct param head;
    struct param *t;
    struct param *p;
    struct type *base;
    struct type *ty;
    char *name;
    int storage;

    head.next = NULL;
    t = &head;
    *nparams = 0;
    *variadic = 0;
    in_params++;
    expect(T_LPAREN, "'('");
    if (cur->kind == T_RPAREN) {
        *nparams = -1;
    } else if (cur->kind == T_KW_VOID && cur[1].kind == T_RPAREN) {
        advance();
    } else {
        for (;;) {
            if (accept(T_ELLIPSIS)) {
                *variadic = 1;
                break;
            }
            storage = 0;
            base = specifiers(&storage);
            if (!base)
                die_at(cur->line, "expected parameter type");
            ty = declarator(base, &name);
            if (ty->kind == TY_ARRAY)
                ty = ptr_to(ty->base);
            else if (ty->kind == TY_FUNC)
                ty = ptr_to(ty);
            p = xalloc(sizeof *p);
            p->name = name;
            p->ty = ty;
            t->next = p;
            t = p;
            (*nparams)++;
            if (!accept(T_COMMA))
                break;
        }
    }
    expect(T_RPAREN, "')'");
    in_params--;
    return head.next;
}

static void declare_func(char *name, struct type *ft, int line, int is_static)
{
	if (ft->base->kind == TY_ARRAY || ft->base->kind == TY_FUNC)
		die_at(line, "function cannot return an array or function");
	struct sym *fs;

	add_func(name, ft->base, ft->variadic ? -1 : ft->nparams);
	fs = find_func(name);
	if (fs && (ft->nparams >= 0 || !fs->fty))
		fs->fty = ft;
	if (fs && is_static)
		fs->is_static = 1;
}

static struct sym *declare_param(struct node **pt, const char *name,
				 struct type *ty, int idx, int line)
{
	struct node *p;

	p = new_node(N_DECL, line);
	if (tg->bits == 32) {
		p->offset = 8 + 4 * idx;
	} else if (is_fp(ty) ? pfp < 8 : pgp < 6) {
		frame = align_to(frame + 8, 8);
		p->offset = -frame;
		if (is_fp(ty))
			pfp++;
		else
			pgp++;
	} else {
		p->offset = 16 + 8 * pstack++;
	}
	p->ty = ty;
	(*pt)->next = p;
	*pt = p;
	return add_sym((char *)name, S_LOCAL, line, p->offset, ty);
}

static struct node *function(struct type *ft, char *name, int line)
{
	struct node *fn;
	struct node phead;
	struct node *pt;
	struct node head;
	struct node *tail;
	struct param *pr;
	struct type *ret;
	struct sym *gsave;
	int nparams;
	int variadic;
	int nsp;
	char *sp_name[32];
	struct type *sp_ty[32];
	struct sym *sp_ptr[32];
	int k;

	ret = ft->base;
	nparams = ft->nparams;
	variadic = ft->variadic;
	declare_func(name, ft, line, cur_static);
	find_func(name)->is_extern = 0;
	cur_fn_ret = ret;
	pgp = 0;
	pfp = 0;
	pstack = 0;
	fn = new_node(N_FUNC, line);
	fn->name = name;
	fn->ty = ret;
	fn->op = cur_static || find_func(name)->is_static;
	cur_fn = name;
	ref_from = find_func(name);
	gsave = syms;
	scope_start = syms;
	frame = 0;
	brk_depth = 0;
	cont_depth = 0;
	cur_switch = NULL;
	phead.next = NULL;
	pt = &phead;
	nparams = nparams < 0 ? 0 : nparams;
	{
		int idx;
		char *pn;

		idx = 0;
		nsp = 0;
		cur_ret_sym = NULL;
		cur_ret_ty = NULL;
		if (ret->kind == TY_STRUCT) {
			cur_ret_sym = declare_param(&pt, ".ret", ptr_to(ret), idx++,
						    line);
			cur_ret_ty = ret;
		}
		for (pr = ft->params; pr; pr = pr->next) {
			if (!pr->name)
				die_at(line, "parameter name omitted");
			if (pr->ty->kind == TY_VOID)
				die_at(line, "parameter has type void");
			if (pr->ty->kind == TY_STRUCT && nsp < 32) {
				pn = xalloc(strlen(pr->name) + 4);
				sprintf(pn, ".p%s", pr->name);
				sp_name[nsp] = pr->name;
				sp_ty[nsp] = pr->ty;
				sp_ptr[nsp++] = declare_param(&pt, pn,
							      ptr_to(pr->ty), idx++,
							      line);
			} else {
				declare_param(&pt, pr->name, pr->ty, idx++, line);
			}
		}
		nparams = idx;
	}
	if (cur->kind != T_LBRACE)
		die_at(cur->line, "expected '{'");
	cur_variadic = variadic;
	cur_nparams = nparams;
	cur_ngp = pgp;
	cur_nfp = pfp;
	cur_nstack = pstack;
	vsave_head = NULL;
	cur_va_off = 0;
	if (variadic && tg->bits == 64) {
		frame = align_to(frame + 176, 8);
		cur_va_off = -frame;
		fn->label = cur_va_off;
	}
	head.next = NULL;
	tail = &head;
	cur++;
	for (k = 0; k < nsp; k++) {
		struct sym *ls;
		struct node *as;
		struct node *st;

		ls = add_sym(sp_name[k], S_LOCAL, line, alloc_local(sp_ty[k]),
			     sp_ty[k]);
		as = new_node(N_ASSIGN, line);
		as->lhs = var_node(ls, line);
		as->rhs = mk_deref(var_node(sp_ptr[k], line), line);
		as->ty = sp_ty[k];
		st = new_node(N_EXPR_STMT, line);
		st->lhs = as;
		tail->next = st;
		tail = st;
	}
	while (!accept(T_RBRACE)) {
		if (cur->kind == T_EOF)
			die_at(cur->line, "expected '}'");
		tail->next = stmt();
		tail = tail->next;
	}
	cur_ret_sym = NULL;
	cur_ret_ty = NULL;
	cur_variadic = 0;
	fn->body = head.next;
	while (vsave_head) {
		struct node *vz;

		vz = assign_stmt(slot_node(vsave_head->offset, ty_long, line),
				 num(0), line);
		vz->next = fn->body;
		fn->body = vz;
		vsave_head = vsave_head->next;
	}
	ref_from = NULL;
	fn->lhs = phead.next;
	fn->ival = nparams;
	fn->offset = (frame + 15) & ~15;
	syms = gsave;
	scope_start = NULL;
	return fn;
}

struct node *parse_unit(struct token *toks)
{
	struct node head;
	struct node *tail;
	struct node *n;
	struct type *base;
	struct type *ty;
	char *name;
	int line;
	int storage;
	int pal;

	cur = toks;
	tok_base = toks;
	head.next = NULL;
	tail = &head;
	ty_valist = tg->bits == 64 ? array_of(ty_long, 3) : ptr_to(ty_char);
	add_sym("va_list", S_TYPEDEF, 0, 0, ty_valist);
	add_sym("__builtin_va_list", S_TYPEDEF, 0, 0, ty_valist);
#ifdef NIRCC_GCC_COMPAT
	add_func("__builtin_bswap16", ty_ushort, -1);
	add_func("__builtin_bswap32", ty_uint, -1);
	add_func("__builtin_bswap64", ty_ulong, -1);
	add_func("__builtin_expect", ty_long, -1);
	add_func("__builtin_strlen", ty_ulong, -1);
	add_func("__builtin_clz", ty_int, -1);
	add_func("__builtin_clzl", ty_int, -1);
	add_func("__builtin_clzll", ty_int, -1);
	add_func("__builtin_ctz", ty_int, -1);
	add_func("__builtin_ctzl", ty_int, -1);
	add_func("__builtin_ctzll", ty_int, -1);
	add_func("__builtin_popcount", ty_int, -1);
	add_func("__builtin_popcountl", ty_int, -1);
	add_func("__builtin_huge_val", ty_double, -1);
	add_func("__builtin_inf", ty_double, -1);
	add_func("__builtin_isnan", ty_int, -1);
	add_func("__builtin_isinf", ty_int, -1);
	add_func("__builtin_isfinite", ty_int, -1);
	add_func("__builtin_fabs", ty_double, -1);
	add_func("__builtin_memcpy", ty_long, -1);
	add_func("__builtin_memmove", ty_long, -1);
	add_func("__builtin_memset", ty_long, -1);
	add_func("__builtin_memcmp", ty_int, -1);
	add_func("__builtin_strcmp", ty_int, -1);
	add_func("__builtin_strncmp", ty_int, -1);
	add_func("__builtin_strcpy", ty_long, -1);
	add_func("__builtin_abs", ty_int, -1);
#endif
	while (cur->kind != T_EOF) {
		line = cur->line;
		storage = 0;
		attr_weak = 0;
		if (accept(T_SEMI))
			continue;
		if (cur->kind == T_KW_STATIC_ASSERT) {
			static_assert_decl();
			continue;
		}
		if (cur->kind == T_KW_ASM) {
			advance();
			expect(T_LPAREN, "'('");
			if (cur->kind != T_STR || cur->text[0])
				die_at(line, "file-scope asm is not supported");
			advance();
			expect(T_RPAREN, "')'");
			expect(T_SEMI, "';'");
			continue;
		}
		base = specifiers(&storage);
		if (!base)
			die_at(line, "expected type");
		pal = g_alignas;
		if (accept(T_SEMI))
			continue;
		for (;;) {
			ty = declarator(base, &name);
			if (!name)
				die_at(line, "expected identifier");
			if (storage & 1) {
				add_typedef(name, line, ty);
			} else if (ty->kind == TY_FUNC) {
				if (cur->kind == T_LBRACE) {
					cur_static = (storage & 2) != 0;
					{
					int weak = attr_weak;
					n = function(ty, name, line);
					n->is_extern = weak || ((storage & 8) && !(storage & 6));
					}
					tail->next = n;
					tail = tail->next;
					break;
				}
				declare_func(name, ty, line, (storage & 2) != 0);
			} else {
				g_decl_align = pal;
				g_decl_tls = (storage & 16) != 0;
				global_var(name, ty, storage, line);
			}
			if (!accept(T_COMMA)) {
				expect(T_SEMI, "';'");
				break;
			}
		}
	}
	return head.next;
}
