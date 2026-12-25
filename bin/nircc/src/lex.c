#include "cc.h"

struct kw {
	const char *name;
	enum tok_kind kind;
};

static const struct kw kws[] = {
	{ "int", T_KW_INT },
	{ "return", T_KW_RETURN },
	{ "if", T_KW_IF },
	{ "else", T_KW_ELSE },
	{ "while", T_KW_WHILE },
	{ "for", T_KW_FOR },
	{ "do", T_KW_DO },
	{ "break", T_KW_BREAK },
	{ "continue", T_KW_CONTINUE },
	{ "char", T_KW_CHAR },
	{ "long", T_KW_LONG },
	{ "void", T_KW_VOID },
	{ "sizeof", T_KW_SIZEOF },
	{ "switch", T_KW_SWITCH },
	{ "case", T_KW_CASE },
	{ "default", T_KW_DEFAULT },
	{ "goto", T_KW_GOTO },
	{ "struct", T_KW_STRUCT },
	{ "union", T_KW_UNION },
	{ "enum", T_KW_ENUM },
	{ "typedef", T_KW_TYPEDEF },
	{ "static", T_KW_STATIC },
	{ "extern", T_KW_EXTERN },
	{ "const", T_KW_CONST },
	{ "volatile", T_KW_CONST },
	{ "unsigned", T_KW_UNSIGNED }, 
	{ "signed", T_KW_SIGNED }, 
	{ "short", T_KW_SHORT },
	{ "float", T_KW_FLOAT },
	{ "double", T_KW_DOUBLE },
	{ "register", T_KW_REGISTER },
	{ "auto", T_KW_AUTO },
	{ "inline", T_KW_INLINE },
	{ "__inline", T_KW_INLINE },
	{ "__inline__", T_KW_INLINE },
	{ "restrict", T_KW_RESTRICT },
	{ "_Bool", T_KW_BOOL },
	{ "_Noreturn", T_KW_NORETURN },
	{ "_Thread_local", T_KW_THREAD_LOCAL },
	{ "__thread", T_KW_THREAD_LOCAL },
	{ "_Static_assert", T_KW_STATIC_ASSERT },
	{ "_Alignas", T_KW_ALIGNAS },
	{ "_Alignof", T_KW_ALIGNOF },
	{ "__alignof", T_KW_ALIGNOF },
	{ "__alignof__", T_KW_ALIGNOF },
	{ "_Generic", T_KW_GENERIC },
	{ "_Atomic", T_KW_ATOMIC },
	{ "__restrict", T_KW_RESTRICT },
	{ "__restrict__", T_KW_RESTRICT },
	{ "__const", T_KW_CONST },
	{ "__const__", T_KW_CONST },
	{ "__volatile", T_KW_CONST },
	{ "__volatile__", T_KW_CONST },
	{ "__signed", T_KW_SIGNED },
	{ "__signed__", T_KW_SIGNED },
	{ "__attribute", T_KW_ATTRIBUTE },
	{ "__attribute__", T_KW_ATTRIBUTE },
	{ "__extension__", T_KW_EXTENSION },
	{ "asm", T_KW_ASM },
	{ "__asm", T_KW_ASM },
	{ "__asm__", T_KW_ASM },
	{ NULL, T_EOF }
};

struct op {
	const char *text;
	enum tok_kind kind;
};

