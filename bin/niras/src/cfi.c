#include "as.h"

enum { CE_DEF_CFA, CE_DEF_CFA_OFFSET, CE_DEF_CFA_REG, CE_ADJ, CE_OFFSET, CE_REL_OFFSET,
       CE_RESTORE, CE_REMEMBER, CE_RESTORE_STATE, CE_REGISTER, CE_UNDEFINED,
       CE_SAME, CE_ESCAPE };

struct cfi_ev {
	struct cfi_ev *next;
	int op;
	s64 a;
	s64 b;
	struct sym *loc;
	unsigned char *esc;
	size_t esclen;
};

struct fde {
	struct fde *next;
	struct section *sec;
	struct sym *start;
	struct sym *end;
	struct cfi_ev *ev;
	struct cfi_ev *evtail;
	struct sym *pers;
	int pers_enc;
	struct sym *lsda;
	int lsda_enc;
	int signal;
	size_t cie_pos;
	int has_cie;
};

static struct fde *fdes;
static struct fde *fdetail;
static struct fde *curfde;

int cfi_is_directive(const char *name)
{
	return strncmp(name, ".cfi_", 5) == 0;
}

static int dwarf_reg(int cls, int num)
{
	static const int m64[8] = { 0, 2, 1, 3, 7, 6, 4, 5 };

	if (cls == RC_XMM)
		return (mode == 64 ? 17 : 21) + num;
	if (mode == 64)
		return num < 8 ? m64[num] : num;
	return num;
}

static int parse_reg(const char **pp)
{
	const char *p;
	const char *q;
	const struct regdef *r;

	skip_ws(pp);
	p = *pp;
	if (*p == '%') {
		p++;
		q = p;
		while (isalnum((unsigned char)*q))
			q++;
		r = reg_lookup(p, (size_t)(q - p));
		if (!r) {
			err("bad register in CFI directive");
			return 0;
		}
		*pp = q;
		return dwarf_reg(r->cls, r->num);
	}
	return (int)parse_const_expr(pp);
}

static struct cfi_ev *add_ev(int op, s64 a, s64 b)
{
	struct cfi_ev *e;
	struct sym *s;

	if (!curfde) {
		err("CFI directive outside .cfi_startproc");
		return NULL;
	}
	e = xalloc(sizeof(*e));
	e->op = op;
	e->a = a;
	e->b = b;
	s = sym_new_tmp();
	sym_define_label(s);
	e->loc = s;
	if (curfde->evtail)
		curfde->evtail->next = e;
	else
		curfde->ev = e;
	curfde->evtail = e;
	return e;
}

static void comma(const char **pp)
{
	skip_ws(pp);
	if (**pp == ',')
		(*pp)++;
	else
		err("expected ',' in CFI directive");
}

