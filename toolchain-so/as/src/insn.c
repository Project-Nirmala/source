#include "insn.h"

int cc_by_name(const char *n);

struct efix {
	int off;
	int size;
	int pcrel;
	s64 adj;
	struct node *e;
	int rtype;
	int sign;
};

struct enc {
	unsigned char b[48];
	int n;
	struct efix fx[4];
	int nfx;
};

static const char *encerr;
static int lea_unsigned;

void insn_init(void)
{
	itab_build();
}

int is_prefix_word(const char *w)
{
	static const char *p[] = { "lock", "rep", "repe", "repz", "repne", "repnz",
		"data16", "addr32", "notrack", "bnd", "xacquire", "xrelease",
		"cs", "ds", "es", "fs", "gs", "ss" };
	size_t i;

	for (i = 0; i < sizeof(p) / sizeof(p[0]); i++)
		if (strcmp(w, p[i]) == 0)
			return 1;
	return 0;
}

/* ---- operand classification ---- */

static int gpr_size(const struct operand *o)
{
	if (o->kind != OP_REG)
		return 0;
	switch (o->regcls) {
	case RC_R8: case RC_R8H: return 8;
	case RC_R16: return 16;
	case RC_R32: return 32;
	case RC_R64: return 64;
	}
	return 0;
}

static int const_val(const struct operand *o, s64 *v)
{
	if (o->kind != OP_IMM)
		return 0;
	return node_const(o->e, v);
}

static int fits(s64 v, int osize, int tok)
{
	s64 lo;
	s64 hi;

	switch (tok) {
	case T_IB: return v >= -128 && v <= 255;
	case T_IW: return v >= -32768 && v <= 65535;
	case T_ID: return v >= -2147483648L && v <= 4294967295L;
	case T_IQ: return 1;
	case T_SB:
		if (osize == 16) {
			if (v >= -32768 && v <= 65535) {
				v = (s64)(short)(unsigned short)v;
			} else {
				if (v < -2147483648L || v > 4294967295L)
					return 0;
				v = (s64)(int)(u32)v;
			}
		} else if (osize == 32) {
			if (v < -2147483648L || v > 4294967295L)
				return 0;
			v = (s64)(int)(u32)v;
		}
		return v >= -128 && v <= 127;
	case T_IV:
	case T_IVQ:
		if (osize == 16) {
			lo = -32768; hi = 65535;
		} else if (osize == 32) {
			lo = -2147483648L; hi = 4294967295L;
		} else {
			if (tok == T_IVQ)
				return 1;
			lo = -2147483648L; hi = 2147483647L;
		}
		return v >= lo && v <= hi;
	}
	return 0;
}

static int sized_ok(const struct operand *o, int size)
{
	return o->size == 0 || o->size == size;
}