static const struct op ops[] = {
	{ "<<=", T_SHLASSIGN }, { ">>=", T_SHRASSIGN }, { "...", T_ELLIPSIS },
	{ "->", T_ARROW }, { "++", T_INC }, { "--", T_DEC },
	{ "<<", T_SHL }, { ">>", T_SHR },
	{ "<=", T_LE }, { ">=", T_GE }, { "==", T_EQ }, { "!=", T_NE },
	{ "&&", T_ANDAND }, { "||", T_OROR },
	{ "+=", T_ADDASSIGN }, { "-=", T_SUBASSIGN }, { "*=", T_MULASSIGN },
	{ "/=", T_DIVASSIGN }, { "%=", T_MODASSIGN }, { "&=", T_ANDASSIGN },
	{ "|=", T_ORASSIGN }, { "^=", T_XORASSIGN },
	{ ".", T_DOT },
	{ "+", T_PLUS }, { "-", T_MINUS }, { "*", T_STAR },
	{ "/", T_SLASH }, { "%", T_PERCENT },
	{ "<", T_LT }, { ">", T_GT }, { "=", T_ASSIGN },
	{ "(", T_LPAREN }, { ")", T_RPAREN }, { ",", T_COMMA },
	{ "{", T_LBRACE }, { "}", T_RBRACE }, { ";", T_SEMI },
	{ "[", T_LBRACKET }, { "]", T_RBRACKET }, { "&", T_AMP }, { "!", T_BANG },
	{ "?", T_QUESTION }, { ":", T_COLON }, { "|", T_PIPE },
	{ "^", T_CARET }, { "~", T_TILDE },
	{ NULL, T_EOF }
};

static int is_ident_start(int c)
{
	return isalpha(c) || c == '_' || c >= 0x80;
}

static int is_ident_char(int c)
{
	return isalnum(c) || c == '_' || c >= 0x80;
}

static int hexval(int c)
{
	if (isdigit(c))
		return c - '0';
	return tolower(c) - 'a' + 10;
}

unsigned long utf8_decode(const char **pp)
{
	const unsigned char *p;
	unsigned long v;
	int n;
	int i;

	p = (const unsigned char *)*pp;
	if (p[0] < 0x80) {
		*pp += 1;
		return p[0];
	}
	if ((p[0] & 0xE0) == 0xC0) {
		v = p[0] & 0x1F;
		n = 1;
	} else if ((p[0] & 0xF0) == 0xE0) {
		v = p[0] & 0x0F;
		n = 2;
	} else if ((p[0] & 0xF8) == 0xF0) {
		v = p[0] & 0x07;
		n = 3;
	} else {
		*pp += 1;
		return p[0];
	}
	for (i = 1; i <= n; i++) {
		if ((p[i] & 0xC0) != 0x80) {
			*pp += 1;
			return p[0];
		}
		v = (v << 6) | (p[i] & 0x3F);
	}
	*pp += n + 1;
	return v;
}

static int utf8_encode(unsigned long v, char *out)
{
	if (v < 0x80) {
		out[0] = (char)v;
		return 1;
	}
	if (v < 0x800) {
		out[0] = (char)(0xC0 | (v >> 6));
		out[1] = (char)(0x80 | (v & 0x3F));
		return 2;
	}
	if (v < 0x10000) {
		out[0] = (char)(0xE0 | (v >> 12));
		out[1] = (char)(0x80 | ((v >> 6) & 0x3F));
		out[2] = (char)(0x80 | (v & 0x3F));
		return 3;
	}
	out[0] = (char)(0xF0 | (v >> 18));
	out[1] = (char)(0x80 | ((v >> 12) & 0x3F));
	out[2] = (char)(0x80 | ((v >> 6) & 0x3F));
	out[3] = (char)(0x80 | (v & 0x3F));
	return 4;
}

