#include "as.h"

static void usage(FILE *f)
{
	fputs("usage: niras [options] [file.s]\n", f);
	fputs(
	      "  -o FILE            output object file (default a.out)\n"
	      "  --32, --64         select i386 or x86-64 output (default: host size)\n"
	      "  -I DIR             add .include search directory\n"
	      "  --defsym SYM=VAL   define an absolute symbol\n"
	      "  -W, --no-warn      suppress warnings\n"
	      "  --fatal-warnings   treat warnings as errors\n"
	      "  -v, --version      print version\n", f);
	fputs("  -h, --help         print this help\n"
	      "Accepted and ignored: -g --gdwarf-* -f -n -k -Qy --noexecstack\n"
	      "                      -mtune=* -march=*\n", f);
	fputs("A file name of - reads standard input.\n", f);
}

int main(int argc, char **argv)
{
	const char *out;
	const char *in;
	const char *v;
	int i;
	int fatal_warn;
	char **defs;
	int ndefs;

	out = "a.out";
	in = NULL;
	mode = (int)sizeof(void *) * 8;
	fatal_warn = 0;
	defs = NULL;
	ndefs = 0;
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "--32")) mode = 32;
		else if (!strcmp(a, "--64")) mode = 64;
		else if (!strcmp(a, "-o") && i + 1 < argc) out = argv[++i];
		else if (!strncmp(a, "-o", 2) && a[2]) out = a + 2;
		else if (!strcmp(a, "-I") && i + 1 < argc) asm_add_incdir(argv[++i]);
		else if (!strncmp(a, "-I", 2)) asm_add_incdir(a + 2);
		else if (!strcmp(a, "--defsym") && i + 1 < argc) {
			defs = xrealloc(defs, sizeof(*defs) * (size_t)(ndefs + 1));
			defs[ndefs++] = argv[++i];
		} else if (!strncmp(a, "--defsym=", 9)) {
			defs = xrealloc(defs, sizeof(*defs) * (size_t)(ndefs + 1));
			defs[ndefs++] = (char *)a + 9;
		}
		else if (!strcmp(a, "-W") || !strcmp(a, "--no-warn")) opt_nowarn = 1;
		else if (!strcmp(a, "--fatal-warnings")) fatal_warn = 1;
		else if (!strcmp(a, "-v") || !strcmp(a, "--version")) {
			puts("niras 0.1 (Nirmala binutils)");
			return 0;
		} else if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
			usage(stdout);
			return 0;
		} else if (!strcmp(a, "-g") || !strncmp(a, "--gdwarf", 8) || !strcmp(a, "-f") ||
			   !strcmp(a, "-n") || !strcmp(a, "-k") || !strcmp(a, "-Qy") ||
			   !strcmp(a, "-Qn") || !strcmp(a, "--noexecstack") ||
			   !strncmp(a, "-mtune=", 7) || !strncmp(a, "-march=", 7) ||
			   !strcmp(a, "--gen-debug") || !strncmp(a, "-a", 2) ||
			   !strcmp(a, "--compress-debug-sections") || !strcmp(a, "-mrelax-relocations=no") ||
			   !strcmp(a, "-mrelax-relocations=yes") || !strcmp(a, "--execstack") ||
			   !strncmp(a, "-msyntax", 8) || !strncmp(a, "-mnaked-reg", 11) ||
			   !strcmp(a, "-mshared") || !strncmp(a, "--debug-prefix-map", 18))
			continue;
		else if (a[0] == '-' && a[1])
			die("unrecognized option `%s'", a);
		else if (in)
			die("only one input file is supported");
		else
			in = a;
	}
	if (mode != 32 && mode != 64)
		mode = 64;
	if (!in)
		in = "-";
	insn_init();
	sec_get(".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, NULL);
	sec_get(".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, NULL);
	sec_get(".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, NULL);
	sec_switch(sec_find(".text"));
	for (i = 0; i < ndefs; i++) {
		char *eq;
		struct sym *s;

		eq = strchr(defs[i], '=');
		if (!eq)
			die("--defsym needs SYM=VALUE");
		*eq = 0;
		v = eq + 1;
		s = sym_get(defs[i]);
		s->kind = SY_ABS;
		s->value = (s64)strtol(v, NULL, 0);
		s->bind = STB_GLOBAL;
	}
	asm_file(in);
	cur_line = 0;
	asm_finish();
	if (nerrors)
		return 1;
	write_object(out);
	if (nerrors) {
		remove(out);
		return 1;
	}
	if (fatal_warn && nwarnings)
		return 1;
	return 0;
}