static int match_tok(int tok, const struct operand *o, int osize)
{
	s64 v;
	int rs;

	switch (tok) {
	case T_R8: case T_RR8:
		return o->kind == OP_REG && (o->regcls == RC_R8 || o->regcls == RC_R8H);
	case T_RM8:
		return (o->kind == OP_REG && (o->regcls == RC_R8 || o->regcls == RC_R8H)) ||
		       (o->kind == OP_MEM && sized_ok(o, 8));
	case T_R16: case T_RR16: return o->kind == OP_REG && o->regcls == RC_R16;
	case T_R32: case T_RR32: return o->kind == OP_REG && o->regcls == RC_R32;
	case T_R64: case T_RR64: return o->kind == OP_REG && o->regcls == RC_R64;
	case T_RM16:
		return (o->kind == OP_REG && o->regcls == RC_R16) ||
		       (o->kind == OP_MEM && sized_ok(o, 16));
	case T_RM32:
		return (o->kind == OP_REG && o->regcls == RC_R32) ||
		       (o->kind == OP_MEM && sized_ok(o, 32));
	case T_RM64:
		return (o->kind == OP_REG && o->regcls == RC_R64) ||
		       (o->kind == OP_MEM && sized_ok(o, 64));
	case T_RV: case T_RRV:
		return o->kind == OP_REG && gpr_size(o) == osize && osize != 8;
	case T_RRN:
		return o->kind == OP_REG && gpr_size(o) == mode && (mode == 32 || mode == 64);
	case T_RMV:
		if (o->kind == OP_REG)
			return gpr_size(o) == osize && osize != 8;
		return o->kind == OP_MEM && osize != 8 && sized_ok(o, osize);
	case T_M: return o->kind == OP_MEM;
	case T_M8: return o->kind == OP_MEM && sized_ok(o, 8);
	case T_M16: return o->kind == OP_MEM && sized_ok(o, 16);
	case T_M32: return o->kind == OP_MEM && sized_ok(o, 32);
	case T_M64: return o->kind == OP_MEM && sized_ok(o, 64);
	case T_M80: return o->kind == OP_MEM && sized_ok(o, 80);
	case T_M128: return o->kind == OP_MEM && sized_ok(o, 128);
	case T_M256: return o->kind == OP_MEM && sized_ok(o, 256);
	case T_IB: case T_IW: case T_ID: case T_IQ: case T_SB: case T_IV: case T_IVQ:
		if (o->kind != OP_IMM)
			return 0;
		if (const_val(o, &v)) {
			/* like GNU as, constants wider than the field are truncated */
			if (tok == T_IB || tok == T_IW || tok == T_ID)
				return 1;
			if ((tok == T_IV || tok == T_IVQ) && osize < 64)
				return 1;
			return fits(v, osize, tok);
		}
		if (tok == T_SB)
			return 0;
		return 1;
	case T_ONE:
		return const_val(o, &v) && v == 1;
	case T_AL: return o->kind == OP_REG && o->regcls == RC_R8 && o->regnum == 0;
	case T_CL: return o->kind == OP_REG && o->regcls == RC_R8 && o->regnum == 1;
	case T_DX: return o->kind == OP_REG && o->regcls == RC_R16 && o->regnum == 2;
	case T_AX: return o->kind == OP_REG && o->regcls == RC_R16 && o->regnum == 0;
	case T_AV:
		rs = gpr_size(o);
		return o->kind == OP_REG && rs == osize && osize != 8 && o->regnum == 0 &&
		       o->regcls != RC_R8H;
	case T_ST0: return o->kind == OP_REG && o->regcls == RC_ST && o->regnum == 0;
	case T_STI: return o->kind == OP_REG && o->regcls == RC_ST;
	case T_SREG: return o->kind == OP_REG && o->regcls == RC_SEG;
	case T_ES: case T_CS: case T_SS: case T_DS: case T_FS: case T_GS:
		return o->kind == OP_REG && o->regcls == RC_SEG && o->regnum == tok - T_ES;
	case T_CR: return o->kind == OP_REG && o->regcls == RC_CR;
	case T_DR: return o->kind == OP_REG && o->regcls == RC_DR;
	case T_MM: case T_MMR: return o->kind == OP_REG && o->regcls == RC_MM;
	case T_MMRM:
		return (o->kind == OP_REG && o->regcls == RC_MM) ||
		       (o->kind == OP_MEM && sized_ok(o, 64));
	case T_XMM: case T_XMMR: return o->kind == OP_REG && o->regcls == RC_XMM;
	case T_XMM0: return o->kind == OP_REG && o->regcls == RC_XMM && o->regnum == 0;
	case T_XMMRM:
		return (o->kind == OP_REG && o->regcls == RC_XMM) || o->kind == OP_MEM;
	case T_YMM: case T_YMMR: return o->kind == OP_REG && o->regcls == RC_YMM;
	case T_YMMRM:
		return (o->kind == OP_REG && o->regcls == RC_YMM) || o->kind == OP_MEM;
	case T_MOFFS:
		return o->kind == OP_MEM && o->base < 0 && o->index < 0 && !o->rip;
	}
	return 0;
}

static int is_regfield(int t)
{
	switch (t) {
	case T_R8: case T_R16: case T_R32: case T_R64: case T_RV: case T_SREG:
	case T_CR: case T_DR: case T_MM: case T_XMM: case T_YMM:
		return 1;
	}
	return 0;
}

static int is_rmfield(int t)
{
	switch (t) {
	case T_RM8: case T_RM16: case T_RM32: case T_RM64: case T_RMV:
	case T_RR8: case T_RR16: case T_RR32: case T_RR64: case T_RRV: case T_RRN:
	case T_M: case T_M8: case T_M16: case T_M32: case T_M64: case T_M80:
	case T_M128: case T_M256: case T_MMRM: case T_MMR: case T_XMMRM: case T_XMMR:
	case T_YMMRM: case T_YMMR:
		return 1;
	}
	return 0;
}

static int imm_size(int tok, int osize)
{
	switch (tok) {
	case T_IB: case T_SB: return 1;
	case T_IW: return 2;
	case T_ID: return 4;
	case T_IQ: return 8;
	case T_IV: return osize == 16 ? 2 : 4;
	case T_IVQ: return osize == 16 ? 2 : osize == 32 ? 4 : 8;
	}
	return 0;
}

static int is_imm_tok(int t)
{
	return t == T_IB || t == T_IW || t == T_ID || t == T_IQ || t == T_IV ||
	       t == T_IVQ || t == T_SB;
}

static int seg_prefix(int seg)
{
	static const unsigned char tab[6] = { 0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65 };

	return tab[seg];
}

/* ---- encoding ---- */

