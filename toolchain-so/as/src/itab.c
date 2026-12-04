#include "insn.h"

#define HSZ 2048

static struct ient *head[HSZ];
static struct ient *tail[HSZ];

static unsigned hstr(const char *s)
{
	unsigned h;

	h = 5381;
	while (*s)
		h = h * 33 + (unsigned char)*s++;
	return h % HSZ;
}

static const struct { const char *n; int t; } toknames[] = {
	{ "r8", T_R8 }, { "r16", T_R16 }, { "r32", T_R32 }, { "r64", T_R64 },
	{ "rv", T_RV }, { "rm8", T_RM8 }, { "rm16", T_RM16 }, { "rm32", T_RM32 },
	{ "rm64", T_RM64 }, { "rmv", T_RMV }, { "rr8", T_RR8 }, { "rr16", T_RR16 },
	{ "rr32", T_RR32 }, { "rr64", T_RR64 }, { "rrv", T_RRV }, { "rrn", T_RRN },
	{ "m", T_M }, { "m8", T_M8 }, { "m16", T_M16 }, { "m32", T_M32 },
	{ "m64", T_M64 }, { "m80", T_M80 }, { "m128", T_M128 }, { "m256", T_M256 },
	{ "ib", T_IB }, { "iw", T_IW }, { "id", T_ID }, { "iq", T_IQ },
	{ "iv", T_IV }, { "ivq", T_IVQ }, { "sb", T_SB }, { "one", T_ONE },
	{ "al", T_AL }, { "cl", T_CL }, { "dx", T_DX }, { "ax", T_AX }, { "av", T_AV },
	{ "st0", T_ST0 }, { "sti", T_STI }, { "sreg", T_SREG }, { "es", T_ES },
	{ "cs", T_CS }, { "ss", T_SS }, { "ds", T_DS }, { "fs", T_FS },
	{ "gs", T_GS }, { "cr", T_CR }, { "dr", T_DR }, { "mm", T_MM },
	{ "mmrm", T_MMRM }, { "mmr", T_MMR }, { "xmm", T_XMM },
	{ "xmmrm", T_XMMRM }, { "xmmr", T_XMMR }, { "xmm0", T_XMM0 },
	{ "ymm", T_YMM }, { "ymmrm", T_YMMRM }, { "ymmr", T_YMMR },
	{ "moffs", T_MOFFS }
};

static int tok_by_name(const char *s, size_t n)
{
	size_t i;

	for (i = 0; i < sizeof(toknames) / sizeof(toknames[0]); i++)
		if (strlen(toknames[i].n) == n && strncmp(toknames[i].n, s, n) == 0)
			return toknames[i].t;
	die("itab: bad operand token `%.*s'", (int)n, s);
	return 0;
}

static int native_of(int t)
{
	switch (t) {
	case T_R8: case T_RM8: case T_RR8: case T_M8: case T_AL:
		return 8;
	case T_R16: case T_RM16: case T_RR16: case T_M16: case T_AX:
		return 16;
	case T_R32: case T_RM32: case T_RR32: case T_M32:
		return 32;
	case T_R64: case T_RM64: case T_RR64: case T_M64:
		return 64;
	}
	return 0;
}

static int is_v(int t)
{
	return t == T_RV || t == T_RMV || t == T_RRV || t == T_IV || t == T_IVQ ||
	       t == T_AV;
}

void itab_add(const char *mn, const char *ops, const char *enc)
{
	struct ient *e;
	const char *p;
	const char *q;
	char word[32];
	size_t n;
	unsigned h;
	int i;

	e = xalloc(sizeof(*e));
	e->mn = xstrdup(mn);
	e->plusr = -1;
	p = ops;
	while (*p) {
		q = strchr(p, ',');
		n = q ? (size_t)(q - p) : strlen(p);
		if (e->nop >= 4)
			die("itab: too many operands for %s", mn);
		e->tok[e->nop++] = (unsigned char)tok_by_name(p, n);
		p += n;
		if (*p == ',')
			p++;
	}
	p = enc;
	while (*p) {
		while (*p == ' ')
			p++;
		if (!*p)
			break;
		n = 0;
		while (p[n] && p[n] != ' ')
			n++;
		if (n >= sizeof(word))
			die("itab: token too long");
		memcpy(word, p, n);
		word[n] = 0;
		p += n;
		if (strcmp(word, "/r") == 0) {
			e->modrm = 1;
		} else if (strcmp(word, "/rr") == 0) {
			e->modrm = 3;
		} else if (word[0] == '/' && word[1] >= '0' && word[1] <= '7') {
			e->modrm = 2;
			e->digit = word[1] - '0';
		} else if (word[0] == '=' && isdigit((unsigned char)word[1])) {
			e->trail = atoi(word + 1) + 1;
		} else if (strcmp(word, "+r") == 0) {
			e->plusr = 1;
		} else if (strcmp(word, "+i") == 0) {
			e->plusi = 1;
		} else if (strcmp(word, "W") == 0) {
			e->flags |= IF_W;
		} else if (strcmp(word, "d64") == 0) {
			e->flags |= IF_D64;
		} else if (strcmp(word, "x32") == 0) {
			e->flags |= IF_X32;
		} else if (strcmp(word, "x64") == 0) {
			e->flags |= IF_X64;
		} else if (strcmp(word, "D32") == 0) {
			e->flags |= IF_D32;
		} else if (strcmp(word, "N16") == 0) {
			e->flags |= IF_N16;
		} else if (strcmp(word, "MOVABS") == 0) {
			e->flags |= IF_MOVABS;
		} else if (strcmp(word, "NOSFX") == 0) {
			e->flags |= IF_NOSFX;
		} else if (n == 2 && isxdigit((unsigned char)word[0]) &&
			   isxdigit((unsigned char)word[1])) {
			int b;

			b = (int)strtol(word, NULL, 16);
			if (e->nopc == 0 && (b == 0x66 || b == 0xf2 || b == 0xf3 || b == 0x9b) &&
			    e->npfx < 2)
				e->pfx[e->npfx++] = (unsigned char)b;
			else if (e->nopc < 4)
				e->opc[e->nopc++] = (unsigned char)b;
			else
				die("itab: too many opcode bytes for %s", mn);
		} else {
			die("itab: bad encoding token `%s' for %s", word, mn);
		}
	}
	for (i = 0; i < e->nop; i++) {
		if (is_v(e->tok[i]))
			e->hasv = 1;
		if (!e->native)
			e->native = native_of(e->tok[i]);
	}
	if (e->flags & IF_D64)
		e->hasv = 1;
	if (e->plusr >= 0) {
		for (i = 0; i < e->nop; i++)
			if (e->tok[i] == T_R8 || e->tok[i] == T_R16 || e->tok[i] == T_R32 ||
			    e->tok[i] == T_R64 || e->tok[i] == T_RV) {
				e->plusr = i;
				break;
			}
		if (i == e->nop)
			e->plusr = 0;
	}
	h = hstr(e->mn);
	if (tail[h])
		tail[h]->next = e;
	else
		head[h] = e;
	tail[h] = e;
}

