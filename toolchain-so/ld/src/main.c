#include "ld.h"

const struct machine *mach;
struct item *items;
int nitems;
char **libdirs;
int nlibdirs;
const char *opt_out = "a.out";
const char *opt_entry = "_start";
int opt_strip;
int have_ttext;
u64 opt_ttext;
u64 pagesize = 0x1000;
int opt_gc;
int opt_debug = 1;
int opt_binary;
int opt_noseparate;
int opt_execstack;
int opt_ignore_undef;
const char *opt_map;
int opt_shared;
int opt_static;
int opt_exportdyn;
int opt_no_undefined;
int opt_entry_set;
const char *opt_soname;
const char *opt_interp;
char *opt_rpath;
char **defsyms;
int ndefsyms;

static void usage(FILE *f)
{
	fputs("usage: nirld [options] file...\n"
	      "  -o FILE               output file (default a.out)\n"
	      "  -e SYMBOL|ADDR        entry point (default _start)\n"
	      "  -m EMULATION          elf_x86_64 or elf_i386\n"
	      "  -L DIR                add library search directory\n"
	      "  -l NAME               link against libNAME.a\n", f);
	fputs("  -Ttext ADDR           address of the first code byte\n"
	      "  -z max-page-size=N    page size used for segment layout\n"
	      "  -z noseparate-code    put .rodata in the code segment\n"
	      "  -z execstack          request an executable stack\n"
	      "  -s, --strip-all       omit symbol table and debug sections\n"
	      "  -S, --strip-debug     omit debug sections\n", f);
	fputs("  --gc-sections         remove unreferenced sections\n"
	      "  -u SYMBOL             treat SYMBOL as undefined (pulls archives)\n"
	      "  --defsym SYM=EXPR     define SYM as a number, symbol or symbol+N\n"
	      "  -Map FILE             write a link map\n"
	      "  --oformat binary      emit a flat binary image\n"
	      "  --unresolved-symbols=ignore-all\n", f);
	fputs("  -T SCRIPT             read a linker script (see README for the supported subset)\n"
	      "  --whole-archive       load every member of the following archives\n"
	      "  --no-whole-archive    switch --whole-archive off again\n"
	      "  --allow-multiple-definition, -z muldefs   keep the first definition\n"
	      "  --wrap SYMBOL         resolve SYMBOL to __wrap_SYMBOL (and __real_SYMBOL to SYMBOL)\n"
	      "  --image-base ADDR     load address of the image\n"
	      "  @FILE                 read options from FILE\n", f);
	fputs("  -shared               produce a shared object (elf_x86_64)\n"
	      "  -soname NAME          DT_SONAME of the shared object\n"
	      "  -rpath DIR            add DIR to the run-time search path\n"
	      "  -dynamic-linker PATH  program interpreter of dynamic executables\n"
	      "  -E, --export-dynamic  export all symbols of an executable\n"
	      "  -static, -Bdynamic    prefer libNAME.a / libNAME.so\n", f);
	fputs("  --start-group, -(     begin an archive group\n"
	      "  --end-group, -)       end an archive group\n"
	      "  -v, --version         print version\n"
	      "  -h, --help            print this help\n", f);
}

static const char *optval(int argc, char **argv, int *i, const char *name)
{
	const char *a;
	size_t n;

	a = argv[*i];
	n = strlen(name);
	if (strncmp(a, name, n) != 0)
		return NULL;
	if (a[n] == '=')
		return a + n + 1;
	if (a[n] != 0)
		return a + n;
	if (*i + 1 >= argc)
		die("option '%s' needs an argument", name);
	*i += 1;
	return argv[*i];
}

static u64 parse_num(const char *s, const char *what)
{
	char *end;
	u64 v;

	v = strtoul(s, &end, 0);
	if (*s == 0 || *end != 0)
		die("invalid %s '%s'", what, s);
	return v;
}