static void add_fix(struct enc *o, int off, int size, int pcrel, s64 adj,
		    struct node *e, int rtype, int sign)
{
	struct efix *f;

	f = &o->fx[o->nfx++];
	f->off = off;
	f->size = size;
	f->pcrel = pcrel;
	f->adj = adj;
	f->e = e;
	f->rtype = rtype;
	f->sign = sign;
}

static int got_relaxable(const struct ient *e)
{
	int o;

	if (e->nopc == 0)
		return 0;
	o = e->opc[0];
	if (o == 0x8b || o == 0x85 || (o < 0x40 && (o & 7) == 3))
		return 1;
	if (o == 0xff && e->modrm == 2 && (e->digit == 2 || e->digit == 4))
		return 1;
	return 0;
}

static int put_mem(struct enc *o, int regf, const struct operand *m, int immbytes,
		   const struct ient *ent, int rex_present)
{
	struct val v;
	int constd;
	s64 d;
	int mod;
	int rm;
	int need_sib;
	int sib;
	int base;
	int idx;
	int dpos;
	int sc;
	int sym_rtype;

	constd = 1;
	d = 0;
	if (m->e) {
		if (!eval_node(m->e, 0, &v)) {
			encerr = "bad displacement expression";
			return 0;
		}
		if (v.s1 || v.s2)
			constd = 0;
		else
			d = v.add;
	}
	sym_rtype = 0;
	if (!constd && m->spec == SP_GOTPCREL && ent && got_relaxable(ent) && m->rip)
		sym_rtype = rex_present ? 42 : 41;
	if (!constd && m->spec == SP_GOT && mode == 32 && ent && got_relaxable(ent) &&
	    m->base >= 0)
		sym_rtype = 43;
	if (m->rip) {
		if (mode != 64) {
			encerr = "RIP-relative addressing needs 64-bit mode";
			return 0;
		}
		if (m->base >= 0 || m->index >= 0) {
			encerr = "RIP-relative address cannot have base or index";
			return 0;
		}
		o->b[o->n++] = (unsigned char)(((regf & 7) << 3) | 5);
		dpos = o->n;
		memset(o->b + o->n, 0, 4);
		if (constd) {
			put_le(o->b + o->n, 4, (u64)d);
		} else {
			add_fix(o, dpos, 4, 2, -(4 + immbytes), m->e, sym_rtype, 0);
		}
		o->n += 4;
		return 1;
	}
	base = m->base;
	idx = m->index;
	if (idx == 4 && m->indexcls != RC_NONE && (idx & 15) == 4) {
		encerr = "%rsp cannot be used as an index register";
		return 0;
	}
	if (base < 0 && idx < 0) {
		if (mode == 64) {
			o->b[o->n++] = (unsigned char)(((regf & 7) << 3) | 4);
			o->b[o->n++] = 0x25;
		} else {
			o->b[o->n++] = (unsigned char)(((regf & 7) << 3) | 5);
		}
		dpos = o->n;
		memset(o->b + o->n, 0, 4);
		if (constd)
			put_le(o->b + o->n, 4, (u64)d);
		else
			add_fix(o, dpos, 4, 0, dpos, m->e, sym_rtype, mode == 64 && !lea_unsigned);
		o->n += 4;
		return 1;
	}
	sc = m->scale == 1 ? 0 : m->scale == 2 ? 1 : m->scale == 4 ? 2 : 3;
	if (base < 0) {
		o->b[o->n++] = (unsigned char)(((regf & 7) << 3) | 4);
		o->b[o->n++] = (unsigned char)((sc << 6) | ((idx & 7) << 3) | 5);
		dpos = o->n;
		memset(o->b + o->n, 0, 4);
		if (constd)
			put_le(o->b + o->n, 4, (u64)d);
		else
			add_fix(o, dpos, 4, 0, dpos, m->e, sym_rtype, mode == 64 && !lea_unsigned);
		o->n += 4;
		return 1;
	}
	need_sib = idx >= 0 || (base & 7) == 4;
	if (!constd)
		mod = 2;
	else if (d == 0 && (base & 7) != 5)
		mod = 0;
	else if (d >= -128 && d <= 127)
		mod = 1;
	else
		mod = 2;
	if (constd && (d < -2147483648L || d > 2147483647L)) {
		encerr = "displacement out of range";
		return 0;
	}
	rm = need_sib ? 4 : (base & 7);
	o->b[o->n++] = (unsigned char)((mod << 6) | ((regf & 7) << 3) | rm);
	if (need_sib) {
		sib = (sc << 6) | ((idx >= 0 ? (idx & 7) : 4) << 3) | (base & 7);
		o->b[o->n++] = (unsigned char)sib;
	}
	if (mod == 1) {
		o->b[o->n++] = (unsigned char)d;
	} else if (mod == 2) {
		dpos = o->n;
		memset(o->b + o->n, 0, 4);
		if (constd)
			put_le(o->b + o->n, 4, (u64)d);
		else
			add_fix(o, dpos, 4, 0, dpos, m->e, sym_rtype, mode == 64 && !lea_unsigned);
		o->n += 4;
	}
	return 1;
}