const struct ient *itab_find(const char *mn)
{
	const struct ient *e;

	for (e = head[hstr(mn)]; e; e = e->next)
		if (strcmp(e->mn, mn) == 0)
			return e;
	return NULL;
}

static void addf(const char *mn, const char *ops, const char *fmt, ...)
{
	va_list ap;
	char buf[128];

	va_start(ap, fmt);
	vsprintf(buf, fmt, ap);
	va_end(ap);
	itab_add(mn, ops, buf);
}

static const char *ccnames[16][3] = {
	{ "o", 0, 0 }, { "no", 0, 0 }, { "b", "c", "nae" }, { "ae", "nb", "nc" },
	{ "e", "z", 0 }, { "ne", "nz", 0 }, { "be", "na", 0 }, { "a", "nbe", 0 },
	{ "s", 0, 0 }, { "ns", 0, 0 }, { "p", "pe", 0 }, { "np", "po", 0 },
	{ "l", "nge", 0 }, { "ge", "nl", 0 }, { "le", "ng", 0 }, { "g", "nle", 0 }
};

int cc_by_name(const char *n)
{
	int i;
	int k;

	for (i = 0; i < 16; i++)
		for (k = 0; k < 3; k++)
			if (ccnames[i][k] && strcmp(ccnames[i][k], n) == 0)
				return i;
	return -1;
}

struct nameenc { const char *n; const char *e; };


#define NELEM(a) (sizeof(a) / sizeof((a)[0]))