void cfi_directive(const char *name, const char **pp)
{
	const char *n;
	int r;
	int r2;
	s64 v;
	struct fde *f;

	n = name + 5;
	if (strcmp(n, "startproc") == 0) {
		f = xalloc(sizeof(*f));
		f->sec = cur_sec;
		f->start = sym_new_tmp();
		sym_define_label(f->start);
		f->pers_enc = 0xff;
		f->lsda_enc = 0xff;
		if (fdetail)
			fdetail->next = f;
		else
			fdes = f;
		fdetail = f;
		curfde = f;
		return;
	}
	if (strcmp(n, "endproc") == 0) {
		if (!curfde) {
			err(".cfi_endproc without .cfi_startproc");
			return;
		}
		curfde->end = sym_new_tmp();
		sym_define_label(curfde->end);
		curfde = NULL;
		return;
	}
	if (strcmp(n, "sections") == 0 || strcmp(n, "val_offset") == 0 ||
	    strcmp(n, "label") == 0 || strcmp(n, "remember_state_") == 0)
		return;
	if (!curfde) {
		err("CFI directive `%s' outside .cfi_startproc", name);
		return;
	}
	if (strcmp(n, "def_cfa") == 0) {
		r = parse_reg(pp);
		comma(pp);
		v = parse_const_expr(pp);
		add_ev(CE_DEF_CFA, r, v);
	} else if (strcmp(n, "def_cfa_offset") == 0) {
		v = parse_const_expr(pp);
		add_ev(CE_DEF_CFA_OFFSET, v, 0);
	} else if (strcmp(n, "def_cfa_register") == 0) {
		r = parse_reg(pp);
		add_ev(CE_DEF_CFA_REG, r, 0);
	} else if (strcmp(n, "adjust_cfa_offset") == 0) {
		v = parse_const_expr(pp);
		add_ev(CE_ADJ, v, 0);
	} else if (strcmp(n, "offset") == 0) {
		r = parse_reg(pp);
		comma(pp);
		v = parse_const_expr(pp);
		add_ev(CE_OFFSET, r, v);
	} else if (strcmp(n, "rel_offset") == 0) {
		r = parse_reg(pp);
		comma(pp);
		v = parse_const_expr(pp);
		add_ev(CE_REL_OFFSET, r, v);
	} else if (strcmp(n, "restore") == 0) {
		r = parse_reg(pp);
		add_ev(CE_RESTORE, r, 0);
	} else if (strcmp(n, "remember_state") == 0) {
		add_ev(CE_REMEMBER, 0, 0);
	} else if (strcmp(n, "restore_state") == 0) {
		add_ev(CE_RESTORE_STATE, 0, 0);
	} else if (strcmp(n, "register") == 0) {
		r = parse_reg(pp);
		comma(pp);
		r2 = parse_reg(pp);
		add_ev(CE_REGISTER, r, r2);
	} else if (strcmp(n, "undefined") == 0) {
		r = parse_reg(pp);
		add_ev(CE_UNDEFINED, r, 0);
	} else if (strcmp(n, "same_value") == 0) {
		r = parse_reg(pp);
		add_ev(CE_SAME, r, 0);
	} else if (strcmp(n, "escape") == 0) {
		struct cfi_ev *e;
		unsigned char *b;
		size_t k;

		e = add_ev(CE_ESCAPE, 0, 0);
		b = xalloc(64);
		k = 0;
		for (;;) {
			if (k < 64)
				b[k++] = (unsigned char)parse_const_expr(pp);
			skip_ws(pp);
			if (**pp == ',') {
				(*pp)++;
				continue;
			}
			break;
		}
		if (e) {
			e->esc = b;
			e->esclen = k;
		}
	} else if (strcmp(n, "personality") == 0) {
		char nm[256];

		v = parse_const_expr(pp);
		curfde->pers_enc = (int)v;
		if (v != 0xff) {
			comma(pp);
			skip_ws(pp);
			parse_ident(pp, nm, sizeof(nm));
			curfde->pers = sym_get(nm);
		}
	} else if (strcmp(n, "lsda") == 0) {
		char nm[256];

		v = parse_const_expr(pp);
		curfde->lsda_enc = (int)v;
		if (v != 0xff) {
			comma(pp);
			skip_ws(pp);
			parse_ident(pp, nm, sizeof(nm));
			curfde->lsda = sym_get(nm);
		}
	} else if (strcmp(n, "signal_frame") == 0) {
		curfde->signal = 1;
	} else {
		warn("unsupported CFI directive `%s' ignored", name);
	}
	skip_ws(pp);
}

/* ---- encoding ---- */

struct cb {
	unsigned char *p;
	size_t len;
	size_t cap;
};

static void cb_byte(struct cb *b, int c)
{
	if (b->len == b->cap) {
		b->cap = b->cap ? b->cap * 2 : 128;
		b->p = xrealloc(b->p, b->cap);
	}
	b->p[b->len++] = (unsigned char)c;
}

static void cb_u(struct cb *b, u64 v)
{
	do {
		int c = (int)(v & 0x7f);

		v >>= 7;
		if (v)
			c |= 0x80;
		cb_byte(b, c);
	} while (v);
}

static void cb_s(struct cb *b, s64 v)
{
	int more;

	do {
		int c = (int)(v & 0x7f);

		v >>= 7;
		more = !((v == 0 && !(c & 0x40)) || (v == -1 && (c & 0x40)));
		if (more)
			c |= 0x80;
		cb_byte(b, c);
	} while (more);
}

static void cb_32(struct cb *b, u64 v)
{
	int i;

	for (i = 0; i < 4; i++)
		cb_byte(b, (int)((v >> (8 * i)) & 0xff));
}