static int mem_addr_size(const struct operand *m)
{
	int cls;

	cls = m->base >= 0 ? m->basecls : (m->index >= 0 ? m->indexcls : RC_NONE);
	if (cls == RC_R64)
		return 64;
	if (cls == RC_R32)
		return 32;
	if (cls == RC_R16)
		return 16;
	return 0;
}

static int encode(const struct ient *e, const struct operand *ops, int nops, int osize,
		  const struct prefixes *pfx, struct enc *o)
{
	const struct operand *regop;
	const struct operand *rmop;
	const struct operand *plusop;
	const struct operand *memop;
	int i;
	int rex;
	int rexw;
	int force_rex;
	int no_rex_hi;
	int regf;
	int immbytes;
	int need66;
	int asz;
	int r8x;

	(void)nops;
	memset(o, 0, sizeof(*o));
	regop = rmop = plusop = memop = NULL;
	for (i = 0; i < e->nop; i++) {
		int t = e->tok[i];

		if (e->modrm == 1 && !regop && is_regfield(t))
			regop = &ops[i];
		if (e->modrm && !rmop && is_rmfield(t))
			rmop = &ops[i];
		if (ops[i].kind == OP_MEM && !memop)
			memop = &ops[i];
	}
	if (e->modrm == 3)
		regop = rmop = &ops[0];
	if (e->plusr >= 0 && e->nop > 0 && (e->tok[e->plusr] == T_R8 || e->tok[e->plusr] == T_R16 ||
	    e->tok[e->plusr] == T_R32 || e->tok[e->plusr] == T_R64 || e->tok[e->plusr] == T_RV))
		plusop = &ops[e->plusr];
	if (e->plusi) {
		for (i = 0; i < e->nop; i++)
			if (e->tok[i] == T_STI)
				plusop = &ops[i];
	}
	if (e->plusr >= 0 && e->nop > 0 && e->tok[e->plusr] == T_RV && e->nop == 2) {
		/* xchg av,rv: never use the accumulator itself */
		if (plusop && plusop->regnum == 0 && e->opc[0] == 0x90 && osize == 32 && mode == 64)
			return 0;
	}
	rexw = (e->flags & IF_W) || (e->hasv && osize == 64 && !(e->flags & IF_D64));
	rex = 0;
	force_rex = 0;
	no_rex_hi = 0;
	r8x = 0;
	for (i = 0; i < e->nop; i++) {
		const struct operand *x = &ops[i];

		if (x->kind == OP_REG) {
			if (x->regcls == RC_R8 && x->regnum >= 4 && x->regnum < 8)
				force_rex = 1;
			if (x->regcls == RC_R8H)
				no_rex_hi = 1;
			if (x->regnum >= 8 && x->regcls != RC_ST && x->regcls != RC_SEG)
				r8x = 1;
		}
	}
	(void)r8x;
	if (regop && regop->regnum >= 8 && regop->regcls != RC_SEG)
		rex |= 4;
	if (rmop && rmop->kind == OP_REG && rmop->regnum >= 8)
		rex |= 1;
	if (rmop && rmop->kind == OP_MEM) {
		if (rmop->index >= 8)
			rex |= 2;
		if (rmop->base >= 8)
			rex |= 1;
	}
	if (plusop && plusop->regnum >= 8 && plusop->regcls != RC_ST)
		rex |= 1;
	if (rexw)
		rex |= 8;
	if (rex)
		rex |= 0x40;
	else if (force_rex)
		rex = 0x40;
	if (rex && no_rex_hi) {
		encerr = "cannot use %ah/%bh/%ch/%dh with a REX prefix";
		return 0;
	}
	if (rex && mode == 32) {
		encerr = "REX prefix is not available in 32-bit mode";
		return 0;
	}
	asz = 0;
	if (memop && e->modrm) {
		asz = mem_addr_size(memop);
		if (asz == 16 || (mode == 32 && asz == 64)) {
			encerr = "unsupported addressing mode";
			return 0;
		}
	}
	/* legacy prefixes, in the order GNU as emits them */
	if (pfx->notrack)
		o->b[o->n++] = 0x3e;
	if (pfx->seg >= 0)
		o->b[o->n++] = (unsigned char)seg_prefix(pfx->seg);
	else if (memop && memop->seg >= 0)
		o->b[o->n++] = (unsigned char)seg_prefix(memop->seg);
	need66 = (e->hasv && osize == 16) || pfx->data16;
	if ((mode == 64 && asz == 32) || (mode == 32 && asz == 16) || pfx->addr32)
		o->b[o->n++] = 0x67;
	if (need66)
		o->b[o->n++] = 0x66;
	if (pfx->lock)
		o->b[o->n++] = 0xf0;
	if (pfx->repne || pfx->bnd || pfx->xacq)
		o->b[o->n++] = 0xf2;
	if (pfx->rep || pfx->xrel)
		o->b[o->n++] = 0xf3;
	for (i = 0; i < e->npfx; i++)
		o->b[o->n++] = e->pfx[i];
	if (rex)
		o->b[o->n++] = (unsigned char)rex;
	for (i = 0; i < e->nopc; i++) {
		int b = e->opc[i];

		if (i == e->nopc - 1) {
			if (e->plusr >= 0 && plusop && !e->plusi)
				b += plusop->regnum & 7;
			if (e->plusi && plusop)
				b += plusop->regnum & 7;
		}
		o->b[o->n++] = (unsigned char)b;
	}
	immbytes = 0;
	for (i = 0; i < e->nop; i++)
		if (is_imm_tok(e->tok[i]))
			immbytes += imm_size(e->tok[i], osize);
	lea_unsigned = strcmp(e->mn, "lea") == 0 && osize < 64;
	if (e->modrm) {
		regf = e->modrm == 2 ? e->digit : (regop ? regop->regnum : 0);
		if (!rmop) {
			encerr = "internal: no rm operand";
			return 0;
		}
		if (rmop->kind == OP_REG) {
			o->b[o->n++] = (unsigned char)(0xc0 | ((regf & 7) << 3) | (rmop->regnum & 7));
		} else if (!put_mem(o, regf, rmop, immbytes, e, rex != 0)) {
			return 0;
		}
	}
	for (i = 0; i < e->nop; i++) {
		int t = e->tok[i];
		const struct operand *x = &ops[i];

		if (t == T_MOFFS) {
			int sz;
			struct val v;
			s64 d;

			sz = (e->flags & IF_MOVABS) ? (mode == 64 ? 8 : 4) : 4;
			if (mode == 64 && !(e->flags & IF_MOVABS)) {
				encerr = "moffs needs movabs in 64-bit mode";
				return 0;
			}
			if (!eval_node(x->e, 0, &v)) {
				encerr = "bad address expression";
				return 0;
			}
			if (v.s1 || v.s2) {
				add_fix(o, o->n, sz, 0, o->n, x->e, 0, 0);
				d = 0;
			} else {
				d = v.add;
			}
			put_le(o->b + o->n, sz, (u64)d);
			o->n += sz;
			continue;
		}
		if (!is_imm_tok(t))
			continue;
		{
			int sz;
			s64 d;

			sz = imm_size(t, osize);
			if (const_val(x, &d)) {
				put_le(o->b + o->n, sz, (u64)d);
			} else {
				add_fix(o, o->n, sz, 0, o->n, x->e, 0,
					osize == 64 && sz == 4);
			}
			o->n += sz;
		}
	}
	if (e->trail)
		o->b[o->n++] = (unsigned char)(e->trail - 1);
	return 1;
}