static void build_int(void)
{
	static const char *alu[8] = { "add", "or", "adc", "sbb", "and", "sub", "xor", "cmp" };
	static const char *shf[8] = { "rol", "ror", "rcl", "rcr", "shl", "shr", "shl", "sar" };
	static const char *un[8] = { 0, 0, "not", "neg", "mul", "imul", "div", "idiv" };
	static const struct nameenc zero[] = {
		{ "hlt", "f4" }, { "cmc", "f5" }, { "clc", "f8" }, { "stc", "f9" },
		{ "cli", "fa" }, { "sti", "fb" }, { "cld", "fc" }, { "std", "fd" },
		{ "nop", "90" }, { "pause", "f3 90" }, { "wait", "9b" }, { "fwait", "9b" },
		{ "lahf", "9f" }, { "sahf", "9e" }, { "cwtl", "98" }, { "cwde", "98" },
		{ "cbtw", "66 98" }, { "cbw", "66 98" }, { "cltq", "W 98 x64" },
		{ "cdqe", "W 98 x64" }, { "cwtd", "66 99" }, { "cwd", "66 99" },
		{ "cltd", "99" }, { "cdq", "99" }, { "cqto", "W 99 x64" }, { "cqo", "W 99 x64" },
		{ "ud2", "0f 0b" }, { "syscall", "0f 05" }, { "sysret", "0f 07" },
		{ "sysretq", "W 0f 07 x64" }, { "sysenter", "0f 34" }, { "sysexit", "0f 35" },
		{ "cpuid", "0f a2" }, { "rdtsc", "0f 31" }, { "rdtscp", "0f 01 f9" },
		{ "rdmsr", "0f 32" }, { "wrmsr", "0f 30" }, { "rdpmc", "0f 33" },
		{ "emms", "0f 77" }, { "lfence", "0f ae e8" }, { "mfence", "0f ae f0" },
		{ "sfence", "0f ae f8" }, { "clts", "0f 06" }, { "invd", "0f 08" },
		{ "wbinvd", "0f 09" }, { "swapgs", "0f 01 f8 x64" }, { "xgetbv", "0f 01 d0" },
		{ "xsetbv", "0f 01 d1" }, { "rsm", "0f aa" }, { "endbr64", "f3 0f 1e fa" },
		{ "endbr32", "f3 0f 1e fb" }, { "monitor", "0f 01 c8" }, { "mwait", "0f 01 c9" },
		{ "int3", "cc" }, { "xlat", "d7" }, { "xlatb", "d7" }, { "salc", "d6 x32" },
		{ "aaa", "37 x32" }, { "aas", "3f x32" }, { "daa", "27 x32" }, { "das", "2f x32" },
		{ "aam", "d4 0a x32" }, { "aad", "d5 0a x32" }, { "into", "ce x32" },
		{ "pusha", "60 x32" }, { "popa", "61 x32" }, { "pushal", "60 x32" },
		{ "popal", "61 x32" }, { "leave", "c9 d64" }, { "ret", "c3 d64" },
		{ "retf", "cb" }, { "lret", "cb" }, { "lretq", "W cb x64" }, { "iret", "cf" },
		{ "iretl", "cf" }, { "iretq", "W cf x64" }, { "pushf", "9c d64" },
		{ "popf", "9d d64" }, { "pushfq", "9c d64 x64" }, { "popfq", "9d d64 x64" },
		{ "pushfl", "9c x32" }, { "popfl", "9d x32" }, { "clac", "0f 01 ca" },
		{ "stac", "0f 01 cb" }, { "ud2a", "0f 0b" }, { "xend", "0f 01 d5" },
		{ "xtest", "0f 01 d6" }, { "vzeroupper", "c5 f8 77" }, { "vzeroall", "c5 fc 77" },
		{ "lfence_", "0f ae e8" }, { "getsec", "0f 37" }, { "rdpid_", "" },
		{ "ud1_", "0f b9" }, { "nopw_", "66 90" }, { "nopw", "66 90" },
		{ "data16_", "66" }, { "fnop", "d9 d0" }, { "fchs", "d9 e0" },
		{ "fabs", "d9 e1" }, { "ftst", "d9 e4" }, { "fxam", "d9 e5" },
		{ "fld1", "d9 e8" }, { "fldl2t", "d9 e9" }, { "fldl2e", "d9 ea" },
		{ "fldpi", "d9 eb" }, { "fldlg2", "d9 ec" }, { "fldln2", "d9 ed" },
		{ "fldz", "d9 ee" }, { "f2xm1", "d9 f0" }, { "fyl2x", "d9 f1" },
		{ "fptan", "d9 f2" }, { "fpatan", "d9 f3" }, { "fxtract", "d9 f4" },
		{ "fprem1", "d9 f5" }, { "fdecstp", "d9 f6" }, { "fincstp", "d9 f7" },
		{ "fprem", "d9 f8" }, { "fyl2xp1", "d9 f9" }, { "fsqrt", "d9 fa" },
		{ "fsincos", "d9 fb" }, { "frndint", "d9 fc" }, { "fscale", "d9 fd" },
		{ "fsin", "d9 fe" }, { "fcos", "d9 ff" }, { "fcompp", "de d9" },
		{ "fucompp", "da e9" }, { "fninit", "db e3" }, { "finit", "9b db e3" },
		{ "fnclex", "db e2" }, { "fclex", "9b db e2" }, { "fcom_", "d8 d1" },
		{ "femms", "0f 0e" }
	};
	char b1[64];
	char b2[64];
	int k;
	int cc;
	int n;
	size_t i;

	for (i = 0; i < NELEM(zero); i++) {
		if (strchr(zero[i].n, '_'))
			continue;
		itab_add(zero[i].n, "", zero[i].e);
	}
	for (k = 0; k < 8; k++) {
		const char *m = alu[k];
		int base = k * 8;

		addf(m, "rm8,r8", "%02x /r", base);
		addf(m, "rmv,rv", "%02x /r", base + 1);
		addf(m, "r8,rm8", "%02x /r", base + 2);
		addf(m, "rv,rmv", "%02x /r", base + 3);
		addf(m, "al,ib", "%02x", base + 4);
		addf(m, "rmv,sb", "83 /%d", k);
		addf(m, "av,iv", "%02x", base + 5);
		addf(m, "rm8,ib", "80 /%d", k);
		addf(m, "rmv,iv", "81 /%d", k);
	}
	for (k = 0; k < 8; k++) {
		if (!shf[k])
			continue;
		addf(shf[k], "rm8,one", "d0 /%d", k);
		addf(shf[k], "rmv,one", "d1 /%d", k);
		addf(shf[k], "rm8,cl", "d2 /%d", k);
		addf(shf[k], "rmv,cl", "d3 /%d", k);
		addf(shf[k], "rm8,ib", "c0 /%d", k);
		addf(shf[k], "rmv,ib", "c1 /%d", k);
		addf(shf[k], "rm8", "d0 /%d", k);
		addf(shf[k], "rmv", "d1 /%d", k);
		if (k == 4) {
			addf("sal", "rm8,one", "d0 /%d", k);
			addf("sal", "rmv,one", "d1 /%d", k);
			addf("sal", "rm8,cl", "d2 /%d", k);
			addf("sal", "rmv,cl", "d3 /%d", k);
			addf("sal", "rm8,ib", "c0 /%d", k);
			addf("sal", "rmv,ib", "c1 /%d", k);
			addf("sal", "rm8", "d0 /%d", k);
			addf("sal", "rmv", "d1 /%d", k);
		}
	}
	for (k = 2; k < 8; k++) {
		addf(un[k], "rm8", "f6 /%d", k);
		addf(un[k], "rmv", "f7 /%d", k);
	}
	itab_add("inc", "rm8", "fe /0");
	itab_add("inc", "rmv", "ff /0");
	itab_add("inc", "rv", "40 +r x32");
	itab_add("dec", "rm8", "fe /1");
	itab_add("dec", "rmv", "ff /1");
	itab_add("dec", "rv", "48 +r x32");
	itab_add("imul", "rv,rmv", "0f af /r");
	itab_add("imul", "rv,rmv,sb", "6b /r");
	itab_add("imul", "rv,rmv,iv", "69 /r");
	itab_add("imul", "rv,sb", "6b /rr");
	itab_add("imul", "rv,iv", "69 /rr");
	itab_add("test", "rm8,r8", "84 /r");
	itab_add("test", "rmv,rv", "85 /r");
	itab_add("test", "r8,rm8", "84 /r");
	itab_add("test", "rv,rmv", "85 /r");
	itab_add("test", "al,ib", "a8");
	itab_add("test", "av,iv", "a9");
	itab_add("test", "rm8,ib", "f6 /0");
	itab_add("test", "rmv,iv", "f7 /0");
	itab_add("xchg", "rm8,r8", "86 /r");
	itab_add("xchg", "rmv,rv", "87 /r");
	itab_add("xchg", "r8,rm8", "86 /r");
	itab_add("xchg", "rv,rmv", "87 /r");
	itab_add("xchg", "av,rv", "90 +r");
	itab_add("xchg", "rv,av", "90 +r");
	/* mov */
	itab_add("mov", "rm8,r8", "88 /r");
	itab_add("mov", "rmv,rv", "89 /r");
	itab_add("mov", "r8,rm8", "8a /r");
	itab_add("mov", "rv,rmv", "8b /r");
	itab_add("mov", "m16,sreg", "8c /r");
	itab_add("mov", "rr16,sreg", "66 8c /r");
	itab_add("mov", "rr32,sreg", "8c /r");
	itab_add("mov", "rr64,sreg", "W 8c /r");
	itab_add("mov", "sreg,rm16", "8e /r");
	itab_add("mov", "sreg,rr32", "8e /r");
	itab_add("mov", "sreg,rr64", "8e /r");
	itab_add("mov", "r8,ib", "b0 +r");
	itab_add("mov", "rv,ivq", "b8 +r");
	itab_add("mov", "rm8,ib", "c6 /0");
	itab_add("mov", "rmv,iv", "c7 /0");
	itab_add("mov", "al,moffs", "a0 x32");
	itab_add("mov", "av,moffs", "a1 x32");
	itab_add("mov", "moffs,al", "a2 x32");
	itab_add("mov", "moffs,av", "a3 x32");
	itab_add("movabs", "al,moffs", "a0 MOVABS");
	itab_add("movabs", "av,moffs", "a1 MOVABS");
	itab_add("movabs", "moffs,al", "a2 MOVABS");
	itab_add("movabs", "moffs,av", "a3 MOVABS");
	itab_add("movabs", "rv,ivq", "b8 +r x64");
	itab_add("mov", "cr,rrn", "0f 22 /r");
	itab_add("mov", "rrn,cr", "0f 20 /r");
	itab_add("mov", "dr,rrn", "0f 23 /r");
	itab_add("mov", "rrn,dr", "0f 21 /r");
	itab_add("movzx", "rv,rm8", "0f b6 /r");
	itab_add("movzx", "rv,rm16", "0f b7 /r N16");
	itab_add("movsx", "rv,rm8", "0f be /r");
	itab_add("movsx", "rv,rm16", "0f bf /r N16");
	itab_add("movsxd", "r64,rm32", "W 63 /r x64");
	itab_add("movslq", "r64,rm32", "W 63 /r x64");
	itab_add("movzbw", "r16,rm8", "66 0f b6 /r");
	itab_add("movzbl", "r32,rm8", "0f b6 /r");
	itab_add("movzbq", "r64,rm8", "W 0f b6 /r x64");
	itab_add("movzwl", "r32,rm16", "0f b7 /r");
	itab_add("movzwq", "r64,rm16", "W 0f b7 /r x64");
	itab_add("movsbw", "r16,rm8", "66 0f be /r");
	itab_add("movsbl", "r32,rm8", "0f be /r");
	itab_add("movsbq", "r64,rm8", "W 0f be /r x64");
	itab_add("movswl", "r32,rm16", "0f bf /r");
	itab_add("movswq", "r64,rm16", "W 0f bf /r x64");
	itab_add("lea", "rv,m", "8d /r");
	itab_add("push", "rv", "50 +r d64");
	itab_add("push", "rmv", "ff /6 d64");
	itab_add("push", "sb", "6a d64");
	itab_add("push", "iv", "68 d64");
	itab_add("push", "es", "06 x32");
	itab_add("push", "cs", "0e x32");
	itab_add("push", "ss", "16 x32");
	itab_add("push", "ds", "1e x32");
	itab_add("push", "fs", "0f a0");
	itab_add("push", "gs", "0f a8");
	itab_add("pop", "rv", "58 +r d64");
	itab_add("pop", "rmv", "8f /0 d64");
	itab_add("pop", "es", "07 x32");
	itab_add("pop", "ss", "17 x32");
	itab_add("pop", "ds", "1f x32");
	itab_add("pop", "fs", "0f a1");
	itab_add("pop", "gs", "0f a9");
	itab_add("call", "rmv", "ff /2 d64");
	itab_add("jmp", "rmv", "ff /4 d64");
	itab_add("lcall", "m", "ff /3");
	itab_add("ljmp", "m", "ff /5");
	itab_add("ret", "iw", "c2 d64");
	itab_add("retf", "iw", "ca");
	itab_add("lret", "iw", "ca");
	itab_add("enter", "iw,ib", "c8 d64");
	itab_add("int", "ib", "cd");
	for (cc = 0; cc < 16; cc++) {
		for (k = 0; k < 3; k++) {
			if (!ccnames[cc][k])
				continue;
			sprintf(b1, "set%s", ccnames[cc][k]);
			sprintf(b2, "cmov%s", ccnames[cc][k]);
			addf(b1, "rm8", "0f %02x /0", 0x90 + cc);
			addf(b2, "rv,rmv", "0f %02x /r", 0x40 + cc);
		}
	}
	itab_add("shld", "rmv,rv,ib", "0f a4 /r");
	itab_add("shld", "rmv,rv,cl", "0f a5 /r");
	itab_add("shrd", "rmv,rv,ib", "0f ac /r");
	itab_add("shrd", "rmv,rv,cl", "0f ad /r");
	n = 0xa3;
	{
		static const char *bt[4] = { "bt", "bts", "btr", "btc" };
		static const int op[4] = { 0xa3, 0xab, 0xb3, 0xbb };

		for (k = 0; k < 4; k++) {
			addf(bt[k], "rmv,rv", "0f %02x /r", op[k]);
			addf(bt[k], "rmv,ib", "0f ba /%d", k + 4);
		}
	}
	(void)n;
	itab_add("bsf", "rv,rmv", "0f bc /r");
	itab_add("bsr", "rv,rmv", "0f bd /r");
	itab_add("tzcnt", "rv,rmv", "f3 0f bc /r");
	itab_add("lzcnt", "rv,rmv", "f3 0f bd /r");
	itab_add("popcnt", "rv,rmv", "f3 0f b8 /r");
	itab_add("bswap", "rv", "0f c8 +r N16");
	itab_add("xadd", "rm8,r8", "0f c0 /r");
	itab_add("xadd", "rmv,rv", "0f c1 /r");
	itab_add("cmpxchg", "rm8,r8", "0f b0 /r");
	itab_add("cmpxchg", "rmv,rv", "0f b1 /r");
	itab_add("cmpxchg8b", "m64", "0f c7 /1");
	itab_add("cmpxchg16b", "m128", "W 0f c7 /1 x64");
	itab_add("movnti", "m32,r32", "0f c3 /r");
	itab_add("movnti", "m64,r64", "W 0f c3 /r x64");
	itab_add("movbe", "rv,m", "0f 38 f0 /r");
	itab_add("movbe", "m,rv", "0f 38 f1 /r");
	itab_add("crc32b", "r32,rm8", "f2 0f 38 f0 /r");
	itab_add("crc32w", "r32,rm16", "66 f2 0f 38 f1 /r");
	itab_add("crc32l", "r32,rm32", "f2 0f 38 f1 /r");
	itab_add("crc32q", "r64,rm64", "W f2 0f 38 f1 /r x64");
	itab_add("crc32b", "r64,rm8", "W f2 0f 38 f0 /r x64");
	itab_add("crc32", "r32,rm8", "f2 0f 38 f0 /r");
	itab_add("crc32", "r32,rm16", "66 f2 0f 38 f1 /r");
	itab_add("crc32", "r32,rm32", "f2 0f 38 f1 /r");
	itab_add("crc32", "r64,rm64", "W f2 0f 38 f1 /r x64");
	itab_add("in", "al,ib", "e4");
	itab_add("in", "av,ib", "e5");
	itab_add("in", "al,dx", "ec");
	itab_add("in", "av,dx", "ed");
	itab_add("out", "ib,al", "e6");
	itab_add("out", "ib,av", "e7");
	itab_add("out", "dx,al", "ee");
	itab_add("out", "dx,av", "ef");
	itab_add("lldt", "rm16", "0f 00 /2");
	itab_add("ltr", "rm16", "0f 00 /3");
	itab_add("sldt", "rrv", "0f 00 /0");
	itab_add("str", "rrv", "0f 00 /1");
	itab_add("sldt", "m", "0f 00 /0");
	itab_add("str", "m", "0f 00 /1");
	itab_add("verr", "rm16", "0f 00 /4");
	itab_add("verw", "rm16", "0f 00 /5");
	itab_add("lgdt", "m", "0f 01 /2");
	itab_add("lidt", "m", "0f 01 /3");
	itab_add("sgdt", "m", "0f 01 /0");
	itab_add("sidt", "m", "0f 01 /1");
	itab_add("smsw", "rrv", "0f 01 /4");
	itab_add("smsw", "m", "0f 01 /4");
	itab_add("lmsw", "rm16", "0f 01 /6");
	itab_add("invlpg", "m", "0f 01 /7");
	itab_add("clflush", "m8", "0f ae /7");
	itab_add("clflushopt", "m8", "66 0f ae /7");
	itab_add("clwb", "m8", "66 0f ae /6");
	itab_add("prefetchnta", "m8", "0f 18 /0");
	itab_add("prefetcht0", "m8", "0f 18 /1");
	itab_add("prefetcht1", "m8", "0f 18 /2");
	itab_add("prefetcht2", "m8", "0f 18 /3");
	itab_add("prefetchw", "m8", "0f 0d /1");
	itab_add("prefetch", "m8", "0f 0d /0");
	itab_add("fxsave", "m", "0f ae /0");
	itab_add("fxrstor", "m", "0f ae /1");
	itab_add("fxsave64", "m", "W 0f ae /0 x64");
	itab_add("fxrstor64", "m", "W 0f ae /1 x64");
	itab_add("ldmxcsr", "m32", "0f ae /2");
	itab_add("stmxcsr", "m32", "0f ae /3");
	itab_add("xsave", "m", "0f ae /4");
	itab_add("xrstor", "m", "0f ae /5");
	itab_add("xsaveopt", "m", "0f ae /6");
	itab_add("xsavec", "m", "0f c7 /4");
	itab_add("xsave64", "m", "W 0f ae /4 x64");
	itab_add("xrstor64", "m", "W 0f ae /5 x64");
	itab_add("rdfsbase", "rrv", "f3 0f ae /0 x64");
	itab_add("rdgsbase", "rrv", "f3 0f ae /1 x64");
	itab_add("wrfsbase", "rrv", "f3 0f ae /2 x64");
	itab_add("wrgsbase", "rrv", "f3 0f ae /3 x64");
	itab_add("rdrand", "rrv", "0f c7 /6 N16");
	itab_add("rdseed", "rrv", "0f c7 /7 N16");
	itab_add("lar", "rv,rmv", "0f 02 /r");
	itab_add("lsl", "rv,rmv", "0f 03 /r");
	itab_add("arpl", "rm16,r16", "63 /r x32");
	itab_add("lds", "rv,m", "c5 /r x32");
	itab_add("les", "rv,m", "c4 /r x32");
	itab_add("lfs", "rv,m", "0f b4 /r");
	itab_add("lgs", "rv,m", "0f b5 /r");
	itab_add("lss", "rv,m", "0f b2 /r");
	itab_add("bound", "rv,m", "62 /r x32");
	itab_add("nop", "rmv", "0f 1f /0 D32");
	itab_add("nopw", "rm16", "66 0f 1f /0");
	itab_add("nopl", "rm32", "0f 1f /0");
	itab_add("nopq", "rm64", "W 0f 1f /0");
	itab_add("ud0", "rv,rmv", "0f ff /r");
	itab_add("ud1", "rv,rmv", "0f b9 /r");
	itab_add("xabort", "ib", "c6 f8");
	itab_add("ljmp", "id,iw", "ea x32");
	itab_add("lcall", "id,iw", "9a x32");
}