static void zopt(const char *s)
{
	if (strncmp(s, "max-page-size=", 14) == 0 || strncmp(s, "common-page-size=", 17) == 0) {
		pagesize = parse_num(strchr(s, '=') + 1, "page size");
		if (pagesize < 16 || (pagesize & (pagesize - 1)) != 0)
			die("page size must be a power of two");
	} else if (!strcmp(s, "noseparate-code")) {
		opt_noseparate = 1;
	} else if (!strcmp(s, "separate-code")) {
		opt_noseparate = 0;
	} else if (!strcmp(s, "execstack")) {
		opt_execstack = 1;
	} else if (!strcmp(s, "noexecstack")) {
		opt_execstack = 0;
	} else if (!strcmp(s, "muldefs")) {
		opt_muldefs = 1;
	} else if (!strcmp(s, "undefs")) {
		opt_ignore_undef = 1;
	} else if (!strcmp(s, "defs")) {
		opt_no_undefined = 1;
	}
}

static char **expand_rsp(int *pargc, char **argv)
{
	char **out;
	int n;
	int cap;
	int i;

	cap = *pargc + 16;
	out = xalloc(sizeof(*out) * (size_t)cap);
	n = 0;
	for (i = 0; i < *pargc; i++) {
		if (argv[i][0] == '@' && argv[i][1] && i > 0) {
			size_t len;
			unsigned char *b;
			size_t k;
			size_t s;

			b = read_file(argv[i] + 1, &len);
			if (!b)
				die("cannot open response file %s", argv[i] + 1);
			k = 0;
			while (k < len) {
				while (k < len && (b[k] == ' ' || b[k] == '\n' || b[k] == '\t' || b[k] == '\r'))
					k++;
				if (k >= len)
					break;
				s = k;
				while (k < len && !(b[k] == ' ' || b[k] == '\n' || b[k] == '\t' || b[k] == '\r'))
					k++;
				if (n + 2 >= cap) {
					cap *= 2;
					out = xrealloc(out, sizeof(*out) * (size_t)cap);
				}
				out[n] = xalloc(k - s + 1);
				memcpy(out[n], b + s, k - s);
				n++;
			}
			continue;
		}
		if (n + 2 >= cap) {
			cap *= 2;
			out = xrealloc(out, sizeof(*out) * (size_t)cap);
		}
		out[n++] = argv[i];
	}
	*pargc = n;
	return out;
}