/* ---- matching ---- */

static int entry_ok(const struct ient *e, const struct operand *ops, int nops, int osize)
{
	int i;

	if (e->nop != nops)
		return 0;
	if ((e->flags & IF_X32) && mode != 32)
		return 0;
	if ((e->flags & IF_X64) && mode != 64)
		return 0;
	if (e->hasv) {
		if (osize == 64 && mode != 64)
			return 0;
		if ((e->flags & IF_N16) && osize == 16)
			return 0;
		if ((e->flags & IF_D64) && osize != 16 && osize != mode)
			return 0;
	}
	for (i = 0; i < nops; i++)
		if (!match_tok(e->tok[i], &ops[i], osize))
			return 0;
	return 1;
}

static int first_reg_size(const struct operand *ops, int nops)
{
	int i;
	int s;

	for (i = 0; i < nops; i++) {
		s = gpr_size(&ops[i]);
		if (s >= 16)
			return s;
	}
	return 0;
}

/* distinct general register sizes (>= 16 bits) among the operands */
static int reg_sizes(const struct operand *ops, int nops, int *out)
{
	int i;
	int j;
	int n;
	int s;

	n = 0;
	for (i = 0; i < nops; i++) {
		s = gpr_size(&ops[i]);
		if (s < 16)
			continue;
		for (j = 0; j < n; j++)
			if (out[j] == s)
				break;
		if (j == n && n < 3)
			out[n++] = s;
	}
	return n;
}