static void cb_offset(struct cb *b, int reg, s64 off)
{
	s64 da;
	s64 f;

	da = mode == 64 ? 8 : 4;
	if (off <= 0 && (-off) % da == 0) {
		f = (-off) / da;
		if (reg < 64) {
			cb_byte(b, 0x80 | reg);
		} else {
			cb_byte(b, 0x05);
			cb_u(b, (u64)reg);
		}
		cb_u(b, (u64)f);
	} else {
		cb_byte(b, 0x11);
		cb_u(b, (u64)reg);
		cb_s(b, off / (-da));
	}
}

static void cb_advance(struct cb *b, u64 d)
{
	if (d == 0)
		return;
	if (d < 64) {
		cb_byte(b, 0x40 | (int)d);
	} else if (d < 256) {
		cb_byte(b, 0x02);
		cb_byte(b, (int)d);
	} else if (d < 65536) {
		cb_byte(b, 0x03);
		cb_byte(b, (int)(d & 0xff));
		cb_byte(b, (int)(d >> 8));
	} else {
		cb_byte(b, 0x04);
		cb_32(b, d);
	}
}

static void fde_insns(struct cb *b, struct fde *f)
{
	struct cfi_ev *e;
	u64 last;
	u64 pos;
	s64 cfa;
	int cfareg;

	last = sym_offset(f->start);
	cfa = mode == 64 ? 8 : 4;
	cfareg = mode == 64 ? 7 : 4;
	for (e = f->ev; e; e = e->next) {
		pos = sym_offset(e->loc);
		if (pos > last) {
			cb_advance(b, pos - last);
			last = pos;
		}
		switch (e->op) {
		case CE_DEF_CFA:
			cfareg = (int)e->a;
			cfa = e->b;
			cb_byte(b, 0x0c);
			cb_u(b, (u64)e->a);
			cb_u(b, (u64)e->b);
			break;
		case CE_DEF_CFA_OFFSET:
			cfa = e->a;
			cb_byte(b, 0x0e);
			cb_u(b, (u64)e->a);
			break;
		case CE_DEF_CFA_REG:
			cfareg = (int)e->a;
			cb_byte(b, 0x0d);
			cb_u(b, (u64)e->a);
			break;
		case CE_ADJ:
			cfa += e->a;
			cb_byte(b, 0x0e);
			cb_u(b, (u64)cfa);
			break;
		case CE_OFFSET:
			cb_offset(b, (int)e->a, e->b);
			break;
		case CE_REL_OFFSET:
			cb_offset(b, (int)e->a, e->b - cfa);
			break;
		case CE_RESTORE:
			cb_byte(b, 0xc0 | (int)e->a);
			break;
		case CE_REMEMBER:
			cb_byte(b, 0x0a);
			break;
		case CE_RESTORE_STATE:
			cb_byte(b, 0x0b);
			break;
		case CE_REGISTER:
			cb_byte(b, 0x09);
			cb_u(b, (u64)e->a);
			cb_u(b, (u64)e->b);
			break;
		case CE_UNDEFINED:
			cb_byte(b, 0x07);
			cb_u(b, (u64)e->a);
			break;
		case CE_SAME:
			cb_byte(b, 0x08);
			cb_u(b, (u64)e->a);
			break;
		case CE_ESCAPE: {
			size_t k;

			for (k = 0; k < e->esclen; k++)
				cb_byte(b, e->esc[k]);
			break;
		}
		}
	}
	(void)cfareg;
}

static void pad_to(struct cb *b, size_t start)
{
	size_t al;

	al = 4;
	while ((b->len - start) % al)
		cb_byte(b, 0);
}

static int same_cie(const struct fde *a, const struct fde *b)
{
	return a->pers == b->pers && a->pers_enc == b->pers_enc &&
	       (a->lsda_enc != 0xff) == (b->lsda_enc != 0xff) && a->signal == b->signal;
}

