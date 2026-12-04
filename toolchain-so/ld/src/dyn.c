#include "ld.h"

enum { DK_REL, DK_SYM, DK_GOTREL, DK_GOTSYM, DK_COPYREL };

struct drel {
	int kind;
	struct isec *sec;
	u64 off;
	struct gsym *g;
	struct input *in;
	struct isym *is;
	long slot;
	s64 addend;
};

int dynamic;
long nplt;

static char **needed;
static int nneeded;
static struct drel *drels;
static long ndrels;
static long capdrels;
static struct gsym **dsyms;
static char *dexp;
static u32 *dname;
static long ndsyms;
static struct buf dynstr;
static u32 *needoff;
static u32 sonameoff;
static u32 rpathoff;
static u32 nbucket;
static const char *interp_path;

static void add_drel(int kind, struct input *in, struct isym *is, struct isec *sec, u64 off,
		     struct gsym *g, long slot, s64 addend)
{
	struct drel *d;

	if (ndrels == capdrels) {
		capdrels = capdrels ? capdrels * 2 : 64;
		drels = xrealloc(drels, sizeof(*drels) * (size_t)capdrels);
	}
	d = &drels[ndrels++];
	d->kind = kind;
	d->in = in;
	d->is = is;
	d->sec = sec;
	d->off = off;
	d->g = g;
	d->slot = slot;
	d->addend = addend;
}

static const char *base_name(const char *p)
{
	const char *s;

	s = strrchr(p, '/');
	return s ? s + 1 : p;
}

static const unsigned char *shdr(const unsigned char *buf, u64 shoff, u64 shentsize, u64 i)
{
	return buf + shoff + i * shentsize;
}