static unsigned long escape(const char **pp, int line, int *is_ucn)
{
	const char *p;
	unsigned long v;
	int n;
	int digits;

	p = *pp;
	*is_ucn = 0;
	if (*p != '\\') {
		*pp = p + 1;
		return (unsigned char)*p;
	}
	p++;
	switch (*p) {
	case 'n': v = '\n'; break;
	case 't': v = '\t'; break;
	case 'r': v = '\r'; break;
	case 'a': v = 7; break;
	case 'b': v = 8; break;
	case 'f': v = 12; break;
	case 'v': v = 11; break;
	case 'e': v = 27; break;
	case 'x':
		p++;
		v = 0;
		if (!isxdigit((unsigned char)*p))
			die_at(line, "\\x used with no following hex digits");
		while (isxdigit((unsigned char)*p)) {
			v = v * 16 + (unsigned long)hexval((unsigned char)*p);
			p++;
		}
		*pp = p;
		return v;
	case 'u':
	case 'U':
		digits = *p == 'u' ? 4 : 8;
		p++;
		v = 0;
		for (n = 0; n < digits; n++) {
			if (!isxdigit((unsigned char)*p))
				die_at(line, "incomplete universal character name");
			v = v * 16 + (unsigned long)hexval((unsigned char)*p);
			p++;
		}
		if (v > 0x10FFFFUL || (v >= 0xD800UL && v <= 0xDFFFUL))
			die_at(line, "invalid universal character name");
		*is_ucn = 1;
		*pp = p;
		return v;
	case '\0':
		die_at(line, "bad escape");
		return 0;
	default:
		if (*p >= '0' && *p <= '7') {
			v = 0;
			for (n = 0; n < 3 && *p >= '0' && *p <= '7'; n++)
				v = v * 8 + (unsigned long)(*p++ - '0');
			*pp = p;
			return v;
		}
		v = (unsigned char)*p;
		break;
	}
	*pp = p + 1;
	return v;
}

#define MAX_FILES 1024

static const char *lex_files[MAX_FILES];
static int nlex_files;

int lex_file_index(const char *name)
{
	int i;

	for (i = 0; i < nlex_files; i++)
		if (strcmp(lex_files[i], name) == 0)
			return i;
	if (nlex_files == MAX_FILES)
		return 0;
	lex_files[nlex_files] = xstrdup(name);
	return nlex_files++;
}

const char *lex_file_name(int idx)
{
	if (idx <= 0 || idx >= nlex_files)
		return cur_file;
	return lex_files[idx];
}

static const char *line_marker(const char *p, int *line)
{
	char name[512];
	int n;
	int num;

	p++;
	while (*p == ' ' || *p == '\t' || *p == '\f' || *p == '\v' || *p == '\r')
		p++;
	num = 0;
	while (isdigit((unsigned char)*p))
		num = num * 10 + (*p++ - '0');
	while (*p == ' ' || *p == '\t' || *p == '\f' || *p == '\v' || *p == '\r')
		p++;
	if (*p == '"') {
		p++;
		n = 0;
		while (*p && *p != '"' && *p != '\n') {
			if (*p == '\\' && p[1])
				p++;
			if (n < (int)sizeof name - 1)
				name[n++] = *p;
			p++;
		}
		name[n] = '\0';
		if (*p == '"')
			p++;
		*line = (lex_file_index(name) << 20) | (num - 1);
	} else {
		*line = (*line & ~0xFFFFF) | (num - 1);
	}
	while (*p && *p != '\n')
		p++;
	return p;
}

static int is_float_literal(const char *p)
{
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
		p += 2;
		while (isxdigit((unsigned char)*p) || *p == '.')
			p++;
		return *p == 'p' || *p == 'P';
	}
	if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B'))
		return 0;
	while (isdigit((unsigned char)*p))
		p++;
	if (*p == '.')
		return 1;
	return *p == 'e' || *p == 'E';
}

static long lex_int(const char **pp, int *flags)
{
	const char *p;
	unsigned long v;
	int base;
	int d;
	int nl;

	p = *pp;
	v = 0;
	base = 10;
	*flags = 0;
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
		base = 16;
		p += 2;
		*flags |= NUM_NONDEC;
	} else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) {
		base = 2;
		p += 2;
		*flags |= NUM_NONDEC;
	} else if (p[0] == '0') {
		base = 8;
		*flags |= NUM_NONDEC;
	}
	for (;;) {
		if (isdigit((unsigned char)*p))
			d = *p - '0';
		else if (base == 16 && isxdigit((unsigned char)*p))
			d = tolower((unsigned char)*p) - 'a' + 10;
		else
			break;
		v = v * (unsigned long)base + (unsigned long)d;
		p++;
	}
	nl = 0;
	for (;;) {
		if (*p == 'u' || *p == 'U')
			*flags |= NUM_UNSIGNED;
		else if (*p == 'l' || *p == 'L')
			nl++;
		else
			break;
		p++;
	}
	if (nl >= 2)
		*flags |= NUM_LLONG | NUM_LONG;
	else if (nl == 1)
		*flags |= NUM_LONG;
	*pp = p;
	return (long)v;
}