static int try_name(const char *mn, int sfx, struct operand *ops, int nops,
		    const struct prefixes *pfx, struct enc *best, int *found_any)
{
	const struct ient *e;
	struct enc cur;
	int cands[3];
	int nc;
	int k;
	int bestlen;
	int osizes[4];
	int nos;
	int j;
	int regsz;
	int d32pref;

	bestlen = 1000;
	nos = 0;
	d32pref = 0;
	regsz = first_reg_size(ops, nops);
	for (e = itab_find(mn); e; e = e->next) {
		if (strcmp(e->mn, mn) != 0)
			continue;
		if (e->nop != nops)
			continue;
		*found_any = 1;
		if (e->hasv) {
			nc = 0;
			if (sfx) {
				cands[nc++] = sfx;
			} else if (e->flags & IF_D64) {
				cands[nc++] = regsz ? regsz : mode;
			} else if (e->flags & IF_D32) {
				cands[nc++] = regsz ? regsz : 32;
			} else if (regsz) {
				nc = reg_sizes(ops, nops, cands);
			} else {
				cands[nc++] = 32;
				cands[nc++] = 16;
				cands[nc++] = 64;
			}
		} else {
			if (sfx && e->native && e->native != sfx && !(e->flags & IF_NOSFX))
				continue;
			cands[0] = 0;
			nc = 1;
		}
		for (k = 0; k < nc; k++) {
			if (!entry_ok(e, ops, nops, cands[k]))
				continue;
			encerr = NULL;
			if (!encode(e, ops, nops, cands[k], pfx, &cur))
				continue;
			if (e->hasv) {
				for (j = 0; j < nos; j++)
					if (osizes[j] == cands[k])
						break;
				if (j == nos && nos < 4)
					osizes[nos++] = cands[k];
			}
			if (cur.n < bestlen) {
				bestlen = cur.n;
				*best = cur;
			}
		}
	}
	(void)d32pref;
	if (bestlen == 1000)
		return 0;
	if (nos > 1 && !sfx && !regsz) {
		encerr = "ambiguous operand size; add a b/w/l/q suffix";
		return -1;
	}
	return 1;
}

static void commit(const struct enc *o)
{
	struct frag *f;
	u64 base;
	int i;

	f = frag_data();
	base = f->len;
	emit_bytes(o->b, (size_t)o->n);
	for (i = 0; i < o->nfx; i++) {
		struct fixup *x;
		const struct efix *e = &o->fx[i];

		x = add_fixup_at(f, base + (u64)e->off, e->size, e->pcrel,
				 e->adj, e->e, e->rtype);
		x->sign = e->sign;
	}
}

/* ---- branches ---- */

static void put_prefixes(const struct prefixes *pfx)
{
	if (pfx->bnd)
		emit_byte(0xf2);
	if (pfx->notrack)
		emit_byte(0x3e);
}

static int is_direct_target(const struct operand *o)
{
	if (o->indirect)
		return 0;
	if (o->kind == OP_MEM)
		return o->base < 0 && o->index < 0 && !o->rip && o->e && o->seg < 0;
	if (o->kind == OP_IMM)
		return 1;
	return 0;
}

static int branch_insn(const char *mn, struct operand *ops, int nops, const struct prefixes *pfx)
{
	int cc;
	struct frag *f;
	int is_call;
	int is_jmp;
	struct node *t;

	is_call = strcmp(mn, "call") == 0 || strcmp(mn, "callq") == 0 ||
		  strcmp(mn, "calll") == 0;
	is_jmp = strcmp(mn, "jmp") == 0 || strcmp(mn, "jmpq") == 0 || strcmp(mn, "jmpl") == 0;
	cc = -1;
	if (mn[0] == 'j' && !is_jmp && strcmp(mn, "jcxz") != 0 && strcmp(mn, "jecxz") != 0 &&
	    strcmp(mn, "jrcxz") != 0)
		cc = cc_by_name(mn + 1);
	if (nops != 1)
		return 0;
	if (is_call || is_jmp || cc >= 0) {
		if (!is_direct_target(&ops[0]))
			return 0;
		t = ops[0].e;
		if (is_call) {
			struct fixup *x;

			put_prefixes(pfx);
			emit_byte(0xe8);
			x = add_fixup(4, 1, -4, t, mode == 64 ? 4 : 0);
			x->sign = 2;
			emit_int(4, 0);
			return 1;
		}
		f = frag_new(F_BRANCH);
		f->bk = is_jmp ? BK_JMP : BK_JCC;
		f->cc = cc;
		f->target = t;
		f->nbpfx = 0;
		if (pfx->bnd)
			f->bpfx[f->nbpfx++] = 0xf2;
		if (pfx->notrack)
			f->bpfx[f->nbpfx++] = 0x3e;
		if (!is_jmp) {
			/* conditional jumps may carry branch hints (ignored) */
		}
		return 1;
	}
	if (strcmp(mn, "loop") == 0 || strcmp(mn, "loope") == 0 || strcmp(mn, "loopz") == 0 ||
	    strcmp(mn, "loopne") == 0 || strcmp(mn, "loopnz") == 0 || strcmp(mn, "jcxz") == 0 ||
	    strcmp(mn, "jecxz") == 0 || strcmp(mn, "jrcxz") == 0) {
		int op;
		struct fixup *x;

		if (!is_direct_target(&ops[0]))
			return 0;
		if (mn[0] == 'l')
			op = strcmp(mn, "loop") == 0 ? 0xe2 : (strcmp(mn, "loope") == 0 ||
			     strcmp(mn, "loopz") == 0) ? 0xe1 : 0xe0;
		else
			op = 0xe3;
		if ((strcmp(mn, "jecxz") == 0 && mode == 64) ||
		    (strcmp(mn, "jcxz") == 0 && mode == 32))
			emit_byte(0x67);
		emit_byte(op);
		x = add_fixup(1, 1, -1, ops[0].e, 0);
		x->sign = 1;
		emit_byte(0);
		return 1;
	}
	return 0;
}

