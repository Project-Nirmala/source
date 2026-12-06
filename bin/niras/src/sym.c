#include "as.h"

#define HASHSZ 4096

static struct sym *htab[HASHSZ];
static struct sym *symtail;
struct sym *symlist;
struct section *sections;
static struct section *sectail;
struct section *cur_sec;
static long tmpcount;
static long *loccount;
static long caploc;

static unsigned hash_str(const char *s)
{
	unsigned h;

	h = 5381;
	while (*s)
		h = h * 33 + (unsigned char)*s++;
	return h;
}

struct sym *sym_lookup(const char *name)
{
	struct sym *s;

	for (s = htab[hash_str(name) % HASHSZ]; s; s = s->hnext)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

static struct sym *sym_make(const char *name)
{
	struct sym *s;
	unsigned h;

	s = xalloc(sizeof(*s));
	s->name = xstrdup(name);
	s->bind = STB_LOCAL;
	s->idx = -1;
	h = hash_str(name) % HASHSZ;
	s->hnext = htab[h];
	htab[h] = s;
	if (symtail)
		symtail->lnext = s;
	else
		symlist = s;
	symtail = s;
	return s;
}

struct sym *sym_get(const char *name)
{
	struct sym *s;

	s = sym_lookup(name);
	return s ? s : sym_make(name);
}

struct sym *sym_new_tmp(void)
{
	struct sym *s;
	char name[48];

	sprintf(name, ".Ltmp.%ld", tmpcount++);
	s = sym_make(name);
	s->is_tmp = 1;
	return s;
}

int is_local_name(const char *name)
{
	return name[0] == '.' && name[1] == 'L';
}

void sym_set_type(struct sym *s, int type)
{
	s->type = type;
}

/* ---- sections ---- */

void sec_defaults(const char *name, u32 *type, u64 *flags)
{
	*type = SHT_PROGBITS;
	*flags = 0;
	if (strcmp(name, ".text") == 0 || strncmp(name, ".text.", 6) == 0 ||
	    strncmp(name, ".gnu.linkonce.t.", 16) == 0 ||
	    strcmp(name, ".init") == 0 || strcmp(name, ".fini") == 0)
		*flags = SHF_ALLOC | SHF_EXECINSTR;
	else if (strcmp(name, ".data") == 0 || strncmp(name, ".data.", 6) == 0 ||
		 strcmp(name, ".ctors") == 0 || strcmp(name, ".dtors") == 0 ||
		 strncmp(name, ".gnu.linkonce.d.", 16) == 0)
		*flags = SHF_ALLOC | SHF_WRITE;
	else if (strcmp(name, ".bss") == 0 || strncmp(name, ".bss.", 5) == 0) {
		*type = SHT_NOBITS;
		*flags = SHF_ALLOC | SHF_WRITE;
	} else if (strcmp(name, ".rodata") == 0 || strncmp(name, ".rodata.", 8) == 0 ||
		   strcmp(name, ".eh_frame") == 0 ||
		   strncmp(name, ".gnu.linkonce.r.", 16) == 0)
		*flags = SHF_ALLOC;
	else if (strcmp(name, ".tdata") == 0 || strncmp(name, ".tdata.", 7) == 0)
		*flags = SHF_ALLOC | SHF_WRITE | SHF_TLS;
	else if (strcmp(name, ".tbss") == 0 || strncmp(name, ".tbss.", 6) == 0) {
		*type = SHT_NOBITS;
		*flags = SHF_ALLOC | SHF_WRITE | SHF_TLS;
	} else if (strncmp(name, ".init_array", 11) == 0) {
		*type = SHT_INIT_ARRAY;
		*flags = SHF_ALLOC | SHF_WRITE;
	} else if (strncmp(name, ".fini_array", 11) == 0) {
		*type = SHT_FINI_ARRAY;
		*flags = SHF_ALLOC | SHF_WRITE;
	} else if (strncmp(name, ".preinit_array", 14) == 0) {
		*type = SHT_PREINIT_ARRAY;
		*flags = SHF_ALLOC | SHF_WRITE;
	} else if (strncmp(name, ".note", 5) == 0) {
		*type = SHT_NOTE;
	}
}

struct section *sec_find(const char *name)
{
	struct section *s;