void dso_load(const char *path, const unsigned char *buf, size_t len)
{
	const unsigned char *sh;
	const unsigned char *p;
	const char *name;
	const char *soname;
	u64 shoff;
	u64 shentsize;
	u64 shnum;
	u64 symoff;
	u64 symsz;
	u64 symlink;
	u64 dynoff;
	u64 dynsz;
	u64 dynlink;
	u64 stroff;
	u64 strsz;
	u64 dstroff;
	u64 dstrsz;
	u64 i;
	u64 nameoff;
	u32 shndx;
	int info;
	int type;
	int bind;
	struct gsym *g;

	if (len < 64 || buf[4] != ELFCLASS64 || buf[5] != ELFDATA2LSB || rd(buf + 18, 2) != EM_X86_64)
		die("%s: shared libraries are only supported for elf_x86_64", path);
	if (!mach)
		mach = machine_by_em(EM_X86_64);
	if (mach->em != EM_X86_64)
		die("%s: incompatible with target %s", path, mach->emul);
	shoff = rd(buf + 40, 8);
	shentsize = rd(buf + 58, 2);
	shnum = rd(buf + 60, 2);
	if (!shoff || shentsize < 64 || shoff > len || shnum * shentsize > len - shoff)
		die("%s: truncated section header table", path);
	symoff = symsz = symlink = dynoff = dynsz = dynlink = 0;
	for (i = 0; i < shnum; i++) {
		sh = shdr(buf, shoff, shentsize, i);
		if (rd(sh + 4, 4) == SHT_DYNSYM) {
			symoff = rd(sh + 24, 8);
			symsz = rd(sh + 32, 8);
			symlink = rd(sh + 40, 4);
		} else if (rd(sh + 4, 4) == SHT_DYNAMIC) {
			dynoff = rd(sh + 24, 8);
			dynsz = rd(sh + 32, 8);
			dynlink = rd(sh + 40, 4);
		}
	}
	if (!symoff || symlink >= shnum || symoff > len || symsz > len - symoff)
		die("%s: no dynamic symbol table", path);
	sh = shdr(buf, shoff, shentsize, symlink);
	stroff = rd(sh + 24, 8);
	strsz = rd(sh + 32, 8);
	if (stroff > len || strsz > len - stroff)
		die("%s: bad dynamic string table", path);
	soname = base_name(path);
	if (dynoff && dynlink < shnum && dynoff <= len && dynsz <= len - dynoff) {
		sh = shdr(buf, shoff, shentsize, dynlink);
		dstroff = rd(sh + 24, 8);
		dstrsz = rd(sh + 32, 8);
		for (i = 0; i + 16 <= dynsz; i += 16) {
			p = buf + dynoff + i;
			if (rd(p, 8) == DT_SONAME && rd(p + 8, 8) < dstrsz && dstroff <= len &&
			    dstrsz <= len - dstroff &&
			    memchr(buf + dstroff + rd(p + 8, 8), 0, (size_t)(dstrsz - rd(p + 8, 8))))
				soname = (const char *)(buf + dstroff + rd(p + 8, 8));
		}
	}
	for (i = 0; i < (u64)nneeded; i++)
		if (!strcmp(needed[i], soname))
			break;
	if (i == (u64)nneeded) {
		needed = xrealloc(needed, sizeof(*needed) * (size_t)(nneeded + 1));
		needed[nneeded++] = xstrdup(soname);
	}
	dynamic = 1;
	for (i = 1; i < symsz / 24; i++) {
		p = buf + symoff + i * 24;
		nameoff = rd(p, 4);
		info = p[4];
		shndx = (u32)rd(p + 6, 2);
		bind = info >> 4;
		type = info & 15;
		if (shndx == SHN_UNDEF || (bind != STB_GLOBAL && bind != STB_WEAK))
			continue;
		if (type == STT_TLS || type == STT_SECTION || type == STT_FILE)
			continue;
		if ((p[5] & 3) == 1 || (p[5] & 3) == 2)
			continue;
		if (nameoff >= strsz || !memchr(buf + stroff + nameoff, 0, (size_t)(strsz - nameoff)))
			continue;
		name = (const char *)(buf + stroff + nameoff);
		if (name[0] == 0)
			continue;
		g = gsym_get(name);
		if (g->state != G_UNDEF)
			continue;
		g->state = G_DEF;
		g->imp = 1;
		g->dso = nneeded;
		g->bind = bind;
		g->type = type == 10 ? STT_FUNC : type;
		g->shndx = SHN_ABS;
		g->value = rd(p + 8, 8);
		g->size = rd(p + 16, 8);
	}
}

int dyn_used(const struct gsym *g)
{
	return g->plt >= 0 || g->copy || g->dynused || g->got >= 0;
}

static void plt_need(struct gsym *g)
{
	if (g->plt < 0) {
		g->plt = nplt++;
		g->pltgot = ngot++;
	}
	g->dynused = 1;
}

void dyn_scan_reloc(struct input *in, struct isec *t, int calc, int size, u32 symidx, u64 off, s64 addend)
{
	struct isym *s;
	struct gsym *g;
	int imp;

	if (calc == C_TPOFF || calc == C_TPOFFPOS || calc == C_TPSLOTPC || calc == C_TPSLOT ||
	    calc == C_TPSLOTABS) {
		err("%s: thread-local relocations are not supported when linking dynamically", in->name);
		return;
	}
	if (!(t->flags & SHF_ALLOC))
		return;
	s = &in->syms[symidx];
	g = s->g;
	if (g && g->state == G_UNDEF)
		return;
	imp = g && g->imp;
	if (calc == C_PCREL) {
		if (!imp)
			return;
		if (g->type != STT_OBJECT)
			plt_need(g);
		else if (opt_shared)
			err("%s: relocation against shared symbol `%s' in %s requires -fPIC", in->name,
			    g->name, t->name);
		else
			g->copy = 1;
		return;
	}
	if (calc != C_ABS)
		return;
	if (opt_shared) {
		if (g ? (!imp && g->state == G_DEF && g->shndx == SHN_ABS) : s->shndx == SHN_ABS)
			return;
		if (size != 8) {
			err("%s: relocation in %s needs a text relocation; recompile with -fPIC", in->name,
			    t->name);
			return;
		}
		if (imp) {
			g->dynused = 1;
			add_drel(DK_SYM, in, s, t, off, g, -1, addend);
		} else {
			add_drel(DK_REL, in, s, t, off, g, -1, addend);
		}
		return;
	}
	if (!imp)
		return;
	if (g->type == STT_OBJECT)
		g->copy = 1;
	else
		plt_need(g);
}