static void x87_mem(const char *mn, const char *sz, const char *enc)
{
	addf(mn, sz, "%s", enc);
}

static void build_x87(void)
{
	static const char *arith[8] = { "fadd", "fmul", "fcom", "fcomp", "fsub", "fsubr", "fdiv", "fdivr" };
	static const char *iar[8] = { "fiadd", "fimul", "ficom", "ficomp", "fisub", "fisubr", "fidiv", "fidivr" };
	char b[32];
	int k;

	for (k = 0; k < 8; k++) {
		const char *m = arith[k];

		addf(m, "m32", "d8 /%d", k);
		addf(m, "m64", "dc /%d", k);
		sprintf(b, "%ss", m);
		addf(b, "m32", "d8 /%d", k);
		sprintf(b, "%sl", m);
		addf(b, "m64", "dc /%d", k);
		m = iar[k];
		addf(m, "m16", "de /%d", k);
		addf(m, "m32", "da /%d", k);
		sprintf(b, "%ss", m);
		addf(b, "m16", "de /%d", k);
		sprintf(b, "%sl", m);
		addf(b, "m32", "da /%d", k);
		if (k == 2 || k == 3) {
			addf(arith[k], "sti", "d8 %02x +i", k == 2 ? 0xd0 : 0xd8);
			addf(arith[k], "", "d8 %02x", k == 2 ? 0xd1 : 0xd9);
			continue;
		}
		{
			int slot = k == 4 ? 5 : k == 5 ? 4 : k == 6 ? 7 : k == 7 ? 6 : k;

			addf(arith[k], "st0,sti", "d8 %02x +i", 0xc0 + k * 8);
			addf(arith[k], "sti,st0", "dc %02x +i", 0xc0 + slot * 8);
			addf(arith[k], "sti", "d8 %02x +i", 0xc0 + k * 8);
			sprintf(b, "%sp", arith[k]);
			addf(b, "sti,st0", "de %02x +i", 0xc0 + slot * 8);
			addf(b, "", "de %02x", 0xc1 + slot * 8);
		}
	}
	/* fsub/fsubr/fdiv/fdivr: the dc/de forms use the opposite slot */
	x87_mem("fld", "m32", "d9 /0");
	x87_mem("fld", "m64", "dd /0");
	x87_mem("fld", "m80", "db /5");
	x87_mem("flds", "m32", "d9 /0");
	x87_mem("fldl", "m64", "dd /0");
	x87_mem("fldt", "m80", "db /5");
	itab_add("fld", "sti", "d9 c0 +i");
	x87_mem("fst", "m32", "d9 /2");
	x87_mem("fst", "m64", "dd /2");
	x87_mem("fsts", "m32", "d9 /2");
	x87_mem("fstl", "m64", "dd /2");
	itab_add("fst", "sti", "dd d0 +i");
	x87_mem("fstp", "m32", "d9 /3");
	x87_mem("fstp", "m64", "dd /3");
	x87_mem("fstp", "m80", "db /7");
	x87_mem("fstps", "m32", "d9 /3");
	x87_mem("fstpl", "m64", "dd /3");
	x87_mem("fstpt", "m80", "db /7");
	itab_add("fstp", "sti", "dd d8 +i");
	x87_mem("fild", "m16", "df /0");
	x87_mem("fild", "m32", "db /0");
	x87_mem("fild", "m64", "df /5");
	x87_mem("filds", "m16", "df /0");
	x87_mem("fildl", "m32", "db /0");
	x87_mem("fildll", "m64", "df /5");
	x87_mem("fist", "m16", "df /2");
	x87_mem("fist", "m32", "db /2");
	x87_mem("fists", "m16", "df /2");
	x87_mem("fistl", "m32", "db /2");
	x87_mem("fistp", "m16", "df /3");
	x87_mem("fistp", "m32", "db /3");
	x87_mem("fistp", "m64", "df /7");
	x87_mem("fistps", "m16", "df /3");
	x87_mem("fistpl", "m32", "db /3");
	x87_mem("fistpll", "m64", "df /7");
	x87_mem("fisttp", "m16", "df /1");
	x87_mem("fisttp", "m32", "db /1");
	x87_mem("fisttp", "m64", "dd /1");
	x87_mem("fisttps", "m16", "df /1");
	x87_mem("fisttpl", "m32", "db /1");
	x87_mem("fisttpll", "m64", "dd /1");
	itab_add("fxch", "sti", "d9 c8 +i");
	itab_add("fxch", "", "d9 c9");
	itab_add("fucom", "sti", "dd e0 +i");
	itab_add("fucom", "", "dd e1");
	itab_add("fucomp", "sti", "dd e8 +i");
	itab_add("fucomp", "", "dd e9");
	itab_add("fcomi", "st0,sti", "db f0 +i");
	itab_add("fcomip", "st0,sti", "df f0 +i");
	itab_add("fucomi", "st0,sti", "db e8 +i");
	itab_add("fucomip", "st0,sti", "df e8 +i");
	itab_add("fcomi", "sti", "db f0 +i");
	itab_add("fcomip", "sti", "df f0 +i");
	itab_add("fucomi", "sti", "db e8 +i");
	itab_add("fucomip", "sti", "df e8 +i");
	itab_add("ffree", "sti", "dd c0 +i");
	itab_add("fcmovb", "st0,sti", "da c0 +i");
	itab_add("fcmove", "st0,sti", "da c8 +i");
	itab_add("fcmovbe", "st0,sti", "da d0 +i");
	itab_add("fcmovu", "st0,sti", "da d8 +i");
	itab_add("fcmovnb", "st0,sti", "db c0 +i");
	itab_add("fcmovne", "st0,sti", "db c8 +i");
	itab_add("fcmovnbe", "st0,sti", "db d0 +i");
	itab_add("fcmovnu", "st0,sti", "db d8 +i");
	itab_add("fldcw", "m16", "d9 /5");
	itab_add("fnstcw", "m16", "d9 /7");
	itab_add("fstcw", "m16", "9b d9 /7");
	itab_add("fldenv", "m", "d9 /4");
	itab_add("fnstenv", "m", "d9 /6");
	itab_add("fstenv", "m", "9b d9 /6");
	itab_add("frstor", "m", "dd /4");
	itab_add("fnsave", "m", "dd /6");
	itab_add("fsave", "m", "9b dd /6");
	itab_add("fnstsw", "m16", "dd /7");
	itab_add("fstsw", "m16", "9b dd /7");
	itab_add("fnstsw", "ax", "df e0");
	itab_add("fstsw", "ax", "9b df e0");
	itab_add("fbld", "m80", "df /4");
	itab_add("fbstp", "m80", "df /6");
}