	for (s = sections; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

struct section *sec_get(const char *name, u32 type, u64 flags, int *created)
{
	struct section *s;
	struct sym *sy;

	s = sec_find(name);
	if (created)
		*created = (s == NULL);
	if (s)
		return s;
	s = xalloc(sizeof(*s));
	s->name = xstrdup(name);
	s->type = type;
	s->flags = flags;
	s->align = 1;
	s->is_code = (flags & SHF_EXECINSTR) != 0;
	if (sectail)
		sectail->next = s;
	else
		sections = s;
	sectail = s;
	sy = xalloc(sizeof(*sy));
	sy->name = xstrdup(name);
	sy->kind = SY_LABEL;
	sy->sec = s;
	sy->type = STT_SECTION;
	sy->is_sect = 1;
	sy->idx = -1;
	s->secsym = sy;
	return s;
}

void sec_switch(struct section *s)
{
	cur_sec = s;
}

/* ---- fragments ---- */

struct frag *frag_new(int kind)
{
	struct frag *f;

	if (!cur_sec)
		die("no current section");
	f = xalloc(sizeof(*f));
	f->kind = kind;
	f->line = cur_line;
	f->file = cur_file;
	if (cur_sec->last)
		cur_sec->last->next = f;
	else
		cur_sec->first = f;
	cur_sec->last = f;
	return f;
}

struct frag *frag_data(void)
{
	if (!cur_sec)
		die("no current section");
	if (cur_sec->last && cur_sec->last->kind == F_DATA)
		return cur_sec->last;
	return frag_new(F_DATA);
}

void emit_bytes(const void *p, size_t n)
{
	struct frag *f;

	f = frag_data();
	if (f->len + n > f->cap) {
		f->cap = (f->len + n) * 2 + 64;
		f->buf = xrealloc(f->buf, (size_t)f->cap);
	}
	if (n)
		memcpy(f->buf + f->len, p, n);
	f->len += n;
}

void emit_byte(int b)
{
	unsigned char c;

	c = (unsigned char)b;
	emit_bytes(&c, 1);
}

void emit_int(int n, u64 v)
{
	unsigned char t[8];

	put_le(t, n, v);
	emit_bytes(t, (size_t)n);
}

u64 cur_offset(void)
{
	struct frag *f;
	u64 n;

	n = 0;
	for (f = cur_sec ? cur_sec->first : NULL; f; f = f->next)
		n += f->kind == F_DATA ? f->len : 0;
	return n;
}

void sym_define_label(struct sym *s)
{
	struct frag *f;

	if (s->kind == SY_LABEL || s->kind == SY_ABS || s->kind == SY_EQU ||
	    s->kind == SY_COMMON) {
		if (s->kind == SY_EQU && s->redef) {
			s->kind = SY_UNDEF;
		} else {
			err("symbol `%s' is already defined", s->name);
			return;
		}
	}
	if (!cur_sec)
		die("label `%s' outside of any section", s->name);
	f = frag_data();
	s->kind = SY_LABEL;
	s->sec = cur_sec;
	s->frag = f;
	s->off = f->len;
}

struct fixup *add_fixup_at(struct frag *f, u64 off, int size, int pcrel, s64 adj,
			   struct node *e, int rtype)
{
	struct fixup *x;

	x = xalloc(sizeof(*x));
	x->frag = f;
	x->off = off;
	x->size = size;
	x->pcrel = pcrel;
	x->adj = adj;
	x->e = e;
	x->rtype = rtype;
	x->line = cur_line;
	x->file = cur_file;
	if (cur_sec->fixtail)
		cur_sec->fixtail->next = x;
	else
		cur_sec->fix = x;
	cur_sec->fixtail = x;
	return x;
}

struct fixup *add_fixup(int size, int pcrel, s64 adj, struct node *e, int rtype)
{
	struct frag *f;

	f = frag_data();
	return add_fixup_at(f, f->len, size, pcrel, adj, e, rtype);
}

/* ---- numeric local labels: 1: 1b 1f ---- */

static void grow_loc(long n)
{
	long old;

	if (n < caploc)
		return;
	old = caploc;
	caploc = n * 2 + 16;
	loccount = xrealloc(loccount, sizeof(*loccount) * (size_t)caploc);
	memset(loccount + old, 0, sizeof(*loccount) * (size_t)(caploc - old));
}

static struct sym *loc_sym(long n, long k)
{
	char name[64];

	sprintf(name, ".LL%ld\001%ld", n, k);
	return sym_get(name);
}

int loclabel_define(long n)
{
	struct sym *s;

	grow_loc(n);
	loccount[n]++;
	s = loc_sym(n, loccount[n]);
	sym_define_label(s);
	return 1;
}

struct sym *loclabel_ref(long n, int forward)
{
	grow_loc(n);
	if (!forward && loccount[n] == 0) {
		err("local label `%ldb' is not defined", n);
		return loc_sym(n, 0);
	}
	return loc_sym(n, forward ? loccount[n] + 1 : loccount[n]);
}
