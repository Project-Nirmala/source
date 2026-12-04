#include "as.h"

static u64 nop_fill_len;

/* ---- code padding ---- */

static void put_nops(unsigned char *p, u64 n)
{
	static const unsigned char n1[] = { 0x90 };
	static const unsigned char n2[] = { 0x66, 0x90 };
	static const unsigned char n3[] = { 0x0f, 0x1f, 0x00 };
	static const unsigned char n4[] = { 0x0f, 0x1f, 0x40, 0x00 };
	static const unsigned char n5[] = { 0x0f, 0x1f, 0x44, 0x00, 0x00 };
	static const unsigned char n6[] = { 0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00 };
	static const unsigned char n7[] = { 0x0f, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char n8[] = { 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char n9[] = { 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char n10[] = { 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char n11[] = { 0x66, 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char *tab[] = { 0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11 };
	static const unsigned char l[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
	static const unsigned char m1[] = { 0x90 };
	static const unsigned char m2[] = { 0x66, 0x90 };
	static const unsigned char m3[] = { 0x8d, 0x76, 0x00 };
	static const unsigned char m4[] = { 0x8d, 0x74, 0x26, 0x00 };
	static const unsigned char m5[] = { 0x2e, 0x8d, 0x74, 0x26, 0x00 };
	static const unsigned char m6[] = { 0x8d, 0xb6, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char m7[] = { 0x8d, 0xb4, 0x26, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char m8[] = { 0x2e, 0x8d, 0xb4, 0x26, 0x00, 0x00, 0x00, 0x00 };
	static const unsigned char *tab32[] = { 0, m1, m2, m3, m4, m5, m6, m7, m8 };
	u64 k;

	nop_fill_len = 0;
	if (mode == 32) {
		while (n) {
			k = n > 15 ? 15 : n;
			if (k > 8) {
				memcpy(p, tab32[8], 8);
				p += 8;
				n -= 8;
				k -= 8;
			}
			memcpy(p, tab32[k], (size_t)k);
			p += k;
			n -= k;
		}
		return;
	}
	while (n) {
		k = n > 11 ? 11 : n;
		memcpy(p, tab[k], l[k]);
		p += k;
		n -= k;
	}
}

/* ---- layout and relaxation ---- */

static u64 frag_size(struct frag *f, u64 at)
{
	switch (f->kind) {
	case F_DATA:
		return f->len;
	case F_ALIGN: {
		u64 pad;

		pad = (f->align - (at % f->align)) % f->align;
		if (f->maxskip && pad > f->maxskip)
			pad = 0;
		return pad;
	}
	case F_FILL:
		return f->fillcount * (u64)f->fillsize;
	case F_ORG:
		return f->orgoff > at ? f->orgoff - at : 0;
	case F_BRANCH:
		if (f->bk == BK_JMP)
			return (u64)f->nbpfx + (f->near ? 5 : 2);
		return (u64)f->nbpfx + (f->near ? 6 : 2);
	}
	return 0;
}

void frag_final_base(struct section *s)
{
	struct frag *f;
	u64 at;

	at = 0;
	for (f = s->first; f; f = f->next) {
		f->base = at;
		f->size = frag_size(f, at);
		at += f->size;
	}
	s->size = at;
}

void layout_sections(void)
{

	struct section *s;
	struct frag *f;
	int changed;
	int iter;
	u64 at;
	u64 old;
	u64 stretch;
	u64 tgt;
	u64 tbase;
	s64 d;
	struct val v;

	/* like gas, alignment padding counts as zero until the first relaxation pass */
	for (s = sections; s; s = s->next) {
		at = 0;
		for (f = s->first; f; f = f->next) {
			f->base = at;
			f->size = f->kind == F_ALIGN ? 0 : frag_size(f, at);
			at += f->size;
		}
		s->size = at;
	}
	for (iter = 1; iter < 1000; iter++) {
		changed = 0;
		for (s = sections; s; s = s->next) {
			at = 0;
			for (f = s->first; f; f = f->next) {
				old = f->base;
				f->base = at;
				stretch = at - old;
				f->pass = iter;
				if (f->kind == F_BRANCH && !f->near) {
					int ok;

					ok = 0;
					if (eval_node(f->target, 1, &v) && v.s1 && !v.s2 &&
					    v.s1->kind == SY_LABEL && v.s1->sec == s && !v.s1->is_sect &&
					    v.s1->bind != STB_WEAK && v.spec != SP_PLT && v.s1->frag) {
						struct frag *t = v.s1->frag;

						tbase = t->pass == iter ? t->base : t->base + stretch;
						tgt = tbase + v.s1->off + (u64)v.add;
						d = (s64)tgt - (s64)(at + frag_size(f, at));
						ok = d >= -128 && d <= 127;
					}
					if (!ok) {
						f->near = 1;
						changed = 1;
					}
				}
				{
					u64 ns = frag_size(f, at);

					if (ns != f->size && iter > 1)
						changed = 1;
					if (f->kind == F_ALIGN && ns != f->size && iter == 1)
						changed = 1;
					f->size = ns;
				}
				at += f->size;
			}
			s->size = at;
		}
		if (!changed)
			break;
	}
	for (s = sections; s; s = s->next)
		frag_final_base(s);
}

/* ---- relocation types ---- */

static int reloc_type(const struct fixup *x, int spec, int is_got_sym)
{
	int sz;
	int pc;

	sz = x->size;
	pc = x->pcrel;
	if (x->rtype > 0)
		return x->rtype;
	if (mode == 64) {
		switch (spec) {
		case SP_PLT:
			return sz == 8 ? 31 : 4;
		case SP_GOTPCREL:
			return sz == 8 ? 28 : 9;
		case SP_GOT:
			return sz == 8 ? 27 : 3;
		case SP_GOTOFF:
			return 25;
		case SP_GOTPC:
			return sz == 8 ? 29 : 26;
		case SP_TPOFF: case SP_NTPOFF:
			return sz == 8 ? 18 : 23;
		case SP_GOTTPOFF: case SP_GOTNTPOFF: case SP_INDNTPOFF:
			return 22;
		case SP_TLSGD:
			return 19;
		case SP_TLSLD: case SP_TLSLDM:
			return 20;
		case SP_DTPOFF:
			return sz == 8 ? 17 : 21;
		case SP_TLSDESC:
			return 34;
		case SP_SIZE:
			return sz == 8 ? 33 : 32;
		}
		(void)is_got_sym;
		if (pc) {
			switch (sz) {
			case 1: return 15;
			case 2: return 13;
			case 4: return 2;
			default: return 24;
			}
		}
		switch (sz) {
		case 1: return 14;
		case 2: return 12;
		case 4: return x->sign == 1 ? 11 : 10;
		default: return 1;
		}
	}
	switch (spec) {
	case SP_PLT: return 4;
	case SP_GOT: return 3;
	case SP_GOTOFF: return 9;
	case SP_GOTPC: return 10;
	case SP_NTPOFF: return 17;
	case SP_TPOFF: return 34;
	case SP_GOTNTPOFF: return 16;
	case SP_INDNTPOFF: return 15;
	case SP_GOTTPOFF: return 33;
	case SP_TLSGD: return 18;
	case SP_TLSLD: case SP_TLSLDM: return 19;
	case SP_DTPOFF: return 32;
	}
	if (pc) {
		switch (sz) {
		case 1: return 23;
		case 2: return 21;
		default: return 2;
		}
	}
	switch (sz) {
	case 1: return 22;
	case 2: return 20;
	default: return 1;
	}
}

static void add_reloc(struct section *s, u64 off, struct sym *sym, int type, s64 addend)
{
	struct reloc *r;

	if (s->nrel_used == s->caprel) {
		s->caprel = s->caprel ? s->caprel * 2 : 16;
		s->rel = xrealloc(s->rel, sizeof(*s->rel) * (size_t)s->caprel);
	}
	r = &s->rel[s->nrel_used++];
	r->off = off;
	r->sym = sym;
	r->type = type;
	r->addend = addend;
}

/* ---- fixup resolution ---- */

static int is_got_name(const struct sym *s)
{
	return strcmp(s->name, "_GLOBAL_OFFSET_TABLE_") == 0;
}

static void check_range(const struct fixup *x, s64 v)
{
	int bits;
	s64 lo;
	s64 hi;

	if (x->size >= 8)
		return;
	bits = x->size * 8;
	hi = ((s64)1 << bits) - 1;
	lo = -((s64)1 << (bits - 1));
	if (x->pcrel || x->sign == 1) {
		if (v < lo || v > (s64)((u64)1 << (bits - 1)) - 1) {
			cur_file = x->file;
			cur_line = x->line;
			err("value %ld out of range for a %d-bit field", (long)v, bits);
		}
	} else if (v < lo || v > hi) {
		cur_file = x->file;
		cur_line = x->line;
		err("value %ld out of range for a %d-bit field", (long)v, bits);
	}
}

static void resolve_fixups(struct section *s)
{
	struct fixup *x;
	struct val v;
	unsigned char *loc;
	u64 foff;
	s64 res;
	struct sym *rs;
	s64 addend;
	int type;
	int pcrel_sec;

	for (x = s->fix; x; x = x->next) {
		cur_file = x->file;
		cur_line = x->line;
		foff = x->frag->base + x->off;
		loc = s->image + foff;
		if (!eval_node(x->e, 1, &v)) {
			err("cannot evaluate expression");
			continue;
		}
		if (v.s2 && !v.s1) {
			err("negated symbol in expression cannot be relocated");
			continue;
		}
		pcrel_sec = 0;
		if (v.s2) {
			/* sym - local_label_in_this_section => PC-relative */
			if (v.s2->kind == SY_LABEL && v.s2->sec == s && !v.s2->is_sect &&
			    !x->pcrel) {
				v.add += (s64)foff - (s64)sym_offset(v.s2);
				v.s2 = NULL;
				pcrel_sec = 1;
			} else {
				err("expression with two relocatable symbols cannot be resolved");
				continue;
			}
		}
		if (!v.s1) {
			if (x->pcrel == 2)
				res = v.add;
			else if (x->pcrel) {
				err("absolute branch targets are not supported");
				continue;
			} else
				res = v.add;
			check_range(x, res);
			put_le(loc, x->size, (u64)res);
			continue;
		}
		rs = v.s1;
		/* resolve directly when the target is a local label of this section */
		if (x->pcrel && !pcrel_sec && rs->kind == SY_LABEL && rs->sec == s && !rs->is_sect &&
		    v.spec == SP_NONE && x->rtype != 41 && x->rtype != 42 &&
		    (rs->bind == STB_LOCAL || (x->sign == 1 && rs->bind != STB_WEAK))) {
			res = (s64)sym_offset(rs) + v.add + x->adj - (s64)foff;
			check_range(x, res);
			put_le(loc, x->size, (u64)res);
			continue;
		}
		addend = v.add;
		type = reloc_type(x, v.spec, 0);
		if (pcrel_sec) {
			type = mode == 64 ? (x->size == 8 ? 24 : 2) : 2;
			addend = v.add;
		} else if (x->pcrel) {
			addend = v.add + x->adj;
		}
		if (mode == 32 && is_got_name(rs) && !x->pcrel && x->size == 4 && !x->rtype) {
			type = 10;
			addend = v.add + x->adj;
		}
		if (rs->kind == SY_LABEL && !rs->is_sect && (rs->sec->flags & SHF_MERGE) &&
		    (v.add + (x->pcrel ? x->adj : 0)) != 0) {
			rs->rel_used = 1;
		} else if (rs->kind == SY_LABEL && !rs->is_sect &&
		    rs->bind == STB_LOCAL && rs->type != STT_TLS &&
		    (v.spec == SP_NONE || (x->sign != 3 && (v.spec == SP_GOT || v.spec == SP_GOTOFF ||
		     v.spec == SP_GOTPCREL || v.spec == SP_PLT)))) {
			addend += (s64)sym_offset(rs);
			rs = rs->sec->secsym;
		} else if (rs->kind == SY_LABEL && !rs->is_sect && rs->type == STT_TLS) {
			rs->rel_used = 1;
		}
		rs->used = 1;
		if (v.spec >= SP_TPOFF && v.spec <= SP_DTPOFF && v.spec != SP_TLSDESC &&
		    rs->kind == SY_UNDEF && (rs->type == STT_NOTYPE || rs->type == STT_OBJECT))
			rs->type = STT_TLS;
		if (rs->name[0] == '.' && rs->name[1] == 'L' && !rs->is_sect)
			rs->rel_used = 1;
		if (mode == 32) {
			/* REL: the addend lives in the section contents */
			put_le(loc, x->size, (u64)addend);
			add_reloc(s, foff, rs, type, 0);
		} else {
			put_le(loc, x->size, 0);
			add_reloc(s, foff, rs, type, addend);
		}
		if (mode == 32 ? (type == 3 || type == 9 || type == 10 || type == 43)
			       : (type == 9 || type == 26 || type == 29 || type == 41 || type == 42)) {
			struct sym *g;

			g = sym_get("_GLOBAL_OFFSET_TABLE_");
			if (g->kind == SY_UNDEF) {
				g->bind = STB_GLOBAL;
				g->used = 1;
			}
		}
	}
}

/* build the final byte image of every section */
static void build_images(void)
{
	struct section *s;
	struct frag *f;
	u64 i;
	unsigned char *p;
	u64 v;

	for (s = sections; s; s = s->next) {
		if (s->type == SHT_NOBITS) {
			continue;
		}
		s->image = xalloc((size_t)s->size + 1);
		for (f = s->first; f; f = f->next) {
			p = s->image + f->base;
			switch (f->kind) {
			case F_DATA:
				if (f->len)
					memcpy(p, f->buf, (size_t)f->len);
				break;
			case F_ALIGN:
				if (f->fillset) {
					for (i = 0; i < f->size; i++)
						p[i] = (unsigned char)f->fillbyte;
				} else if (s->is_code) {
					put_nops(p, f->size);
				}
				break;
			case F_FILL:
				for (i = 0; i < f->fillcount; i++) {
					v = f->fillval;
					put_le(p + i * (u64)f->fillsize, f->fillsize, v);
				}
				break;
			case F_ORG:
				for (i = 0; i < f->size; i++)
					p[i] = (unsigned char)f->fillbyte;
				break;
			case F_BRANCH: {
				struct val vv;
				s64 d;
				int k;
				u64 tgt;
				u64 end;

				k = 0;
				for (i = 0; i < (u64)f->nbpfx; i++)
					p[k++] = f->bpfx[i];
				end = f->base + f->size;
				cur_file = f->file;
				cur_line = f->line;
				if (!eval_node(f->target, 1, &vv)) {
					err("bad branch target");
					break;
				}
				if (f->bk == BK_JMP) {
					p[k++] = f->near ? 0xe9 : 0xeb;
				} else if (f->near) {
					p[k++] = 0x0f;
					p[k++] = (unsigned char)(0x80 + f->cc);
				} else {
					p[k++] = (unsigned char)(0x70 + f->cc);
				}
				{
					struct fixup tmp;
					struct section *sv = s;

					(void)sv;
					memset(&tmp, 0, sizeof(tmp));
					tmp.size = f->near ? 4 : 1;
					tmp.pcrel = 1;
					tmp.adj = -(s64)tmp.size;
					tmp.rtype = 4;
					tmp.sign = 1;
					tmp.file = f->file;
					tmp.line = f->line;
					if (vv.s1 && vv.s1->kind == SY_LABEL && vv.s1->sec == s &&
					    !vv.s1->is_sect && vv.s1->bind != STB_WEAK &&
					    vv.spec != SP_PLT) {
						tgt = sym_offset(vv.s1) + (u64)vv.add;
						d = (s64)tgt - (s64)end;
						if (!f->near && (d < -128 || d > 127))
							err("short branch out of range");
						put_le(p + k, tmp.size, (u64)d);
					} else if (!vv.s1 || vv.s2) {
						err("unsupported branch target");
					} else if (!f->near) {
						err("short branch needs a local target");
					} else {
						struct sym *rs = vv.s1;
						s64 add = vv.add - 4;
						int rt = (mode == 64 || vv.spec == SP_PLT) ? 4 : 2;

						if (rs->kind == SY_LABEL && !rs->is_sect &&
						    rs->bind == STB_LOCAL) {
							add += (s64)sym_offset(rs);
							rs = rs->sec->secsym;
						}
						rs->used = 1;
						if (mode == 32) {
							put_le(p + k, 4, (u64)add);
							add_reloc(s, f->base + (u64)k, rs, rt, 0);
						} else {
							add_reloc(s, f->base + (u64)k, rs, rt, add);
						}
					}
				}
				break;
			}
			}
		}
	}
	for (s = sections; s; s = s->next) {
		if (s->type == SHT_NOBITS)
			continue;
		resolve_fixups(s);
	}
}

/* ---- ELF output ---- */

struct buf {
	unsigned char *p;
	size_t len;
	size_t cap;
};

static void bput(struct buf *b, const void *d, size_t n)
{
	if (b->len + n > b->cap) {
		b->cap = (b->len + n) * 2 + 64;
		b->p = xrealloc(b->p, b->cap);
	}
	if (n)
		memcpy(b->p + b->len, d, n);
	b->len += n;
}

static size_t bstr(struct buf *b, const char *s)
{
	size_t off;

	off = b->len;
	bput(b, s, strlen(s) + 1);
	return off;
}

static void put_sym(struct buf *b, size_t name, u64 value, u64 size, int info, int other, int shndx)
{
	unsigned char t[24];

	memset(t, 0, sizeof(t));
	if (mode == 32) {
		put_le(t, 4, name);
		put_le(t + 4, 4, value);
		put_le(t + 8, 4, size);
		t[12] = (unsigned char)info;
		t[13] = (unsigned char)other;
		put_le(t + 14, 2, (u64)shndx);
		bput(b, t, 16);
	} else {
		put_le(t, 4, name);
		t[4] = (unsigned char)info;
		t[5] = (unsigned char)other;
		put_le(t + 6, 2, (u64)shndx);
		put_le(t + 8, 8, value);
		put_le(t + 16, 8, size);
		bput(b, t, 24);
	}
}

static int sym_needed(struct sym *s)
{
	if (s->is_sect || s->is_tmp)
		return 0;
	if (s->kind == SY_UNDEF)
		return s->bind != STB_LOCAL || s->used || s->rel_used;
	if (s->bind != STB_LOCAL)
		return 1;
	if (s->name[0] == '.' && s->name[1] == 'L')
		return s->rel_used;
	if (s->kind == SY_EQU || s->kind == SY_ABS || s->kind == SY_LABEL)
		return 1;
	return 0;
}

static int shndx_of(const struct sym *s)
{
	switch (s->kind) {
	case SY_LABEL: return s->sec->shndx;
	case SY_ABS: case SY_EQU: return SHN_ABS;
	case SY_COMMON: return SHN_COMMON;
	}
	return 0;
}

void resolve_symbols_final(void)
{
	struct sym *s;
	struct val v;

	for (s = symlist; s; s = s->lnext) {
		if (s->kind == SY_EQU) {
			if (!eval_node(s->expr, 1, &v)) {
				err("cannot evaluate symbol `%s'", s->name);
				continue;
			}
			if (!v.s1 && !v.s2) {
				s->kind = SY_ABS;
				s->value = v.add;
			} else if (v.s1 && !v.s2 && v.s1->kind == SY_LABEL && !v.add) {
				s->alias_of = v.s1;
				s->kind = SY_LABEL;
				s->sec = v.s1->sec;
				s->frag = v.s1->frag;
				s->off = v.s1->off;
				if (!s->type)
					s->type = v.s1->type;
			} else if (v.s1 && !v.s2 && v.s1->kind == SY_LABEL) {
				s->kind = SY_LABEL;
				s->sec = v.s1->sec;
				s->frag = v.s1->frag;
				s->off = v.s1->off + (u64)v.add;
			} else if (v.s1 && !v.s2 && v.s1->kind == SY_UNDEF) {
				s->kind = SY_UNDEF;
			}
		}
		if (s->sizeexpr) {
			s64 c;

			if (eval_node(s->sizeexpr, 1, &v) && !v.s1 && !v.s2)
				c = v.add;
			else
				c = 0;
			s->size = (u64)c;
		}
	}
}

static void post_symbols(void)
{
	struct sym *s;
	struct section *g;

	for (g = sections; g; g = g->next)
		if (g->groupsym && g->groupsym->kind == SY_UNDEF) {
			g->groupsym->kind = SY_LABEL;
			g->groupsym->sec = sec_find(".text");
			g->groupsym->frag = NULL;
		}

	for (s = symlist; s; s = s->lnext) {
		if (s->alias_of && !s->sizeexpr)
			s->size = s->alias_of->size;
		if (s->kind == SY_LABEL && !s->is_sect && s->sec && (s->sec->flags & SHF_TLS) &&
		    (s->type == STT_OBJECT || s->type == STT_NOTYPE))
			s->type = STT_TLS;
	}
}

static int cmp_reloc_idx(const void *a, const void *b)
{
	(void)a;
	(void)b;
	return 0;
}

void write_object(const char *path)
{
	struct buf out;
	struct buf shstr;
	struct buf strtab;
	struct buf symtab;
	struct section *s;
	struct sym *y;
	struct buf *relbuf;
	int nsec;
	int nloc;
	int nfirstglobal;
	int idx;
	int symtab_idx;
	int strtab_idx;
	int shstr_idx;
	int ehsz;
	int shsz;
	int relsz;
	size_t shoff;
	size_t pad;
	unsigned char *shdrs;
	FILE *f;
	int is_rela;
	size_t *secoff;
	size_t *reloff;
	size_t symoff;
	size_t stroff;
	size_t shstroff;
	int nshdr;
	int group_count;
	struct section **grp;
	int gi;

	(void)cmp_reloc_idx;
	layout_sections();
	cfi_finish();
	resolve_symbols_final();
	post_symbols();
	for (s = sections; s; s = s->next)
		frag_final_base(s);
	ehsz = mode == 32 ? 52 : 64;
	shsz = mode == 32 ? 40 : 64;
	is_rela = mode == 64;
	relsz = mode == 32 ? 8 : 24;

	/* assign section indices */
	nsec = 1;
	group_count = 0;
	for (s = sections; s; s = s->next)
		if (s->group && s->comdat >= 0)
			group_count++;
	grp = xalloc(sizeof(*grp) * (size_t)(group_count + 1));
	gi = 0;
	{
		/* one SHT_GROUP section per distinct group name, placed first */
		for (s = sections; s; s = s->next) {
			int seen = 0;
			int k;

			if (!s->group)
				continue;
			for (k = 0; k < gi; k++)
				if (strcmp(grp[k]->group, s->group) == 0)
					seen = 1;
			if (!seen)
				grp[gi++] = s;
		}
	}
	for (s = sections; s; s = s->next) {
		s->shndx = nsec++;
		s->relshndx = 0;
	}
	build_images();
	for (y = symlist; y; y = y->lnext)
		if (y->kind == SY_UNDEF && y->bind == STB_LOCAL && !y->is_tmp &&
		    !(y->name[0] == '.' && y->name[1] == 'L') && (y->used || y->rel_used))
			y->bind = STB_GLOBAL;
	for (s = sections; s; s = s->next) {
		if (s->nrel_used)
			s->relshndx = nsec++;
	}
	for (idx = 0; idx < gi; idx++)
		grp[idx]->grpshndx = nsec++;
	symtab_idx = nsec++;
	strtab_idx = nsec++;
	shstr_idx = nsec++;
	nshdr = nsec;

	/* symbol table */
	memset(&symtab, 0, sizeof(symtab));
	memset(&strtab, 0, sizeof(strtab));
	memset(&shstr, 0, sizeof(shstr));
	bput(&strtab, "", 1);
	bput(&shstr, "", 1);
	put_sym(&symtab, 0, 0, 0, 0, 0, 0);
	nloc = 1;
	if (asm_source_name()) {
		put_sym(&symtab, bstr(&strtab, asm_source_name()), 0, 0, (STB_LOCAL << 4) | STT_FILE, 0, SHN_ABS);
		nloc++;
	}
	for (s = sections; s; s = s->next) {
		s->secsym->idx = nloc++;
		put_sym(&symtab, 0, 0, 0, (STB_LOCAL << 4) | STT_SECTION, 0, s->shndx);
	}
	for (y = symlist; y; y = y->lnext) {
		if (y->bind != STB_LOCAL || !sym_needed(y))
			continue;
		y->idx = nloc++;
		put_sym(&symtab, bstr(&strtab, y->name),
			y->kind == SY_ABS ? (u64)y->value : (y->kind == SY_LABEL ? sym_offset(y) : 0),
			y->size, (STB_LOCAL << 4) | (y->type & 15), y->vis, shndx_of(y));
		if (y->kind == SY_LABEL && y->type == STT_TLS) {
			/* keep section-relative value */
		}
	}
	nfirstglobal = nloc;
	for (y = symlist; y; y = y->lnext) {
		u64 value;
		int info;

		if (y->bind == STB_LOCAL || !sym_needed(y))
			continue;
		y->idx = nloc++;
		value = 0;
		if (y->kind == SY_ABS)
			value = (u64)y->value;
		else if (y->kind == SY_LABEL)
			value = sym_offset(y);
		else if (y->kind == SY_COMMON)
			value = y->calign;
		info = (y->bind << 4) | (y->type & 15);
		if (y->kind == SY_COMMON)
			info = (y->bind << 4) | STT_OBJECT;
		put_sym(&symtab, bstr(&strtab, y->name), value, y->size, info, y->vis, shndx_of(y));
	}
	/* relocation tables need symbol indices that are now final */
	relbuf = xalloc(sizeof(*relbuf) * (size_t)(nsec + 1));
	for (s = sections; s; s = s->next) {
		long i;

		if (!s->nrel_used)
			continue;
		for (i = 0; i < s->nrel_used; i++) {
			unsigned char t[24];
			struct reloc *r = &s->rel[i];
			int si;

			si = r->sym->idx;
			if (si < 0) {
				/* symbol that never made it into the table (e.g. undefined local) */
				err("relocation against symbol `%s' that has no symbol table entry",
				    r->sym->name);
				si = 0;
			}
			memset(t, 0, sizeof(t));
			if (mode == 32) {
				put_le(t, 4, r->off);
				put_le(t + 4, 4, ((u64)si << 8) | (u64)(r->type & 0xff));
				bput(&relbuf[s->shndx], t, 8);
			} else {
				put_le(t, 8, r->off);
				put_le(t + 8, 8, ((u64)si << 32) | (u64)(unsigned)r->type);
				put_le(t + 16, 8, (u64)r->addend);
				bput(&relbuf[s->shndx], t, 24);
			}
		}
	}
	/* section contents layout */
	memset(&out, 0, sizeof(out));
	{
		unsigned char z[64];

		memset(z, 0, sizeof(z));
		bput(&out, z, (size_t)ehsz);
	}
	secoff = xalloc(sizeof(size_t) * (size_t)(nsec + 1));
	reloff = xalloc(sizeof(size_t) * (size_t)(nsec + 1));
	for (s = sections; s; s = s->next) {
		u64 al;

		al = s->align ? s->align : 1;
		if (s->type == SHT_NOBITS) {
			secoff[s->shndx] = out.len;
			continue;
		}
		while (out.len % al)
			bput(&out, "", 1);
		secoff[s->shndx] = out.len;
		bput(&out, s->image, (size_t)s->size);
	}
	for (s = sections; s; s = s->next) {
		if (!s->nrel_used)
			continue;
		while (out.len % 8)
			bput(&out, "", 1);
		reloff[s->shndx] = out.len;
		bput(&out, relbuf[s->shndx].p, relbuf[s->shndx].len);
	}
	/* group sections */
	for (idx = 0; idx < gi; idx++) {
		unsigned char w[4];
		struct section *m;

		while (out.len % 4)
			bput(&out, "", 1);
		secoff[grp[idx]->grpshndx] = out.len;
		put_le(w, 4, grp[idx]->comdat ? 1 : 0);
		bput(&out, w, 4);
		for (m = sections; m; m = m->next) {
			if (!m->group || strcmp(m->group, grp[idx]->group) != 0)
				continue;
			put_le(w, 4, (u64)m->shndx);
			bput(&out, w, 4);
			if (m->relshndx) {
				put_le(w, 4, (u64)m->relshndx);
				bput(&out, w, 4);
			}
		}
	}
	while (out.len % 8)
		bput(&out, "", 1);
	symoff = out.len;
	bput(&out, symtab.p, symtab.len);
	stroff = out.len;
	bput(&out, strtab.p, strtab.len);
	/* section headers + names */
	{
		size_t *nameoff;
		int k;

		nameoff = xalloc(sizeof(size_t) * (size_t)(nsec + 1));
		for (s = sections; s; s = s->next) {
			nameoff[s->shndx] = bstr(&shstr, s->name);
			if (s->nrel_used) {
				char *rn = xasprintf("%s%s", is_rela ? ".rela" : ".rel", s->name);

				nameoff[s->relshndx] = bstr(&shstr, rn);
				free(rn);
			}
		}
		for (idx = 0; idx < gi; idx++)
			nameoff[grp[idx]->grpshndx] = bstr(&shstr, ".group");
		nameoff[symtab_idx] = bstr(&shstr, ".symtab");
		nameoff[strtab_idx] = bstr(&shstr, ".strtab");
		nameoff[shstr_idx] = bstr(&shstr, ".shstrtab");
		shstroff = out.len;
		bput(&out, shstr.p, shstr.len);
		while (out.len % 8)
			bput(&out, "", 1);
		shoff = out.len;
		pad = (size_t)nshdr * (size_t)shsz;
		shdrs = xalloc(pad);
		for (s = sections; s; s = s->next) {
			unsigned char *h;
			u64 link;

			h = shdrs + (size_t)s->shndx * (size_t)shsz;
			link = 0;
			if (s->flags & SHF_LINK_ORDER && s->linkname) {
				struct section *t = sec_find(s->linkname);

				if (t)
					link = (u64)t->shndx;
			}
			if (mode == 32) {
				put_le(h, 4, nameoff[s->shndx]);
				put_le(h + 4, 4, s->type);
				put_le(h + 8, 4, s->flags);
				put_le(h + 16, 4, secoff[s->shndx]);
				put_le(h + 20, 4, s->size);
				put_le(h + 24, 4, link);
				put_le(h + 32, 4, s->align ? s->align : 1);
				put_le(h + 36, 4, s->entsize);
			} else {
				put_le(h, 4, nameoff[s->shndx]);
				put_le(h + 4, 4, s->type);
				put_le(h + 8, 8, s->flags);
				put_le(h + 24, 8, secoff[s->shndx]);
				put_le(h + 32, 8, s->size);
				put_le(h + 40, 4, link);
				put_le(h + 48, 8, s->align ? s->align : 1);
				put_le(h + 56, 8, s->entsize);
			}
			if (s->nrel_used) {
				h = shdrs + (size_t)s->relshndx * (size_t)shsz;
				if (mode == 32) {
					put_le(h, 4, nameoff[s->relshndx]);
					put_le(h + 4, 4, SHT_REL);
					put_le(h + 8, 4, SHF_INFO_LINK | (s->group ? SHF_GROUP : 0));
					put_le(h + 16, 4, reloff[s->shndx]);
					put_le(h + 20, 4, relbuf[s->shndx].len);
					put_le(h + 24, 4, (u64)symtab_idx);
					put_le(h + 28, 4, (u64)s->shndx);
					put_le(h + 32, 4, 4);
					put_le(h + 36, 4, (u64)relsz);
				} else {
					put_le(h, 4, nameoff[s->relshndx]);
					put_le(h + 4, 4, SHT_RELA);
					put_le(h + 8, 8, SHF_INFO_LINK | (s->group ? SHF_GROUP : 0));
					put_le(h + 24, 8, reloff[s->shndx]);
					put_le(h + 32, 8, relbuf[s->shndx].len);
					put_le(h + 40, 4, (u64)symtab_idx);
					put_le(h + 44, 4, (u64)s->shndx);
					put_le(h + 48, 8, 8);
					put_le(h + 56, 8, (u64)relsz);
				}
			}
		}
		for (idx = 0; idx < gi; idx++) {
			unsigned char *h;
			size_t cnt;
			struct section *m;

			cnt = 1;
			for (m = sections; m; m = m->next)
				if (m->group && strcmp(m->group, grp[idx]->group) == 0)
					cnt += 1 + (m->relshndx ? 1 : 0);
			h = shdrs + (size_t)grp[idx]->grpshndx * (size_t)shsz;
			if (mode == 32) {
				put_le(h, 4, nameoff[grp[idx]->grpshndx]);
				put_le(h + 4, 4, SHT_GROUP);
				put_le(h + 16, 4, secoff[grp[idx]->grpshndx]);
				put_le(h + 20, 4, cnt * 4);
				put_le(h + 24, 4, (u64)symtab_idx);
				put_le(h + 28, 4, (u64)(grp[idx]->groupsym ? grp[idx]->groupsym->idx : 0));
				put_le(h + 32, 4, 4);
				put_le(h + 36, 4, 4);
			} else {
				put_le(h, 4, nameoff[grp[idx]->grpshndx]);
				put_le(h + 4, 4, SHT_GROUP);
				put_le(h + 24, 8, secoff[grp[idx]->grpshndx]);
				put_le(h + 32, 8, cnt * 4);
				put_le(h + 40, 4, (u64)symtab_idx);
				put_le(h + 44, 4, (u64)(grp[idx]->groupsym ? grp[idx]->groupsym->idx : 0));
				put_le(h + 48, 8, 4);
				put_le(h + 56, 8, 4);
			}
		}
		(void)k;
		{
			unsigned char *h;

			h = shdrs + (size_t)symtab_idx * (size_t)shsz;
			if (mode == 32) {
				put_le(h, 4, nameoff[symtab_idx]);
				put_le(h + 4, 4, SHT_SYMTAB);
				put_le(h + 16, 4, symoff);
				put_le(h + 20, 4, symtab.len);
				put_le(h + 24, 4, (u64)strtab_idx);
				put_le(h + 28, 4, (u64)nfirstglobal);
				put_le(h + 32, 4, 4);
				put_le(h + 36, 4, 16);
			} else {
				put_le(h, 4, nameoff[symtab_idx]);
				put_le(h + 4, 4, SHT_SYMTAB);
				put_le(h + 24, 8, symoff);
				put_le(h + 32, 8, symtab.len);
				put_le(h + 40, 4, (u64)strtab_idx);
				put_le(h + 44, 4, (u64)nfirstglobal);
				put_le(h + 48, 8, 8);
				put_le(h + 56, 8, 24);
			}
			h = shdrs + (size_t)strtab_idx * (size_t)shsz;
			put_le(h, 4, nameoff[strtab_idx]);
			put_le(h + 4, 4, SHT_STRTAB);
			if (mode == 32) {
				put_le(h + 16, 4, stroff);
				put_le(h + 20, 4, strtab.len);
				put_le(h + 32, 4, 1);
			} else {
				put_le(h + 24, 8, stroff);
				put_le(h + 32, 8, strtab.len);
				put_le(h + 48, 8, 1);
			}
			h = shdrs + (size_t)shstr_idx * (size_t)shsz;
			put_le(h, 4, nameoff[shstr_idx]);
			put_le(h + 4, 4, SHT_STRTAB);
			if (mode == 32) {
				put_le(h + 16, 4, shstroff);
				put_le(h + 20, 4, shstr.len);
				put_le(h + 32, 4, 1);
			} else {
				put_le(h + 24, 8, shstroff);
				put_le(h + 32, 8, shstr.len);
				put_le(h + 48, 8, 1);
			}
		}
	}
	bput(&out, shdrs, pad);
	/* ELF header */
	memcpy(out.p, "\177ELF", 4);
	out.p[4] = (unsigned char)(mode == 32 ? ELFCLASS32 : ELFCLASS64);
	out.p[5] = 1;
	out.p[6] = 1;
	put_le(out.p + 16, 2, ET_REL);
	put_le(out.p + 18, 2, mode == 32 ? EM_386 : EM_X86_64);
	put_le(out.p + 20, 4, 1);
	if (mode == 32) {
		put_le(out.p + 32, 4, shoff);
		put_le(out.p + 40, 2, (u64)ehsz);
		put_le(out.p + 46, 2, (u64)shsz);
		put_le(out.p + 48, 2, (u64)nshdr);
		put_le(out.p + 50, 2, (u64)shstr_idx);
	} else {
		put_le(out.p + 40, 8, shoff);
		put_le(out.p + 52, 2, (u64)ehsz);
		put_le(out.p + 58, 2, (u64)shsz);
		put_le(out.p + 60, 2, (u64)nshdr);
		put_le(out.p + 62, 2, (u64)shstr_idx);
	}
	if (nerrors)
		return;
	f = fopen(path, "wb");
	if (!f)
		die("cannot create `%s'", path);
	if (fwrite(out.p, 1, out.len, f) != out.len)
		die("write error on `%s'", path);
	if (fclose(f) != 0)
		die("write error on `%s'", path);
}

u64 section_size(struct section *s)
{
	return s->size;
}