void cfi_finish(void)
{
	struct section *eh;
	struct section *save;
	struct fde *f;
	struct fde *g;
	struct cb b;
	struct frag *fr;
	struct fixup *x;
	size_t cie_off;
	size_t start;
	size_t lenpos;
	int cie_done;

	if (!fdes)
		return;
	for (f = fdes; f; f = f->next)
		if (!f->end)
			err("missing .cfi_endproc");
	save = cur_sec;
	eh = sec_find(".eh_frame");
	if (eh) {
		err("both .cfi directives and an explicit .eh_frame section are used");
		return;
	}
	eh = sec_get(".eh_frame", SHT_PROGBITS, SHF_ALLOC, NULL);
	eh->align = mode == 64 ? 8 : 4;
	sec_switch(eh);
	fr = frag_new(F_DATA);
	memset(&b, 0, sizeof(b));
	for (f = fdes; f; f = f->next) {
		struct fde *first;

		/* emit one CIE per distinct combination, at its first user */
		for (first = fdes; first != f; first = first->next)
			if (same_cie(first, f))
				break;
		cie_done = first != f;
		if (!cie_done) {
			start = b.len;
			lenpos = b.len;
			cb_32(&b, 0);
			cb_32(&b, 0);
			cb_byte(&b, 1);
			cb_byte(&b, 'z');
			if (f->pers)
				cb_byte(&b, 'P');
			if (f->lsda_enc != 0xff)
				cb_byte(&b, 'L');
			cb_byte(&b, 'R');
			if (f->signal)
				cb_byte(&b, 'S');
			cb_byte(&b, 0);
			cb_u(&b, 1);
			cb_s(&b, mode == 64 ? -8 : -4);
			cb_byte(&b, mode == 64 ? 16 : 8);
			{
				size_t alen = 1;

				if (f->pers)
					alen += 1 + 4;
				if (f->lsda_enc != 0xff)
					alen += 1;
				cb_u(&b, alen);
			}
			if (f->pers) {
				cb_byte(&b, f->pers_enc);
				x = add_fixup_at(fr, b.len, 4, 1, 0, node_sym(f->pers, SP_NONE), 0);
				(void)x;
				cb_32(&b, 0);
			}
			if (f->lsda_enc != 0xff)
				cb_byte(&b, f->lsda_enc);
			cb_byte(&b, 0x1b);
			cb_byte(&b, 0x0c);
			cb_u(&b, mode == 64 ? 7 : 4);
			cb_u(&b, mode == 64 ? 8 : 4);
			if (mode == 64) {
				cb_byte(&b, 0x80 | 16);
				cb_u(&b, 1);
			} else {
				cb_byte(&b, 0x80 | 8);
				cb_u(&b, 1);
			}
			pad_to(&b, start);
			put_le(b.p + lenpos, 4, b.len - start - 4);
			f->cie_pos = start;
			f->has_cie = 1;
		}
		(void)cie_off;
	}
	/* FDEs */
	for (f = fdes; f; f = f->next) {
		size_t cie_pos;
		struct fde *first;
		size_t fdestart;
		size_t instr_start;
		u64 range;

		for (first = fdes; first; first = first->next)
			if (first->has_cie && same_cie(first, f))
				break;
		cie_pos = first->cie_pos;
		fdestart = b.len;
		lenpos = b.len;
		cb_32(&b, 0);
		cb_32(&b, b.len - cie_pos);
		x = add_fixup_at(fr, b.len, 4, 1, 0, node_sym(f->start, SP_NONE), 0);
		(void)x;
		cb_32(&b, 0);
		range = sym_offset(f->end) - sym_offset(f->start);
		cb_32(&b, range);
		if (f->lsda_enc != 0xff) {
			cb_u(&b, 4);
			if (f->lsda) {
				x = add_fixup_at(fr, b.len, 4, 1, 0, node_sym(f->lsda, SP_NONE), 0);
				(void)x;
			}
			cb_32(&b, 0);
		} else {
			cb_u(&b, 0);
		}
		instr_start = b.len;
		(void)instr_start;
		fde_insns(&b, f);
		pad_to(&b, fdestart);
		if (!f->next && mode == 64)
			while (b.len % 8)
				cb_byte(&b, 0);
		put_le(b.p + lenpos, 4, b.len - fdestart - 4);
	}
	(void)g;
	fr->buf = b.p;
	fr->len = b.len;
	fr->cap = b.cap;
	sec_switch(save);
	eh->size = b.len;
	frag_final_base(eh);
}