/* ---- string instructions ---- */

static int string_insn(const char *mn, struct operand *ops, int nops, const struct prefixes *pfx)
{
	static const struct { const char *n; int op; } t[] = {
		{ "movs", 0xa4 }, { "cmps", 0xa6 }, { "stos", 0xaa }, { "lods", 0xac },
		{ "scas", 0xae }, { "ins", 0x6c }, { "outs", 0x6e }
	};
	size_t i;
	size_t n;
	int size;
	int op;
	int k;
	struct enc o;

	op = -1;
	size = 0;
	n = 0;
	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		n = strlen(t[i].n);
		if (strncmp(mn, t[i].n, n) != 0)
			continue;
		if (mn[n] == 0) {
			op = t[i].op;
			break;
		}
		if (mn[n + 1] == 0) {
			switch (mn[n]) {
			case 'b': size = 8; break;
			case 'w': size = 16; break;
			case 'l': case 'd': size = 32; break;
			case 'q': size = 64; break;
			default: continue;
			}
			op = t[i].op;
			break;
		}
	}
	if (op < 0)
		return 0;
	if (size == 0) {
		for (k = 0; k < nops; k++) {
			if (ops[k].kind == OP_REG && gpr_size(&ops[k]) &&
			    ops[k].regnum == 0)
				size = gpr_size(&ops[k]);
			else if (ops[k].kind == OP_MEM && ops[k].size >= 8 && ops[k].size <= 64)
				size = ops[k].size;
		}
		if (size == 0) {
			err("can't determine operand size for `%s'", mn);
			return 1;
		}
	}
	memset(&o, 0, sizeof(o));
	if (pfx->lock)
		o.b[o.n++] = 0xf0;
	if (pfx->repne)
		o.b[o.n++] = 0xf2;
	if (pfx->rep)
		o.b[o.n++] = 0xf3;
	if (pfx->seg >= 0)
		o.b[o.n++] = (unsigned char)seg_prefix(pfx->seg);
	if (size == 16)
		o.b[o.n++] = 0x66;
	if (size == 64) {
		if (mode != 64) {
			err("64-bit string operation in 32-bit mode");
			return 1;
		}
		o.b[o.n++] = 0x48;
	}
	o.b[o.n++] = (unsigned char)(size == 8 ? op : op + 1);
	commit(&o);
	return 1;
}

/* ---- driver ---- */

static int suffix_size(int c)
{
	switch (c) {
	case 'b': return 8;
	case 'w': return 16;
	case 'l': return 32;
	case 'q': return 64;
	}
	return 0;
}

static void reverse_ops(struct operand *ops, int n)
{
	int i;
	struct operand t;

	for (i = 0; i < n / 2; i++) {
		t = ops[i];
		ops[i] = ops[n - 1 - i];
		ops[n - 1 - i] = t;
	}
}

static void fsub_swap(char *mn, struct operand *ops, int nops)
{
	static const char *pairs[][2] = {
		{ "fsub", "fsubr" }, { "fdiv", "fdivr" }, { "fsubp", "fsubrp" }, { "fdivp", "fdivrp" }
	};
	size_t i;
	int dest_i;
	size_t l;

	if (intel_syntax)
		return;
	l = strlen(mn);
	dest_i = 0;
	if (nops == 2 && ops[0].kind == OP_REG && ops[0].regcls == RC_ST && ops[0].regnum != 0)
		dest_i = 1;
	if (l > 0 && mn[l - 1] == 'p')
		dest_i = 1;
	if (!dest_i)
		return;
	for (i = 0; i < 4; i++) {
		if (strcmp(mn, pairs[i][0]) == 0) {
			strcpy(mn, pairs[i][1]);
			return;
		}
		if (strcmp(mn, pairs[i][1]) == 0) {
			strcpy(mn, pairs[i][0]);
			return;
		}
	}
}