static void put16(char *buf, size_t *len, unsigned long v)
{
	buf[(*len)++] = (char)(v & 255);
	buf[(*len)++] = (char)((v >> 8) & 255);
}

static void put_elem(char *buf, size_t *len, unsigned long v, int enc, int ucn)
{
	int i;

	if (enc == ENC_PLAIN || enc == ENC_UTF8) {
		if (ucn)
			*len += (size_t)utf8_encode(v, buf + *len);
		else
			buf[(*len)++] = (char)v;
		return;
	}
	if (enc == ENC_UTF16) {
		if (v >= 0x10000UL) {
			v -= 0x10000UL;
			put16(buf, len, 0xD800UL | (v >> 10));
			put16(buf, len, 0xDC00UL | (v & 0x3FFUL));
		} else {
			put16(buf, len, v);
		}
		return;
	}
	for (i = 0; i < 4; i++)
		buf[(*len)++] = (char)((v >> (8 * i)) & 255);
}

static int quote_prefix(const char *p, int *enc)
{
	if (p[0] == 'u' && p[1] == '8' && (p[2] == '"' || p[2] == '\'')) {
		*enc = ENC_UTF8;
		return 2;
	}
	if ((p[0] == 'u' || p[0] == 'U' || p[0] == 'L')
	    && (p[1] == '"' || p[1] == '\'')) {
		*enc = p[0] == 'u' ? ENC_UTF16
		    : p[0] == 'U' ? ENC_UTF32 : ENC_WCHAR;
		return 1;
	}
	if (p[0] == '"' || p[0] == '\'') {
		*enc = ENC_PLAIN;
		return 0;
	}
	return -1;
}

static void lex_quoted(const char **pp, int line, int enc, struct token *t)
{
	const char *p;
	const char *q;
	char *buf;
	size_t len;
	size_t i;
	unsigned long v;
	unsigned long cv;
	int ucn;
	char quote;

	p = *pp;
	quote = *p++;
	q = p;
	while (*q && *q != '\n' && *q != quote) {
		if (*q == '\\' && q[1] && q[1] != '\n')
			q++;
		q++;
	}
	buf = xalloc((size_t)(q - p) * 4 + 8);
	len = 0;
	while (*p != quote) {
		if (*p == '\0' || *p == '\n')
			die_at(line, quote == '"' ? "unterminated string"
			    : "bad character literal");
		ucn = 0;
		if (*p == '\\') {
			v = escape(&p, line, &ucn);
		} else if (enc >= ENC_UTF16 && (unsigned char)*p >= 0x80) {
			v = utf8_decode(&p);
		} else {
			v = (unsigned char)*p++;
		}
		put_elem(buf, &len, v, enc, ucn);
	}
	p++;
	*pp = p;
	t->enc = enc;
	if (quote == '"') {
		t->kind = T_STR;
		t->text = buf;
		t->len = (int)len;
		return;
	}
	t->kind = T_NUM;
	t->len = NUM_CHAR;
	if (len == 0)
		die_at(line, "empty character constant");
	if (enc == ENC_PLAIN || enc == ENC_UTF8) {
		if (len == 1) {
			t->ival = enc == ENC_PLAIN ? (long)(signed char)buf[0]
			    : (long)(unsigned char)buf[0];
			return;
		}
		if (len > 4)
			die_at(line, "character constant too long");
		cv = 0;
		for (i = 0; i < len; i++)
			cv = ((cv << 8) | (unsigned char)buf[i]) & 0xFFFFFFFFUL;
		t->ival = (long)(int)(unsigned int)cv;
		return;
	}
	if (enc == ENC_UTF16) {
		if (len != 2)
			die_at(line, "character constant too long for its type");
		t->ival = (long)((unsigned char)buf[0]
		    | ((unsigned long)(unsigned char)buf[1] << 8));
		return;
	}
	if (len != 4)
		die_at(line, "character constant too long for its type");
	cv = (unsigned long)(unsigned char)buf[0]
	    | ((unsigned long)(unsigned char)buf[1] << 8)
	    | ((unsigned long)(unsigned char)buf[2] << 16)
	    | ((unsigned long)(unsigned char)buf[3] << 24);
	t->ival = enc == ENC_WCHAR ? (long)(int)(unsigned int)cv : (long)cv;
}