int main(int argc, char **argv)
{
	const char *a;
	const char *v;
	struct gsym *g;
	char *end;
	size_t n;
	int i;

	argv = expand_rsp(&argc, argv);
	for (i = 1; i < argc; i++) {
		a = argv[i];
		if (a[0] != '-' || a[1] == 0) {
			item_add(IT_FILE, a);
		} else if (!strcmp(a, "-s") || !strcmp(a, "--strip-all")) {
			opt_strip = 1;
			opt_debug = 0;
		} else if (!strcmp(a, "-S") || !strcmp(a, "--strip-debug")) {
			opt_debug = 0;
		} else if (!strcmp(a, "-shared") || !strcmp(a, "-Bshareable")) {
			opt_shared = 1;
		} else if (!strcmp(a, "-static") || !strcmp(a, "-Bstatic")) {
			opt_static = 1;
		} else if (!strcmp(a, "-Bdynamic") || !strcmp(a, "-call_shared")) {
			opt_static = 0;
		} else if (!strcmp(a, "--export-dynamic") || !strcmp(a, "-E")) {
			opt_exportdyn = 1;
		} else if (!strcmp(a, "-rpath") || !strcmp(a, "--rpath") || !strncmp(a, "-rpath=", 7) ||
			   !strncmp(a, "--rpath=", 8)) {
			v = optval(argc, argv, &i, a[1] == '-' ? "--rpath" : "-rpath");
			n = opt_rpath ? strlen(opt_rpath) : 0;
			opt_rpath = xrealloc(opt_rpath, n + strlen(v) + 2);
			if (n)
				opt_rpath[n++] = ':';
			strcpy(opt_rpath + n, v);
		} else if (!strcmp(a, "-soname") || !strcmp(a, "--soname") || !strncmp(a, "-soname=", 8) ||
			   !strncmp(a, "--soname=", 9)) {
			opt_soname = optval(argc, argv, &i, a[1] == '-' ? "--soname" : "-soname");
		} else if (!strcmp(a, "-dynamic-linker") || !strcmp(a, "--dynamic-linker") ||
			   !strncmp(a, "-dynamic-linker=", 16) || !strncmp(a, "--dynamic-linker=", 17)) {
			opt_interp = optval(argc, argv, &i, a[1] == '-' ? "--dynamic-linker" : "-dynamic-linker");
		} else if (!strcmp(a, "--gc-sections")) {
			opt_gc = 1;
		} else if (!strcmp(a, "--no-gc-sections")) {
			opt_gc = 0;
		} else if (!strcmp(a, "--unresolved-symbols=ignore-all")) {
			opt_ignore_undef = 1;
		} else if (!strncmp(a, "--build-id", 10) || !strncmp(a, "--hash-style", 12) ||
			   !strncmp(a, "-O", 2)) {
			continue;
		} else if (!strcmp(a, "--no-undefined")) {
			opt_no_undefined = 1;
		} else if (!strcmp(a, "-static") || !strcmp(a, "-Bstatic") ||
			   !strcmp(a, "-nostdlib") || !strcmp(a, "--no-dynamic-linker") ||
			   !strcmp(a, "-Bdynamic") || !strcmp(a, "--as-needed") ||
			   !strcmp(a, "--no-as-needed") || !strcmp(a, "--eh-frame-hdr") ||
			   !strcmp(a, "--no-eh-frame-hdr") ||
			   !strcmp(a, "-pie") || !strcmp(a, "--no-pie") || !strcmp(a, "-no-pie") ||
			   !strcmp(a, "--export-dynamic") || !strcmp(a, "-E") ||
			   !strcmp(a, "--no-warn-mismatch") || !strcmp(a, "--warn-common") ||
			   !strcmp(a, "-N") || !strcmp(a, "-n") || !strcmp(a, "-q") ||
			   !strcmp(a, "-x") || !strcmp(a, "-X") || !strcmp(a, "-g") ||
			   !strcmp(a, "-Qy") || !strcmp(a, "--fatal-warnings") ||
			   !strcmp(a, "--stats") || !strcmp(a, "-t") || !strcmp(a, "--trace") ||
			   !strcmp(a, "--print-gc-sections") || !strcmp(a, "--nmagic") ||
			   !strcmp(a, "--no-demangle") || !strcmp(a, "--gc-keep-exported") ||
			   !strncmp(a, "--sysroot", 9) || !strncmp(a, "-plugin-opt", 11) ||
			   !strncmp(a, "--version-script", 16) || !strncmp(a, "-soname", 7) ||
			   !strncmp(a, "--soname", 8) || !strncmp(a, "-rpath", 6) ||
			   !strncmp(a, "-dynamic-linker", 15) || !strncmp(a, "--dynamic-linker", 16) ||
			   !strncmp(a, "-plugin", 7) || !strncmp(a, "--rpath", 7)) {
			if ((!strcmp(a, "-rpath") || !strcmp(a, "-rpath-link") || !strcmp(a, "-soname") ||
			     !strcmp(a, "--soname") || !strcmp(a, "-dynamic-linker") ||
			     !strcmp(a, "--dynamic-linker") || !strcmp(a, "-plugin") ||
			     !strcmp(a, "--rpath")) && i + 1 < argc)
				i++;
			continue;
		} else if (!strcmp(a, "--whole-archive")) {
			item_add(IT_WHOLE_ON, NULL);
		} else if (!strcmp(a, "--no-whole-archive")) {
			item_add(IT_WHOLE_OFF, NULL);
		} else if (!strcmp(a, "--allow-multiple-definition")) {
			opt_muldefs = 1;
		} else if (!strcmp(a, "--start-group") || !strcmp(a, "-(")) {
			item_add(IT_GROUP_START, NULL);
		} else if (!strcmp(a, "--end-group") || !strcmp(a, "-)")) {
			item_add(IT_GROUP_END, NULL);
		} else if (!strcmp(a, "-v") || !strcmp(a, "--version")) {
			puts("nirld 0.1 (Nirmala binutils)");
			return 0;
		} else if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
			usage(stdout);
			return 0;
		} else if ((v = optval(argc, argv, &i, "--wrap")) != NULL) {
			wraps = xrealloc(wraps, sizeof(*wraps) * (size_t)(nwraps + 1));
			wraps[nwraps++] = xstrdup(v);
		} else if ((v = optval(argc, argv, &i, "--image-base")) != NULL ||
			   (v = optval(argc, argv, &i, "-Ttext-segment")) != NULL) {
			have_imgbase = 1;
			opt_imgbase = parse_num(v, "address");
		} else if (a[0] == '-' && a[1] == 'T' && (!strncmp(a, "-Tdata", 6) || !strncmp(a, "-Tbss", 5) ||
			   !strncmp(a, "-Trodata-segment", 16))) {
			(void)optval(argc, argv, &i, !strncmp(a, "-Tdata", 6) ? "-Tdata" :
				     !strncmp(a, "-Tbss", 5) ? "-Tbss" : "-Trodata-segment");
			warn("%s is ignored; nirld places data after code automatically", a);
		} else if (a[0] == '-' && a[1] == 'T' && strncmp(a, "-Ttext", 6) != 0) {
			v = optval(argc, argv, &i, "-T");
			script_load_file(v);
		} else if (!strcmp(a, "-z")) {
			if (i + 1 >= argc)
				die("option '-z' needs an argument");
			zopt(argv[++i]);
		} else if ((v = optval(argc, argv, &i, "-Map")) != NULL ||
			   (v = optval(argc, argv, &i, "--Map")) != NULL) {
			opt_map = v;
		} else if ((v = optval(argc, argv, &i, "--defsym")) != NULL) {
			defsyms = xrealloc(defsyms, sizeof(*defsyms) * (size_t)(ndefsyms + 1));
			defsyms[ndefsyms++] = xstrdup(v);
		} else if ((v = optval(argc, argv, &i, "--oformat")) != NULL) {
			opt_binary = strcmp(v, "binary") == 0;
		} else if ((v = optval(argc, argv, &i, "--undefined")) != NULL ||
			   (v = optval(argc, argv, &i, "-u")) != NULL) {
			gsym_get(v)->pull = 1;
		} else if ((v = optval(argc, argv, &i, "-Ttext")) != NULL) {
			have_ttext = 1;
			opt_ttext = parse_num(v, "address");
		} else if ((v = optval(argc, argv, &i, "--entry")) != NULL ||
			   (v = optval(argc, argv, &i, "-e")) != NULL) {
			opt_entry = v;
			opt_entry_set = 1;
		} else if ((v = optval(argc, argv, &i, "-o")) != NULL) {
			opt_out = v;
		} else if ((v = optval(argc, argv, &i, "-m")) != NULL) {
			mach = machine_by_emul(v);
			if (!mach)
				die("unknown emulation '%s'", v);
		} else if ((v = optval(argc, argv, &i, "-L")) != NULL) {
			add_libdir(v);
		} else if ((v = optval(argc, argv, &i, "-l")) != NULL) {
			item_add(IT_LIB, v);
		} else {
			usage(stderr);
			die("unrecognized option '%s'", a);
		}
	}
	if (nitems == 0) {
		usage(stderr);
		return 1;
	}

	osec_init();
	strtoul(opt_entry, &end, 0);
	if ((*opt_entry == 0 || *end != 0) && !(opt_shared && !opt_entry_set)) {
		g = gsym_get(opt_entry);
		g->pull = 1;
	}
	link_inputs();
	if (opt_shared) {
		if (mach->em != EM_X86_64)
			die("-shared is only supported for elf_x86_64");
		dynamic = 1;
	}
	if (opt_gc)
		gc_sections();
	place_sections();
	scan_relocs();
	alloc_commons();
	layout();
	define_linker_syms();
	finalize_syms();
	apply_defsyms();
	report_undefined();
	if (nerrors)
		return 1;

	strtoul(opt_entry, &end, 0);
	if (opt_shared && !opt_entry_set) {
		entry_addr = 0;
	} else if (*opt_entry != 0 && *end == 0) {
		entry_addr = parse_num(opt_entry, "entry address");
	} else {
		g = gsym_find(opt_entry);
		if (g && g->state != G_UNDEF) {
			entry_addr = g->addr;
		} else {
			entry_addr = osecs[O_TEXT].addr;
			warn("cannot find entry symbol %s; defaulting to 0x%lx", opt_entry, entry_addr);
		}
	}

	if (opt_map)
		write_map(opt_map);
	build_sections();
	fill_got();
	apply_relocs();
	if (nerrors)
		return 1;
	write_output(opt_out);
	return 0;
}