static int exported(const struct gsym *g)
{
	if (g->imp)
		return g->copy;
	if (g->linker || g->hidden || g->type == STT_TLS)
		return 0;
	if (!opt_shared && !opt_exportdyn)
		return 0;
	if (g->state == G_COMMON)
		return 1;
	if (g->state != G_DEF)
		return 0;
	if (g->shndx == SHN_ABS)
		return 1;
	return g->obj->secs[g->shndx].live;
}

void dyn_prepare(void)
{
	struct osec *o;
	struct gsym *g;
	struct gsym *l;
	struct gsym **leaders;
	struct input *in;
	struct isym *s;
	struct drel *d;
	long i;
	long j;
	long k;
	long nlead;
	size_t n;
	int ndyn;

	if (!dynamic)
		return;
	leaders = xalloc(sizeof(*leaders) * (size_t)(ngsyms + 1));
	nlead = 0;
	for (i = 0; i < ngsyms; i++)
		if (gsyms[i]->imp && gsyms[i]->copy)
			leaders[nlead++] = gsyms[i];
	if (nlead) {
		for (i = 0; i < ngsyms; i++) {
			g = gsyms[i];
			if (!g->imp || g->copy || g->type != STT_OBJECT)
				continue;
			for (j = 0; j < nlead; j++) {
				l = leaders[j];
				if (l->dso == g->dso && l->value == g->value) {
					g->copy = 1;
					g->copylead = l;
					break;
				}
			}
		}
		for (i = 0; i < nlead; i++) {
			for (j = 0; j < i; j++) {
				if (leaders[i]->dso == leaders[j]->dso &&
				    leaders[i]->value == leaders[j]->value) {
					leaders[i]->copylead = leaders[j]->copylead ? leaders[j]->copylead : leaders[j];
					break;
				}
			}
		}
	}
	for (i = 0; i < ndrels; i++) {
		d = &drels[i];
		if (d->g && d->kind == DK_REL && exported(d->g))
			d->kind = DK_SYM;
	}
	for (i = 0; i < ngsyms; i++) {
		g = gsyms[i];
		if (g->got >= 0) {
			if (g->imp && !g->copy) {
				g->dynused = 1;
				add_drel(DK_GOTSYM, NULL, NULL, NULL, 0, g, g->got, 0);
			} else if (opt_shared && !g->imp && !g->linker &&
				   (g->state == G_COMMON ||
				    (g->state == G_DEF && g->shndx != SHN_ABS))) {
				add_drel(exported(g) ? DK_GOTSYM : DK_GOTREL, NULL, NULL, NULL, 0, g, g->got, 0);
			}
		}
		if (g->plt >= 0)
			add_drel(DK_GOTSYM, NULL, NULL, NULL, 0, g, g->pltgot, 0);
		if (g->copy && !g->copylead)
			add_drel(DK_COPYREL, NULL, NULL, NULL, 0, g, -1, 0);
	}
	if (opt_shared) {
		for (k = 0; k < ninputs; k++) {
			in = inputs[k];
			for (i = 0; i < in->nsym; i++) {
				s = &in->syms[i];
				if (!s->g && s->got >= 0 && s->shndx != SHN_ABS)
					add_drel(DK_GOTREL, in, s, NULL, 0, NULL, s->got, 0);
			}
		}
	}

	ndsyms = 0;
	dsyms = xalloc(sizeof(*dsyms) * (size_t)(ngsyms + 1));
	dexp = xalloc((size_t)ngsyms + 1);
	dname = xalloc(sizeof(*dname) * (size_t)(ngsyms + 1));
	for (i = 0; i < ngsyms; i++) {
		if (exported(gsyms[i])) {
			dsyms[ndsyms] = gsyms[i];
			dexp[ndsyms++] = 1;
		}
	}
	for (i = 0; i < ngsyms; i++) {
		g = gsyms[i];
		if (g->imp && !g->copy && g->dynused) {
			dsyms[ndsyms] = g;
			dexp[ndsyms++] = 0;
		}
	}
	buf_add(&dynstr, "", 1);
	for (i = 0; i < ndsyms; i++) {
		dsyms[i]->dynidx = (u32)(i + 1);
		dname[i] = (u32)buf_str(&dynstr, dsyms[i]->name);
	}
	needoff = xalloc(sizeof(*needoff) * (size_t)(nneeded + 1));
	for (i = 0; i < nneeded; i++)
		needoff[i] = (u32)buf_str(&dynstr, needed[i]);
	if (opt_shared && opt_soname)
		sonameoff = (u32)buf_str(&dynstr, opt_soname);
	if (opt_rpath)
		rpathoff = (u32)buf_str(&dynstr, opt_rpath);

	o = &osecs[O_DYNSYM];
	o->size = (u64)(ndsyms + 1) * 24;
	o->align = 8;
	o->info = 1;
	o = &osecs[O_DYNSTR];
	o->size = dynstr.len;
	o = &osecs[O_HASH];
	nbucket = (u32)(((ndsyms + 1) / 2) | 1);
	o->size = ((u64)2 + nbucket + (u64)ndsyms + 1) * 4;
	o->align = 8;
	o = &osecs[O_RELADYN];
	o->size = (u64)ndrels * 24;
	o->align = 8;
	ndyn = nneeded + 5 + (ndrels ? 3 : 0) + 4 + (opt_shared && opt_soname ? 1 : 0) +
	       (opt_rpath ? 1 : 0) + (opt_shared ? 0 : 1);
	o = &osecs[O_DYNAMIC];
	o->size = (u64)ndyn * 16;
	o->align = 8;
	if (nplt) {
		osecs[O_PLT].size = (u64)nplt * 8;
		osecs[O_PLT].align = 16;
	}
	if (!opt_shared) {
		interp_path = opt_interp ? opt_interp : "/lib64/ld-linux-x86-64.so.2";
		n = strlen(interp_path) + 1;
		osecs[O_INTERP].size = n;
	}
}