void insn_assemble(const char *mnin, struct operand *ops, int nops, struct prefixes *pfx)
{
	char mn[48];
	int found;
	int r;
	size_t l;
	int sfx;
	struct enc best;
	size_t i;

	if (strlen(mnin) >= sizeof(mn)) {
		err("unknown instruction `%s'", mnin);
		return;
	}
	for (i = 0; mnin[i]; i++)
		mn[i] = (char)tolower((unsigned char)mnin[i]);
	mn[i] = 0;
	if (!intel_syntax && nops > 1 && strcmp(mn, "enter") != 0)
		reverse_ops(ops, nops);
	for (i = 0; i < (size_t)nops; i++) {
		/* (%dx) is the register dx in in/out */
		if (ops[i].kind == OP_MEM && ops[i].base == 2 && ops[i].basecls == RC_R16 &&
		    ops[i].index < 0 && !ops[i].e) {
			ops[i].kind = OP_REG;
			ops[i].regcls = RC_R16;
			ops[i].regnum = 2;
		}
	}
	if (mn[0] == 'f' && !intel_syntax) {
		static const char *ar[] = { "fadd", "fmul", "fsub", "fsubr", "fdiv", "fdivr" };
		size_t q;
		size_t ml;

		ml = strlen(mn);
		for (q = 0; q < 6; q++)
			if (strcmp(mn, ar[q]) == 0 && nops == 0) {
				mn[ml++] = 'p';
				mn[ml] = 0;
			}
		if (ml > 1 && mn[ml - 1] == 'p' && (strncmp(mn, "fadd", 4) == 0 || strncmp(mn, "fmul", 4) == 0 ||
		    strncmp(mn, "fsub", 4) == 0 || strncmp(mn, "fdiv", 4) == 0)) {
			if (nops == 1 && ops[0].kind == OP_REG && ops[0].regcls == RC_ST) {
				ops[1] = ops[0];
				memset(&ops[0], 0, sizeof(ops[0]));
				ops[0].kind = OP_REG;
				ops[0].regcls = RC_ST;
				ops[0].regnum = ops[1].regnum;
				ops[1].regnum = 0;
				nops = 2;
			} else if (nops == 2 && ops[0].kind == OP_REG && ops[0].regcls == RC_ST &&
				   ops[0].regnum == 0 && ops[1].kind == OP_REG && ops[1].regcls == RC_ST &&
				   ops[1].regnum != 0) {
				struct operand tmp = ops[0];

				ops[0] = ops[1];
				ops[1] = tmp;
			}
		}
		fsub_swap(mn, ops, nops);
	} else if (mn[0] == 'f') {
		fsub_swap(mn, ops, nops);
	}
	if (strcmp(mn, "int") == 0 && nops == 1 && ops[0].kind == OP_IMM) {
		s64 iv;

		if (node_const(ops[0].e, &iv) && iv == 3) {
			strcpy(mn, "int3");
			nops = 0;
		}
	}
	if (branch_insn(mn, ops, nops, pfx))
		return;
	found = 0;
	encerr = NULL;
	r = try_name(mn, 0, ops, nops, pfx, &best, &found);
	if (r > 0) {
		commit(&best);
		return;
	}
	if (r < 0) {
		err("%s", encerr);
		return;
	}
	l = strlen(mn);
	sfx = 0;
	if (!intel_syntax && l > 1) {
		sfx = suffix_size(mn[l - 1]);
		if (sfx) {
			char base[48];

			memcpy(base, mn, l - 1);
			base[l - 1] = 0;
			r = try_name(base, sfx, ops, nops, pfx, &best, &found);
			if (r > 0) {
				commit(&best);
				return;
			}
			if (r < 0) {
				err("%s", encerr);
				return;
			}
		}
	}
	if (string_insn(mn, ops, nops, pfx))
		return;
	if (found || sfx)
		err("%s for `%s'", encerr ? encerr : "operand type mismatch", mnin);
	else
		err("no such instruction: `%s'", mnin);
}

int is_insn_name(const char *w)
{
	char mn[48];
	size_t i;
	size_t l;

	if (strlen(w) >= sizeof(mn))
		return 0;
	for (i = 0; w[i]; i++)
		mn[i] = (char)tolower((unsigned char)w[i]);
	mn[i] = 0;
	if (itab_find(mn))
		return 1;
	l = strlen(mn);
	if (l > 1 && suffix_size(mn[l - 1])) {
		mn[l - 1] = 0;
		if (itab_find(mn))
			return 1;
	}
	return 0;
}