struct sse1 { const char *n; const char *e; };

static void sse_list(const struct sse1 *t, size_t cnt, const char *ops, const char *suffix)
{
	size_t i;
	char b[64];

	for (i = 0; i < cnt; i++) {
		sprintf(b, "%s%s", t[i].e, suffix);
		itab_add(t[i].n, ops, b);
	}
}

static void build_sse(void)
{
	static const struct sse1 rr[] = {
		{ "movups", "0f 10" }, { "movss", "f3 0f 10" }, { "movupd", "66 0f 10" },
		{ "movsd", "f2 0f 10" }, { "movaps", "0f 28" }, { "movapd", "66 0f 28" },
		{ "unpcklps", "0f 14" }, { "unpckhps", "0f 15" }, { "unpcklpd", "66 0f 14" },
		{ "unpckhpd", "66 0f 15" }, { "ucomiss", "0f 2e" }, { "ucomisd", "66 0f 2e" },
		{ "comiss", "0f 2f" }, { "comisd", "66 0f 2f" }, { "sqrtps", "0f 51" },
		{ "sqrtss", "f3 0f 51" }, { "sqrtpd", "66 0f 51" }, { "sqrtsd", "f2 0f 51" },
		{ "rsqrtps", "0f 52" }, { "rsqrtss", "f3 0f 52" }, { "rcpps", "0f 53" },
		{ "rcpss", "f3 0f 53" }, { "andps", "0f 54" }, { "andpd", "66 0f 54" },
		{ "andnps", "0f 55" }, { "andnpd", "66 0f 55" }, { "orps", "0f 56" },
		{ "orpd", "66 0f 56" }, { "xorps", "0f 57" }, { "xorpd", "66 0f 57" },
		{ "addps", "0f 58" }, { "addss", "f3 0f 58" }, { "addpd", "66 0f 58" },
		{ "addsd", "f2 0f 58" }, { "mulps", "0f 59" }, { "mulss", "f3 0f 59" },
		{ "mulpd", "66 0f 59" }, { "mulsd", "f2 0f 59" }, { "cvtps2pd", "0f 5a" },
		{ "cvtpd2ps", "66 0f 5a" }, { "cvtss2sd", "f3 0f 5a" }, { "cvtsd2ss", "f2 0f 5a" },
		{ "cvtdq2ps", "0f 5b" }, { "cvtps2dq", "66 0f 5b" }, { "cvttps2dq", "f3 0f 5b" },
		{ "subps", "0f 5c" }, { "subss", "f3 0f 5c" }, { "subpd", "66 0f 5c" },
		{ "subsd", "f2 0f 5c" }, { "minps", "0f 5d" }, { "minss", "f3 0f 5d" },
		{ "minpd", "66 0f 5d" }, { "minsd", "f2 0f 5d" }, { "divps", "0f 5e" },
		{ "divss", "f3 0f 5e" }, { "divpd", "66 0f 5e" }, { "divsd", "f2 0f 5e" },
		{ "maxps", "0f 5f" }, { "maxss", "f3 0f 5f" }, { "maxpd", "66 0f 5f" },
		{ "maxsd", "f2 0f 5f" }, { "punpcklqdq", "66 0f 6c" }, { "punpckhqdq", "66 0f 6d" },
		{ "movdqa", "66 0f 6f" }, { "movdqu", "f3 0f 6f" }, { "haddpd", "66 0f 7c" },
		{ "haddps", "f2 0f 7c" }, { "hsubpd", "66 0f 7d" }, { "hsubps", "f2 0f 7d" },
		{ "movq", "f3 0f 7e" }, { "addsubpd", "66 0f d0" }, { "addsubps", "f2 0f d0" },
		{ "cvttpd2dq", "66 0f e6" }, { "cvtdq2pd", "f3 0f e6" }, { "cvtpd2dq", "f2 0f e6" },
		{ "lddqu", "f2 0f f0" }, { "movddup", "f2 0f 12" }, { "movshdup", "f3 0f 16" },
		{ "movsldup", "f3 0f 12" }, { "pshufb", "66 0f 38 00" }, { "phaddw", "66 0f 38 01" },
		{ "phaddd", "66 0f 38 02" }, { "phaddsw", "66 0f 38 03" }, { "pmaddubsw", "66 0f 38 04" },
		{ "phsubw", "66 0f 38 05" }, { "phsubd", "66 0f 38 06" }, { "phsubsw", "66 0f 38 07" },
		{ "psignb", "66 0f 38 08" }, { "psignw", "66 0f 38 09" }, { "psignd", "66 0f 38 0a" },
		{ "pmulhrsw", "66 0f 38 0b" }, { "pabsb", "66 0f 38 1c" }, { "pabsw", "66 0f 38 1d" },
		{ "pabsd", "66 0f 38 1e" }, { "ptest", "66 0f 38 17" }, { "pmovsxbw", "66 0f 38 20" },
		{ "pmovsxbd", "66 0f 38 21" }, { "pmovsxbq", "66 0f 38 22" }, { "pmovsxwd", "66 0f 38 23" },
		{ "pmovsxwq", "66 0f 38 24" }, { "pmovsxdq", "66 0f 38 25" }, { "pmuldq", "66 0f 38 28" },
		{ "pcmpeqq", "66 0f 38 29" }, { "packusdw", "66 0f 38 2b" }, { "pmovzxbw", "66 0f 38 30" },
		{ "pmovzxbd", "66 0f 38 31" }, { "pmovzxbq", "66 0f 38 32" }, { "pmovzxwd", "66 0f 38 33" },
		{ "pmovzxwq", "66 0f 38 34" }, { "pmovzxdq", "66 0f 38 35" }, { "pcmpgtq", "66 0f 38 37" },
		{ "pminsb", "66 0f 38 38" }, { "pminsd", "66 0f 38 39" }, { "pminuw", "66 0f 38 3a" },
		{ "pminud", "66 0f 38 3b" }, { "pmaxsb", "66 0f 38 3c" }, { "pmaxsd", "66 0f 38 3d" },
		{ "pmaxuw", "66 0f 38 3e" }, { "pmaxud", "66 0f 38 3f" }, { "pmulld", "66 0f 38 40" },
		{ "phminposuw", "66 0f 38 41" }, { "aesimc", "66 0f 38 db" }, { "aesenc", "66 0f 38 dc" },
		{ "aesenclast", "66 0f 38 dd" }, { "aesdec", "66 0f 38 de" },
		{ "aesdeclast", "66 0f 38 df" }, { "sha1nexte", "0f 38 c8" }, { "sha1msg1", "0f 38 c9" },
		{ "sha1msg2", "0f 38 ca" }, { "sha256msg1", "0f 38 cc" }, { "sha256msg2", "0f 38 cd" }
	};
	static const struct sse1 st[] = {
		{ "movups", "0f 11" }, { "movss", "f3 0f 11" }, { "movupd", "66 0f 11" },
		{ "movsd", "f2 0f 11" }, { "movaps", "0f 29" }, { "movapd", "66 0f 29" },
		{ "movdqa", "66 0f 7f" }, { "movdqu", "f3 0f 7f" }, { "movq", "66 0f d6" }
	};
	static const struct sse1 mem64[] = {
		{ "movlps", "0f 12" }, { "movlpd", "66 0f 12" }, { "movhps", "0f 16" },
		{ "movhpd", "66 0f 16" }
	};
	static const struct sse1 mem64st[] = {
		{ "movlps", "0f 13" }, { "movlpd", "66 0f 13" }, { "movhps", "0f 17" },
		{ "movhpd", "66 0f 17" }
	};
	static const struct sse1 mst[] = {
		{ "movntps", "0f 2b" }, { "movntpd", "66 0f 2b" }, { "movntdq", "66 0f e7" }
	};
	static const struct sse1 ri[] = {
		{ "pshufd", "66 0f 70" }, { "pshufhw", "f3 0f 70" }, { "pshuflw", "f2 0f 70" },
		{ "cmpps", "0f c2" }, { "cmpss", "f3 0f c2" }, { "cmppd", "66 0f c2" },
		{ "cmpsd", "f2 0f c2" }, { "shufps", "0f c6" }, { "shufpd", "66 0f c6" },
		{ "roundps", "66 0f 3a 08" }, { "roundpd", "66 0f 3a 09" }, { "roundss", "66 0f 3a 0a" },
		{ "roundsd", "66 0f 3a 0b" }, { "blendps", "66 0f 3a 0c" }, { "blendpd", "66 0f 3a 0d" },
		{ "pblendw", "66 0f 3a 0e" }, { "palignr", "66 0f 3a 0f" }, { "insertps", "66 0f 3a 21" },
		{ "dpps", "66 0f 3a 40" }, { "dppd", "66 0f 3a 41" }, { "mpsadbw", "66 0f 3a 42" },
		{ "pclmulqdq", "66 0f 3a 44" }, { "pcmpestrm", "66 0f 3a 60" }, { "pcmpestri", "66 0f 3a 61" },
		{ "pcmpistrm", "66 0f 3a 62" }, { "pcmpistri", "66 0f 3a 63" },
		{ "aeskeygenassist", "66 0f 3a df" }, { "sha1rnds4", "0f 3a cc" }
	};
	static const struct sse1 mmx[] = {
		{ "punpcklbw", "60" }, { "punpcklwd", "61" }, { "punpckldq", "62" },
		{ "packsswb", "63" }, { "pcmpgtb", "64" }, { "pcmpgtw", "65" }, { "pcmpgtd", "66" },
		{ "packuswb", "67" }, { "punpckhbw", "68" }, { "punpckhwd", "69" },
		{ "punpckhdq", "6a" }, { "packssdw", "6b" }, { "pcmpeqb", "74" }, { "pcmpeqw", "75" },
		{ "pcmpeqd", "76" }, { "paddq", "d4" }, { "pmullw", "d5" }, { "psubusb", "d8" },
		{ "psubusw", "d9" }, { "pminub", "da" }, { "pand", "db" }, { "paddusb", "dc" },
		{ "paddusw", "dd" }, { "pmaxub", "de" }, { "pandn", "df" }, { "pavgb", "e0" },
		{ "pavgw", "e3" }, { "pmulhuw", "e4" }, { "pmulhw", "e5" }, { "psubsb", "e8" },
		{ "psubsw", "e9" }, { "pminsw", "ea" }, { "por", "eb" }, { "paddsb", "ec" },
		{ "paddsw", "ed" }, { "pmaxsw", "ee" }, { "pxor", "ef" }, { "pmuludq", "f4" },
		{ "pmaddwd", "f5" }, { "psadbw", "f6" }, { "psubb", "f8" }, { "psubw", "f9" },
		{ "psubd", "fa" }, { "psubq", "fb" }, { "paddb", "fc" }, { "paddw", "fd" },
		{ "paddd", "fe" }, { "psrlw", "d1" }, { "psrld", "d2" }, { "psrlq", "d3" },
		{ "psraw", "e1" }, { "psrad", "e2" }, { "psllw", "f1" }, { "pslld", "f2" },
		{ "psllq", "f3" }
	};
	static const struct sse1 mmx3[] = {
		{ "pshufb", "38 00" }, { "phaddw", "38 01" }, { "phaddd", "38 02" },
		{ "phaddsw", "38 03" }, { "pmaddubsw", "38 04" }, { "phsubw", "38 05" },
		{ "phsubd", "38 06" }, { "phsubsw", "38 07" }, { "psignb", "38 08" },
		{ "psignw", "38 09" }, { "psignd", "38 0a" }, { "pmulhrsw", "38 0b" },
		{ "pabsb", "38 1c" }, { "pabsw", "38 1d" }, { "pabsd", "38 1e" }
	};
	static const struct { const char *n; int op; int dig; } shi[] = {
		{ "psrlw", 0x71, 2 }, { "psraw", 0x71, 4 }, { "psllw", 0x71, 6 },
		{ "psrld", 0x72, 2 }, { "psrad", 0x72, 4 }, { "pslld", 0x72, 6 },
		{ "psrlq", 0x73, 2 }, { "psllq", 0x73, 6 }
	};
	char b[64];
	size_t i;
	int cc;

	sse_list(rr, NELEM(rr), "xmm,xmmrm", " /r");
	sse_list(st, NELEM(st), "xmmrm,xmm", " /r");
	sse_list(mem64, NELEM(mem64), "xmm,m64", " /r");
	sse_list(mem64st, NELEM(mem64st), "m64,xmm", " /r");
	sse_list(mst, NELEM(mst), "m128,xmm", " /r");
	sse_list(ri, NELEM(ri), "xmm,xmmrm,ib", " /r");
	for (i = 0; i < NELEM(mmx); i++) {
		sprintf(b, "0f %s /r", mmx[i].e);
		itab_add(mmx[i].n, "mm,mmrm", b);
		sprintf(b, "66 0f %s /r", mmx[i].e);
		itab_add(mmx[i].n, "xmm,xmmrm", b);
	}
	for (i = 0; i < NELEM(mmx3); i++) {
		sprintf(b, "0f %s /r", mmx3[i].e);
		itab_add(mmx3[i].n, "mm,mmrm", b);
	}
	for (i = 0; i < NELEM(shi); i++) {
		sprintf(b, "0f %02x /%d", shi[i].op, shi[i].dig);
		itab_add(shi[i].n, "mmr,ib", b);
		sprintf(b, "66 0f %02x /%d", shi[i].op, shi[i].dig);
		itab_add(shi[i].n, "xmmr,ib", b);
	}
	itab_add("psrldq", "xmmr,ib", "66 0f 73 /3");
	itab_add("pslldq", "xmmr,ib", "66 0f 73 /7");
	itab_add("palignr", "mm,mmrm,ib", "0f 3a 0f /r");
	itab_add("movhlps", "xmm,xmmr", "0f 12 /r");
	itab_add("movlhps", "xmm,xmmr", "0f 16 /r");
	itab_add("movmskps", "r32,xmmr", "0f 50 /r");
	itab_add("movmskpd", "r32,xmmr", "66 0f 50 /r");
	itab_add("movmskps", "r64,xmmr", "0f 50 /r x64");
	itab_add("pmovmskb", "r32,xmmr", "66 0f d7 /r");
	itab_add("pmovmskb", "r32,mmr", "0f d7 /r");
	itab_add("maskmovdqu", "xmm,xmmr", "66 0f f7 /r");
	itab_add("maskmovq", "mm,mmr", "0f f7 /r");
	itab_add("movntq", "m64,mm", "0f e7 /r");
	itab_add("movntdqa", "xmm,m128", "66 0f 38 2a /r");
	itab_add("cvtpi2ps", "xmm,mmrm", "0f 2a /r");
	itab_add("cvtpi2pd", "xmm,mmrm", "66 0f 2a /r");
	itab_add("cvtps2pi", "mm,xmmrm", "0f 2d /r");
	itab_add("cvtpd2pi", "mm,xmmrm", "66 0f 2d /r");
	itab_add("cvttps2pi", "mm,xmmrm", "0f 2c /r");
	itab_add("cvttpd2pi", "mm,xmmrm", "66 0f 2c /r");
	itab_add("cvtsi2ss", "xmm,rm32", "f3 0f 2a /r");
	itab_add("cvtsi2sd", "xmm,rm32", "f2 0f 2a /r");
	itab_add("cvtsi2ss", "xmm,rm64", "W f3 0f 2a /r x64");
	itab_add("cvtsi2sd", "xmm,rm64", "W f2 0f 2a /r x64");
	itab_add("cvtsi2ssl", "xmm,rm32", "f3 0f 2a /r");
	itab_add("cvtsi2sdl", "xmm,rm32", "f2 0f 2a /r");
	itab_add("cvtsi2ssq", "xmm,rm64", "W f3 0f 2a /r x64");
	itab_add("cvtsi2sdq", "xmm,rm64", "W f2 0f 2a /r x64");
	itab_add("cvttss2si", "r32,xmmrm", "f3 0f 2c /r");
	itab_add("cvttsd2si", "r32,xmmrm", "f2 0f 2c /r");
	itab_add("cvtss2si", "r32,xmmrm", "f3 0f 2d /r");
	itab_add("cvtsd2si", "r32,xmmrm", "f2 0f 2d /r");
	itab_add("cvttss2si", "r64,xmmrm", "W f3 0f 2c /r x64");
	itab_add("cvttsd2si", "r64,xmmrm", "W f2 0f 2c /r x64");
	itab_add("cvtss2si", "r64,xmmrm", "W f3 0f 2d /r x64");
	itab_add("cvtsd2si", "r64,xmmrm", "W f2 0f 2d /r x64");
	itab_add("movq", "mm,mmrm", "0f 6f /r");
	itab_add("movq", "mmrm,mm", "0f 7f /r");
	itab_add("movd", "xmm,rm32", "66 0f 6e /r");
	itab_add("movd", "rm32,xmm", "66 0f 7e /r");
	itab_add("movd", "mm,rm32", "0f 6e /r");
	itab_add("movd", "rm32,mm", "0f 7e /r");
	itab_add("movq", "xmm,rm64", "W 66 0f 6e /r x64");
	itab_add("movq", "rm64,xmm", "W 66 0f 7e /r x64");
	itab_add("movq", "mm,rm64", "W 0f 6e /r x64");
	itab_add("movq", "rm64,mm", "W 0f 7e /r x64");
	itab_add("movq2dq", "xmm,mmr", "f3 0f d6 /r");
	itab_add("movdq2q", "mm,xmmr", "f2 0f d6 /r");
	itab_add("pextrw", "r32,xmmr,ib", "66 0f c5 /r");
	itab_add("pextrw", "r32,mmr,ib", "0f c5 /r");
	itab_add("pextrw", "rm16,xmm,ib", "66 0f 3a 15 /r");
	itab_add("pinsrw", "xmm,rm32,ib", "66 0f c4 /r");
	itab_add("pinsrw", "mm,rm32,ib", "0f c4 /r");
	itab_add("pextrb", "rm8,xmm,ib", "66 0f 3a 14 /r");
	itab_add("pextrb", "r32,xmm,ib", "66 0f 3a 14 /r");
	itab_add("pextrd", "rm32,xmm,ib", "66 0f 3a 16 /r");
	itab_add("pextrq", "rm64,xmm,ib", "W 66 0f 3a 16 /r x64");
	itab_add("extractps", "rm32,xmm,ib", "66 0f 3a 17 /r");
	itab_add("pinsrb", "xmm,rm8,ib", "66 0f 3a 20 /r");
	itab_add("pinsrb", "xmm,rm32,ib", "66 0f 3a 20 /r");
	itab_add("pinsrd", "xmm,rm32,ib", "66 0f 3a 22 /r");
	itab_add("pinsrq", "xmm,rm64,ib", "W 66 0f 3a 22 /r x64");
	itab_add("pblendvb", "xmm,xmmrm,xmm0", "66 0f 38 10 /r");
	itab_add("blendvps", "xmm,xmmrm,xmm0", "66 0f 38 14 /r");
	itab_add("blendvpd", "xmm,xmmrm,xmm0", "66 0f 38 15 /r");
	itab_add("pblendvb", "xmm,xmmrm", "66 0f 38 10 /r");
	itab_add("blendvps", "xmm,xmmrm", "66 0f 38 14 /r");
	itab_add("blendvpd", "xmm,xmmrm", "66 0f 38 15 /r");
	for (cc = 0; cc < 8; cc++) {
		static const char *pr[8] = { "eq", "lt", "le", "unord", "neq", "nlt", "nle", "ord" };
		static const char *sf[4] = { "ps", "ss", "pd", "sd" };
		static const char *px[4] = { "", "f3 ", "66 ", "f2 " };
		int s;

		for (s = 0; s < 4; s++) {
			char nm[24];

			sprintf(nm, "cmp%s%s", pr[cc], sf[s]);
			sprintf(b, "%s0f c2 /r =%d", px[s], cc);
			itab_add(nm, "xmm,xmmrm", b);
		}
	}
}

void itab_build(void)
{
	build_int();
	build_x87();
	build_sse();
}