static u32 elf_hash(const char *n)
{
	u32 h;
	u32 g;

	h = 0;
	while (*n) {
		h = (h << 4) + (unsigned char)*n++;
		g = h & 0xf0000000U;
		if (g)
			h ^= g >> 24;
		h &= ~g;
	}
	return h;
}

static unsigned char *dt(unsigned char *p, u64 tag, u64 val)
{
	wr(p, 8, tag);
	wr(p + 8, 8, val);
	return p + 16;
}

void dyn_finish(void)
{
	struct osec *o;
	struct gsym *g;
	struct drel *d;
	unsigned char *p;
	unsigned char *q;
	u64 P;
	u64 S;
	u64 addend;
	u64 rel;
	u32 type;
	u32 sym;
	u32 shndx;
	u32 h;
	long i;

	if (!dynamic)
		return;
	o = &osecs[O_DYNSYM];
	for (i = 0; i < ndsyms; i++) {
		g = dsyms[i];
		p = o->buf + (size_t)(i + 1) * 24;
		wr(p, 4, dname[i]);
		if (dexp[i]) {
			p[4] = (unsigned char)((g->bind << 4) | (g->type & 15));
			shndx = g->osec && g->osec->shidx ? (u32)g->osec->shidx : SHN_ABS;
			wr(p + 6, 2, shndx);
			wr(p + 8, 8, g->addr);
			wr(p + 16, 8, g->size);
		} else {
			p[4] = (unsigned char)((STB_GLOBAL << 4) | (g->type & 15));
		}
	}
	memcpy(osecs[O_DYNSTR].buf, dynstr.p, dynstr.len);

	o = &osecs[O_HASH];
	wr(o->buf, 4, nbucket);
	wr(o->buf + 4, 4, (u64)ndsyms + 1);
	for (i = 1; i <= ndsyms; i++) {
		h = elf_hash(dsyms[i - 1]->name) % nbucket;
		p = o->buf + 8 + 4 * (size_t)h;
		q = o->buf + 8 + 4 * (size_t)nbucket + 4 * (size_t)i;
		wr(q, 4, rd(p, 4));
		wr(p, 4, (u64)i);
	}

	o = &osecs[O_RELADYN];
	for (i = 0; i < ndrels; i++) {
		d = &drels[i];
		p = o->buf + 24 * (size_t)i;
		if (d->slot >= 0)
			P = osecs[O_GOT].addr + (u64)d->slot * 8;
		else if (d->kind == DK_COPYREL)
			P = d->g->addr;
		else
			P = d->sec->out->addr + d->sec->outoff + d->off;
		sym = 0;
		type = 0;
		addend = 0;
		S = 0;
		switch (d->kind) {
		case DK_REL:
		case DK_GOTREL:
			if (d->g)
				S = d->g->addr;
			else
				sym_value(d->in, d->is, &S);
			type = R_X86_64_RELATIVE;
			addend = S + (d->kind == DK_REL ? (u64)d->addend : 0);
			break;
		case DK_SYM:
			type = R_X86_64_64;
			sym = d->g->dynidx;
			addend = (u64)d->addend;
			break;
		case DK_GOTSYM:
			type = R_X86_64_GLOB_DAT;
			sym = d->g->dynidx;
			break;
		case DK_COPYREL:
			type = R_X86_64_COPY;
			sym = d->g->dynidx;
			break;
		}
		wr(p, 8, P);
		wr(p + 8, 8, ((u64)sym << 32) | type);
		wr(p + 16, 8, addend);
	}

	p = osecs[O_DYNAMIC].buf;
	for (i = 0; i < nneeded; i++)
		p = dt(p, DT_NEEDED, needoff[i]);
	if (opt_shared && opt_soname)
		p = dt(p, DT_SONAME, sonameoff);
	if (opt_rpath)
		p = dt(p, DT_RUNPATH, rpathoff);
	p = dt(p, DT_HASH, osecs[O_HASH].addr);
	p = dt(p, DT_STRTAB, osecs[O_DYNSTR].addr);
	p = dt(p, DT_SYMTAB, osecs[O_DYNSYM].addr);
	p = dt(p, DT_STRSZ, osecs[O_DYNSTR].size);
	p = dt(p, DT_SYMENT, 24);
	if (ndrels) {
		p = dt(p, DT_RELA, osecs[O_RELADYN].addr);
		p = dt(p, DT_RELASZ, osecs[O_RELADYN].size);
		p = dt(p, DT_RELAENT, 24);
	}
	p = dt(p, DT_BIND_NOW, 0);
	p = dt(p, DT_FLAGS, DF_BIND_NOW);
	p = dt(p, DT_FLAGS_1, DF_1_NOW);
	if (!opt_shared)
		p = dt(p, DT_DEBUG, 0);
	dt(p, DT_NULL, 0);

	for (i = 0; i < ngsyms; i++) {
		g = gsyms[i];
		if (g->plt < 0)
			continue;
		p = osecs[O_PLT].buf + (size_t)g->plt * 8;
		rel = osecs[O_GOT].addr + (u64)g->pltgot * 8 - (osecs[O_PLT].addr + (u64)g->plt * 8 + 6);
		p[0] = 0xff;
		p[1] = 0x25;
		wr(p + 2, 4, rel);
		p[6] = 0xcc;
		p[7] = 0xcc;
	}
	if (!opt_shared)
		memcpy(osecs[O_INTERP].buf, interp_path, strlen(interp_path) + 1);
}
