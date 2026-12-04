#ifndef AS_H
#define AS_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <limits.h>
#include <strings.h>

#if ULONG_MAX <= 0xffffffffUL
#error niras needs a host where unsigned long has at least 64 bits
#endif

typedef unsigned long u64;
typedef long s64;
typedef unsigned int u32;

/* ---- ELF constants used by the object writer ---- */

#define ELFCLASS32 1
#define ELFCLASS64 2
#define ET_REL 1
#define EM_386 3
#define EM_X86_64 62

#define SHT_NULL 0
#define SHT_PROGBITS 1
#define SHT_SYMTAB 2
#define SHT_STRTAB 3
#define SHT_RELA 4
#define SHT_NOTE 7
#define SHT_NOBITS 8
#define SHT_REL 9
#define SHT_INIT_ARRAY 14
#define SHT_FINI_ARRAY 15
#define SHT_PREINIT_ARRAY 16
#define SHT_GROUP 17
#define SHT_X86_64_UNWIND 0x70000001

#define SHF_WRITE 0x1
#define SHF_ALLOC 0x2
#define SHF_EXECINSTR 0x4
#define SHF_MERGE 0x10
#define SHF_STRINGS 0x20
#define SHF_INFO_LINK 0x40
#define SHF_LINK_ORDER 0x80
#define SHF_GROUP 0x200
#define SHF_TLS 0x400
#define SHF_EXCLUDE 0x80000000UL
#define SHF_GNU_RETAIN 0x200000

#define SHN_ABS 0xfff1
#define SHN_COMMON 0xfff2

#define STB_LOCAL 0
#define STB_GLOBAL 1
#define STB_WEAK 2
#define STT_NOTYPE 0
#define STT_OBJECT 1
#define STT_FUNC 2
#define STT_SECTION 3
#define STT_FILE 4
#define STT_COMMON 5
#define STT_TLS 6
#define STT_GNU_IFUNC 10
#define STV_DEFAULT 0
#define STV_INTERNAL 1
#define STV_HIDDEN 2
#define STV_PROTECTED 3

/* ---- relocation specifiers (sym@NAME) ---- */

enum {
	SP_NONE, SP_PLT, SP_GOT, SP_GOTOFF, SP_GOTPCREL, SP_GOTPC, SP_TPOFF,
	SP_NTPOFF, SP_GOTTPOFF, SP_GOTNTPOFF, SP_INDNTPOFF, SP_TLSGD,
	SP_TLSLD, SP_TLSLDM, SP_DTPOFF, SP_TLSDESC, SP_SIZE, SP_PLTOFF
};

/* ---- expressions ---- */

enum {
	N_NUM, N_SYM, N_ADD, N_SUB, N_MUL, N_DIV, N_MOD, N_SHL, N_SHR, N_AND,
	N_OR, N_XOR, N_NEG, N_NOT, N_LNOT, N_EQ, N_NE, N_LT, N_LE, N_GT, N_GE,
	N_LAND, N_LOR
};

struct sym;
struct section;
struct frag;

struct node {
	int op;
	struct node *l;
	struct node *r;
	struct sym *s;
	s64 n;
	int spec;
};

struct val {
	s64 add;
	struct sym *s1;
	struct sym *s2;
	int spec;
};

/* ---- symbols ---- */

enum { SY_UNDEF, SY_LABEL, SY_ABS, SY_EQU, SY_COMMON };

struct sym {
	char *name;
	struct sym *hnext;
	struct sym *lnext;
	int kind;
	struct section *sec;
	struct frag *frag;
	u64 off;
	s64 value;
	struct node *expr;
	int busy;
	int bind;
	int type;
	int vis;
	u64 size;
	struct node *sizeexpr;
	u64 calign;
	int used;
	int rel_used;
	int redef;
	int idx;
	int is_tmp;
	int is_sect;
	int in_symtab;
	int declared_local;
	struct sym *alias_of;
};

/* ---- sections and fragments ---- */

enum { F_DATA, F_ALIGN, F_BRANCH, F_FILL, F_ORG };
enum { BK_JMP, BK_JCC };

struct fixup;

struct frag {
	int kind;
	struct frag *next;
	u64 base;
	unsigned char *buf;
	u64 len;
	u64 cap;
	u64 align;
	u64 maxskip;
	int fillset;
	int fillbyte;
	int fillsize;
	u64 fillcount;
	u64 fillval;
	int bk;
	int cc;
	int near;
	int bnop;
	unsigned char bpfx[4];
	int nbpfx;
	struct node *target;
	int spec;
	u64 orgoff;
	struct sym *orgsym;
	int line;
	const char *file;
	u64 size;
	int pass;
};

struct section {
	char *name;
	struct section *next;
	u32 type;
	u64 flags;
	u64 entsize;
	u64 align;
	struct frag *first;
	struct frag *last;
	struct fixup *fix;
	struct fixup *fixtail;
	u64 size;
	int shndx;
	int relshndx;
	struct sym *secsym;
	char *group;
	int comdat;
	struct sym *groupsym;
	int grpshndx;
	struct section *linkorder;
	char *linkname;
	int is_code;
	int nrel;
	unsigned char *image;
	struct reloc *rel;
	long nrel_used;
	long caprel;
};

