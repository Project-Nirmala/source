#include "as.h"

int mode = 64;
int intel_syntax;
int noprefix;

#define NREGMAX 320

static struct regdef regs[NREGMAX];
static int nregs;
static int reg_ready;

static void add_reg(const char *name, int cls, int num)
{
	regs[nregs].name = xstrdup(name);
	regs[nregs].cls = cls;
	regs[nregs].num = num;
	nregs++;
}

static void reg_init(void)
{
	static const char *r64[] = { "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi" };
	static const char *r32[] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi" };
	static const char *r16[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di" };
	static const char *r8[] = { "al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil" };
	static const char *r8h[] = { "ah", "ch", "dh", "bh" };
	static const char *seg[] = { "es", "cs", "ss", "ds", "fs", "gs" };
	char buf[16];
	int i;

	for (i = 0; i < 8; i++) {
		add_reg(r64[i], RC_R64, i);
		add_reg(r32[i], RC_R32, i);
		add_reg(r16[i], RC_R16, i);
		add_reg(r8[i], RC_R8, i);
	}
	for (i = 0; i < 4; i++)
		add_reg(r8h[i], RC_R8H, i + 4);
	for (i = 8; i < 16; i++) {
		sprintf(buf, "r%d", i);
		add_reg(buf, RC_R64, i);
		sprintf(buf, "r%dd", i);
		add_reg(buf, RC_R32, i);
		sprintf(buf, "r%dw", i);
		add_reg(buf, RC_R16, i);
		sprintf(buf, "r%db", i);
		add_reg(buf, RC_R8, i);
		sprintf(buf, "r%dl", i);
		add_reg(buf, RC_R8, i);
	}
	for (i = 0; i < 6; i++)
		add_reg(seg[i], RC_SEG, i);
	for (i = 0; i < 16; i++) {
		sprintf(buf, "cr%d", i);
		add_reg(buf, RC_CR, i);
		sprintf(buf, "dr%d", i);
		add_reg(buf, RC_DR, i);
		sprintf(buf, "xmm%d", i);
		add_reg(buf, RC_XMM, i);
		sprintf(buf, "ymm%d", i);
		add_reg(buf, RC_YMM, i);
	}
	for (i = 0; i < 8; i++) {
		sprintf(buf, "mm%d", i);
		add_reg(buf, RC_MM, i);
	}
	add_reg("rip", RC_RIP, 0);
	add_reg("eip", RC_RIP, 1);
	add_reg("riz", RC_RIZ, 0);
	add_reg("eiz", RC_RIZ, 1);
	reg_ready = 1;
}

const struct regdef *reg_lookup(const char *name, size_t len)
{
	char buf[16];
	size_t i;
	int k;

	if (!reg_ready)
		reg_init();
	if (len == 0 || len >= sizeof(buf))
		return NULL;
	for (i = 0; i < len; i++)
		buf[i] = (char)tolower((unsigned char)name[i]);
	buf[len] = 0;
	for (k = 0; k < nregs; k++)
		if (regs[k].name[0] == buf[0] && strcmp(regs[k].name, buf) == 0)
			return &regs[k];
	return NULL;
}

/* ---- operand parsing ---- */

static int at_end(const char *p)
{
	return *p == 0 || *p == ';' || *p == '#' || *p == '\n' ||
	       (p[0] == '/' && p[1] == '*');
}

/* parse a register name at *pp (after an optional '%'); fills op */
static int read_reg(const char **pp, struct operand *op, int need_pct)
{
	const char *p;
	const char *q;
	const struct regdef *r;

	p = *pp;
	if (*p == '%')
		p++;
	else if (need_pct)
		return 0;
	q = p;
	while (isalnum((unsigned char)*q))
		q++;
	if (q == p)
		return 0;
	r = reg_lookup(p, (size_t)(q - p));
	if (!r)
		return 0;
	if (mode == 32 && (r->cls == RC_R64 || r->cls == RC_RIP ||
	    (r->num >= 8 && r->cls != RC_MM && r->cls != RC_ST) ||
	    (r->cls == RC_R8 && r->num >= 4))) {
		err("register `%s' is not available in 32-bit mode", r->name);
	}
	op->regcls = r->cls;
	op->regnum = r->num;
	*pp = q;
	if (r->cls == RC_XMM && 0)
		return 0;
	return 1;
}

static int read_st(const char **pp, struct operand *op, int need_pct)
{
	const char *p;

	p = *pp;
	if (*p == '%')
		p++;
	else if (need_pct)
		return 0;
	if (!((p[0] == 's' || p[0] == 'S') && (p[1] == 't' || p[1] == 'T')) ||
	    isalnum((unsigned char)p[2]))
		return 0;
	p += 2;
	op->regcls = RC_ST;
	op->regnum = 0;
	if (*p == '(') {
		p++;
		skip_ws(&p);
		if (!isdigit((unsigned char)*p) || *p > '7') {
			err("bad x87 register number");
			return 0;
		}
		op->regnum = *p - '0';
		p++;
		skip_ws(&p);
		if (*p != ')') {
			err("missing ')' after x87 register");
			return 0;
		}
		p++;
	}
	*pp = p;
	return 1;
}

static void mem_defaults(struct operand *op)
{
	op->kind = OP_MEM;
	op->seg = -1;
	op->base = -1;
	op->index = -1;
	op->scale = 1;
}

static void set_base_index(struct operand *op, int is_index, int cls, int num, int scale)
{
	if (is_index) {
		op->index = num;
		op->indexcls = cls;
		op->scale = scale;
	} else {
		op->base = num;
		op->basecls = cls;
	}
}

static int parse_att_mem_regs(const char **pp, struct operand *op)
{
	const char *p;
	struct operand r;
	s64 sc;

	p = *pp;
	p++;
	skip_ws(&p);
	if (*p == '%') {
		memset(&r, 0, sizeof(r));
		if (!read_reg(&p, &r, 1)) {
			err("bad register in memory operand");
			return 0;
		}
		if (r.regcls == RC_RIP) {
			op->rip = 1;
		} else if (r.regcls != RC_R16 && r.regcls != RC_R32 && r.regcls != RC_R64) {
			err("invalid base register in memory operand");
			return 0;
		} else {
			set_base_index(op, 0, r.regcls, r.regnum, 1);
		}
		skip_ws(&p);
	}
	if (*p == ',') {
		p++;
		skip_ws(&p);
		if (*p == '%') {
			memset(&r, 0, sizeof(r));
			if (!read_reg(&p, &r, 1)) {
				err("bad index register");
				return 0;
			}
			skip_ws(&p);
			sc = 1;
			if (*p == ',') {
				p++;
				sc = parse_const_expr(&p);
				skip_ws(&p);
			}
			if (sc != 1 && sc != 2 && sc != 4 && sc != 8) {
				err("scale factor must be 1, 2, 4 or 8");
				return 0;
			}
			if (r.regcls == RC_RIZ) {
				op->scale = (int)sc;
			} else if (r.regcls != RC_R16 && r.regcls != RC_R32 && r.regcls != RC_R64) {
				err("invalid index register");
				return 0;
			} else {
				set_base_index(op, 1, r.regcls, r.regnum, (int)sc);
			}
		} else if (*p == ',') {
			/* (%base,,scale): index omitted */
			p++;
			parse_const_expr(&p);
			skip_ws(&p);
		}
	}
	if (*p != ')') {
		err("missing ')' in memory operand");
		return 0;
	}
	p++;
	*pp = p;
	return 1;
}

static int parse_att(const char **pp, struct operand *op)
{
	const char *p;
	struct operand r;
	int seg;

	p = *pp;
	skip_ws(&p);
	memset(op, 0, sizeof(*op));
	op->seg = -1;
	op->base = op->index = -1;
	op->scale = 1;
	if (*p == '*') {
		op->indirect = 1;
		p++;
		skip_ws(&p);
	}
	if (*p == '$') {
		p++;
		op->kind = OP_IMM;
		op->e = parse_expr(&p);
		*pp = p;
		return 1;
	}
	seg = -1;
	if (*p == '%') {
		memset(&r, 0, sizeof(r));
		if (read_st(&p, &r, 1)) {
			op->kind = OP_REG;
			op->regcls = RC_ST;
			op->regnum = r.regnum;
			*pp = p;
			return 1;
		}
		memset(&r, 0, sizeof(r));
		if (!read_reg(&p, &r, 1)) {
			err("bad register name near `%.12s'", p);
			return 0;
		}
		skip_ws(&p);
		if (r.regcls == RC_SEG && *p == ':') {
			seg = r.regnum;
			p++;
			skip_ws(&p);
		} else {
			op->kind = OP_REG;
			op->regcls = r.regcls;
			op->regnum = r.regnum;
			*pp = p;
			return 1;
		}
	}
	mem_defaults(op);
	op->seg = seg;
	op->scale = 1;
	if (*p == '(' && (p[1] == '%' || p[1] == ',' || (p[1] == ' ' && p[2] == '%'))) {
		op->e = NULL;
	} else {
		op->e = parse_expr(&p);
		op->hasdisp = 1;
		{
			struct val v;

			if (op->e->op == N_SYM)
				op->spec = op->e->spec;
			else if (eval_node(op->e, 0, &v))
				op->spec = v.spec;
		}
	}
	skip_ws(&p);
	if (*p == '(') {
		if (!parse_att_mem_regs(&p, op))
			return 0;
	}
	*pp = p;
	return 1;
}

/* ---- Intel syntax ---- */

static const struct { const char *kw; int size; } isizes[] = {
	{ "byte", 8 }, { "word", 16 }, { "dword", 32 }, { "qword", 64 },
	{ "tbyte", 80 }, { "tword", 80 }, { "xmmword", 128 }, { "oword", 128 },
	{ "ymmword", 256 }, { "fword", 48 }
};

static int kw_at(const char *p, const char *kw)
{
	size_t n;

	n = strlen(kw);
	if (strncasecmp(p, kw, n) != 0)
		return 0;
	return !is_ident_char((unsigned char)p[n]);
}

static int parse_intel_bracket(const char **pp, struct operand *op)
{
	const char *p;
	struct operand r;
	struct node *disp;
	struct node *t;
	int neg;
	int have;
	s64 sc;

	p = *pp;
	p++;
	disp = NULL;
	neg = 0;
	have = 0;
	for (;;) {
		skip_ws(&p);
		if (*p == '+') {
			neg = 0;
			p++;
			skip_ws(&p);
		} else if (*p == '-') {
			neg = 1;
			p++;
			skip_ws(&p);
		}
		if (*p == ']') {
			p++;
			break;
		}
		if (!*p) {
			err("missing ']' in memory operand");
			return 0;
		}
		memset(&r, 0, sizeof(r));
		if (isdigit((unsigned char)*p)) {
			const char *q;
			char *end;
			long n;

			q = p;
			n = strtol(p, &end, 0);
			q = end;
			while (*q == ' ')
				q++;
			if (*q == '*') {
				const char *q2;

				q2 = q + 1;
				while (*q2 == ' ')
					q2++;
				if (read_reg(&q2, &r, 0) && (r.regcls == RC_R16 || r.regcls == RC_R32 ||
							      r.regcls == RC_R64)) {
					set_base_index(op, 1, r.regcls, r.regnum, (int)n);
					p = q2;
					continue;
				}
			}
		}
		if ((isalpha((unsigned char)*p) || *p == '%') && read_reg(&p, &r, 0)) {
			skip_ws(&p);
			if (r.regcls == RC_RIP) {
				op->rip = 1;
			} else if (r.regcls == RC_RIZ) {
				/* ignored */
			} else if (r.regcls != RC_R16 && r.regcls != RC_R32 && r.regcls != RC_R64) {
				err("invalid register in memory operand");
				return 0;
			} else if (*p == '*') {
				struct node *sn;

				p++;
				sn = parse_expr_term(&p);
				if (!node_const(sn, &sc)) {
					err("scale must be constant");
					sc = 1;
				}
				set_base_index(op, 1, r.regcls, r.regnum, (int)sc);
			} else if (op->base < 0 && !neg) {
				set_base_index(op, 0, r.regcls, r.regnum, 1);
			} else {
				set_base_index(op, 1, r.regcls, r.regnum, 1);
			}
			have = 1;
			continue;
		}
		t = parse_expr_term(&p);
		if (neg)
			t = node_bin(N_SUB, node_num(0), t);
		disp = disp ? node_bin(N_ADD, disp, t) : t;
		have = 1;
	}
	(void)have;
	if (disp) {
		op->e = op->e ? node_bin(N_ADD, op->e, disp) : disp;
		op->hasdisp = 1;
	}
	*pp = p;
	return 1;
}

static int parse_intel(const char **pp, struct operand *op)
{
	const char *p;
	struct operand r;
	size_t i;
	int size;
	int is_offset;
	int seg;
	struct node *e;

	p = *pp;
	skip_ws(&p);
	memset(op, 0, sizeof(*op));
	op->seg = -1;
	op->base = op->index = -1;
	op->scale = 1;
	size = 0;
	is_offset = 0;
	for (;;) {
		skip_ws(&p);
		for (i = 0; i < sizeof(isizes) / sizeof(isizes[0]); i++) {
			if (kw_at(p, isizes[i].kw)) {
				size = isizes[i].size;
				p += strlen(isizes[i].kw);
				skip_ws(&p);
				if (kw_at(p, "ptr"))
					p += 3;
				break;
			}
		}
		if (i < sizeof(isizes) / sizeof(isizes[0]))
			continue;
		if (kw_at(p, "offset")) {
			is_offset = 1;
			p += 6;
			continue;
		}
		if (kw_at(p, "flat") && p[4] == ':') {
			p += 5;
			continue;
		}
		if (kw_at(p, "short") || kw_at(p, "near")) {
			p += p[0] == 's' || p[0] == 'S' ? 5 : 4;
			skip_ws(&p);
			if (kw_at(p, "ptr"))
				p += 3;
			continue;
		}
		break;
	}
	op->size = size;
	seg = -1;
	memset(&r, 0, sizeof(r));
	if ((isalpha((unsigned char)*p) || *p == '%') && read_st(&p, &r, 0)) {
		op->kind = OP_REG;
		op->regcls = RC_ST;
		op->regnum = r.regnum;
		*pp = p;
		return 1;
	}
	memset(&r, 0, sizeof(r));
	if ((isalpha((unsigned char)*p) || *p == '%') && !is_offset) {
		const char *save;

		save = p;
		if (read_reg(&p, &r, 0)) {
			skip_ws(&p);
			if (r.regcls == RC_SEG && *p == ':') {
				seg = r.regnum;
				p++;
				skip_ws(&p);
			} else {
				op->kind = OP_REG;
				op->regcls = r.regcls;
				op->regnum = r.regnum;
				*pp = p;
				return 1;
			}
		} else {
			p = save;
		}
	}
	if (*p == '[') {
		mem_defaults(op);
		op->seg = seg;
		op->size = size;
		if (!parse_intel_bracket(&p, op))
			return 0;
		skip_ws(&p);
		while (*p == '[') {
			if (!parse_intel_bracket(&p, op))
				return 0;
			skip_ws(&p);
		}
		*pp = p;
		return 1;
	}
	e = parse_expr(&p);
	skip_ws(&p);
	if (*p == '[') {
		mem_defaults(op);
		op->seg = seg;
		op->size = size;
		op->e = e;
		op->hasdisp = 1;
		if (!parse_intel_bracket(&p, op))
			return 0;
		*pp = p;
		return 1;
	}
	*pp = p;
	{
		s64 c;

		if (seg < 0 && (is_offset || node_const(e, &c))) {
			op->kind = OP_IMM;
			op->e = e;
			return 1;
		}
	}
	mem_defaults(op);
	op->seg = seg;
	op->size = size;
	op->e = e;
	op->hasdisp = 1;
	if (e->op == N_SYM)
		op->spec = e->spec;
	return 1;
}

int parse_operand(const char **pp, struct operand *op)
{
	if (intel_syntax)
		return parse_intel(pp, op);
	return parse_att(pp, op);
}

int parse_operands(const char **pp, struct operand *ops, int max)
{
	const char *p;
	int n;

	n = 0;
	p = *pp;
	skip_ws(&p);
	if (at_end(p)) {
		*pp = p;
		return 0;
	}
	for (;;) {
		if (n >= max) {
			err("too many operands");
			return -1;
		}
		if (!parse_operand(&p, &ops[n]))
			return -1;
		n++;
		skip_ws(&p);
		if (*p == ',') {
			p++;
			continue;
		}
		break;
	}
	*pp = p;
	return n;
}