struct token *lex_all(const char *src)
{
	struct token *toks;
	size_t cap;
	size_t n;
	const char *p;
	const char *start;
	int line;
	int i;
	size_t len;
	int bol;
	int flags;

	nlex_files = 0;
	lex_file_index(cur_file);
	bol = 1;
	cap = 64;
	n = 0;
	toks = xalloc(cap * sizeof *toks);
	line = 1;
	p = src;
	
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\f' || *p == '\v') {
			if (*p == '\n') {
				line++;
				bol = 1;
			}
			p++;
		}
		if (bol && *p == '#') {
			p = line_marker(p, &line);
			continue;
		}
		if (p[0] == '/' && p[1] == '*') {
			p += 2;
			while (*p && !(p[0] == '*' && p[1] == '/')) {
				if (*p == '\n')
					line++;
				p++;
			}
			if (!*p)
				die_at(line, "unterminated comment");
			p += 2;
			continue;
		}
		if (p[0] == '/' && p[1] == '/') {
			while (*p && *p != '\n')
				p++;
			continue;
		}
		if (n + 1 >= cap) {
			struct token *bigger;

			bigger = xalloc(cap * 2 * sizeof *toks);
			memcpy(bigger, toks, n * sizeof *toks);
			toks = bigger;
			cap *= 2;
		}
		toks[n].line = line;
		toks[n].ival = 0;
		toks[n].text = NULL;
		toks[n].enc = 0;
		toks[n].len = 0;
		if (!*p) {
			toks[n++].kind = T_EOF;
			return toks;
		}
		bol = 0;
		if (isdigit((unsigned char)*p)
		    || (*p == '.' && isdigit((unsigned char)p[1]))) {
			if (*p == '.' || is_float_literal(p)) {
				int hexf;

				start = p;
				hexf = p[0] == '0' && (p[1] == 'x' || p[1] == 'X');
				while (isalnum((unsigned char)*p) || *p == '.'
				    || ((*p == '+' || *p == '-')
				    && (hexf ? (p[-1] == 'p' || p[-1] == 'P')
				    : (p[-1] == 'e' || p[-1] == 'E'))))
					p++;
				toks[n].kind = T_FNUM;
				toks[n].text = xstrndup(start,
							(size_t)(p - start));
				n++;
				continue;
			}
			toks[n].kind = T_NUM;
			toks[n].ival = lex_int(&p, &flags);
			toks[n].len = flags;
			n++;
			continue;
		}
		{
			int qenc;
			int plen;

			plen = quote_prefix(p, &qenc);
			if (plen >= 0) {
				p += plen;
				lex_quoted(&p, line, qenc, &toks[n]);
				n++;
				continue;
			}
		}
		if (is_ident_start((unsigned char)*p)) {
			start = p;
			while (is_ident_char((unsigned char)*p))
				p++;
			len = (size_t)(p - start);
			toks[n].kind = T_IDENT;
			toks[n].text = xstrndup(start, len);
			for (i = 0; kws[i].name; i++)
				if (strcmp(kws[i].name, toks[n].text) == 0)
					toks[n].kind = kws[i].kind;
			if (toks[n].kind == T_KW_CONST && strstr(toks[n].text, "volatile"))
				toks[n].ival = 1;
			n++;
			continue;
		}
		for (i = 0; ops[i].text; i++) {
			len = strlen(ops[i].text);
			if (strncmp(p, ops[i].text, len) == 0)
				break;
		}
		if (!ops[i].text)
			die_at(line, "unexpected character '%c'", *p);
		toks[n++].kind = ops[i].kind;
		p += len;
	}
}