struct fixup {
	struct fixup *next;
	struct frag *frag;
	u64 off;
	int size;
	int pcrel;
	s64 adj;
	struct node *e;
	int rtype;
	int sign;
	int line;
	const char *file;
};

struct reloc {
	u64 off;
	struct sym *sym;
	int type;
	s64 addend;
};

/* ---- registers and operands ---- */

enum {
	RC_NONE, RC_R8, RC_R8H, RC_R16, RC_R32, RC_R64, RC_SEG, RC_CR, RC_DR,
	RC_MM, RC_XMM, RC_YMM, RC_ST, RC_RIP, RC_RIZ
};

struct regdef {
	const char *name;
	int cls;
	int num;
};

enum { OP_NONE, OP_REG, OP_IMM, OP_MEM };

struct operand {
	int kind;
	int regcls;
	int regnum;
	struct node *e;
	int hasdisp;
	int seg;
	int base;
	int basecls;
	int index;
	int indexcls;
	int scale;
	int rip;
	int size;
	int indirect;
	int spec;
	int stnum;
};

struct prefixes {
	int lock;
	int rep;
	int repne;
	int seg;
	int data16;
	int addr32;
	int notrack;
	int bnd;
	int xacq;
	int xrel;
};

/* ---- globals ---- */

extern int mode;
extern int intel_syntax;
extern int noprefix;
extern int nerrors;
extern int nwarnings;
extern int opt_nowarn;
extern const char *cur_file;
extern int cur_line;
extern struct section *cur_sec;
extern struct section *sections;
extern struct sym *symlist;
extern long loclabel_count;
extern int in_cfi_text;

/* util.c */
void die(const char *fmt, ...);
void err(const char *fmt, ...);
void warn(const char *fmt, ...);
void *xalloc(size_t n);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);
unsigned char *read_file(const char *path, size_t *len);
void put_le(unsigned char *p, int n, u64 v);
u64 get_le(const unsigned char *p, int n);
char *xasprintf(const char *fmt, ...);

/* sym.c */
struct sym *sym_lookup(const char *name);
struct sym *sym_get(const char *name);
struct sym *sym_new_tmp(void);
void sym_define_label(struct sym *s);
struct section *sec_get(const char *name, u32 type, u64 flags, int *created);
struct section *sec_find(const char *name);
void sec_switch(struct section *s);
void sec_defaults(const char *name, u32 *type, u64 *flags);
struct frag *frag_new(int kind);
struct frag *frag_data(void);
void emit_bytes(const void *p, size_t n);
void emit_byte(int b);
void emit_int(int n, u64 v);
u64 cur_offset(void);
struct fixup *add_fixup(int size, int pcrel, s64 adj, struct node *e, int rtype);
struct fixup *add_fixup_at(struct frag *f, u64 off, int size, int pcrel, s64 adj,
			   struct node *e, int rtype);
int is_local_name(const char *name);
void sym_set_type(struct sym *s, int type);
int loclabel_define(long n);
struct sym *loclabel_ref(long n, int forward);

/* expr.c */
struct node *node_num(s64 n);
struct node *node_sym(struct sym *s, int spec);
struct node *node_bin(int op, struct node *l, struct node *r);
struct node *parse_expr(const char **pp);
struct node *parse_expr_term(const char **pp);
int eval_node(const struct node *e, int final, struct val *v);
int node_const(const struct node *e, s64 *out);
int expr_to_const(struct node *e, s64 *out);
u64 sym_offset(const struct sym *s);
int sym_is_defined(const struct sym *s);
void skip_ws(const char **pp);
int parse_ident(const char **pp, char *buf, size_t n);
int is_ident_start(int c);
int is_ident_char(int c);
s64 parse_const_expr(const char **pp);

/* reg.c */
const struct regdef *reg_lookup(const char *name, size_t len);
int parse_operand(const char **pp, struct operand *op);
int parse_operands(const char **pp, struct operand *ops, int max);

/* insn.c */
void insn_init(void);
void insn_assemble(const char *mn, struct operand *ops, int nops, struct prefixes *pfx);
int is_prefix_word(const char *w);
int is_insn_name(const char *w);

/* asm.c */
void asm_file(const char *path);
void asm_add_incdir(const char *d);
const char *asm_source_name(void);
void asm_string_init(void);
void set_mode(int m);
void asm_finish(void);
int cond_depth(void);

/* cfi.c */
void cfi_directive(const char *name, const char **pp);
void cfi_finish(void);
int cfi_is_directive(const char *name);

/* elf.c */
void layout_sections(void);
void write_object(const char *path);
void resolve_symbols_final(void);
u64 section_size(struct section *s);
void frag_final_base(struct section *s);

#endif
