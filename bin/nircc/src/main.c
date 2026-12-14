#include "cc.h"
#include <unistd.h>

static char *force_inc[16];
static int nforce_inc;

int main(int argc, char **argv)
{
	const char *in;
	const char *outpath;
	struct token *toks;
	struct node *unit;
	char *src;
	FILE *out;
	int bits;
	int i;
	int only_pp;
	char *eq;
	char *pre;

	in = NULL;
	outpath = NULL;
	bits = host_bits();
	only_pp = 0;
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
			outpath = argv[++i];
        else if (strcmp(argv[i], "-E") == 0)
            only_pp = 1;
        else if (strncmp(argv[i], "-D", 2) == 0) {
            eq = strchr(argv[i] + 2, '=');
            if (eq) {
                *eq = '\0';
                pp_define(argv[i] + 2, eq + 1);
            } else {
                pp_define(argv[i] + 2, "1");
            }
        }
		else if (strncmp(argv[i], "-U", 2) == 0)
			pp_undef_name(argv[i] + 2);
		else if (strcmp(argv[i], "-O0") == 0)
			gen_set_opt(0);
		else if (strcmp(argv[i], "-O1") == 0 || strcmp(argv[i], "-O") == 0)
			gen_set_opt(1);
		else if (strcmp(argv[i], "-O2") == 0 || strcmp(argv[i], "-O3") == 0)
			gen_set_opt(2);
		else if (strncmp(argv[i], "-I", 2) == 0) {
			if (argv[i][2])
				pp_add_include(argv[i] + 2);
			else if (i + 1 < argc)
				pp_add_include(argv[++i]);
		}
		else if (strcmp(argv[i], "-include") == 0 && i + 1 < argc) {
			if (nforce_inc < 16)
				force_inc[nforce_inc++] = argv[i + 1];
			i++;
		}
		else if (strcmp(argv[i], "-m32") == 0)
			bits = 32;
		else if (strcmp(argv[i], "-m64") == 0)
			bits = 64;
		else if (strcmp(argv[i], "-mno-sse") == 0
			 || strcmp(argv[i], "-mgeneral-regs-only") == 0)
			gen_set_nosse(1);
		else if (strcmp(argv[i], "-fPIC") == 0 || strcmp(argv[i], "-fpic") == 0
			 || strcmp(argv[i], "-fPIE") == 0 || strcmp(argv[i], "-fpie") == 0)
			gen_set_pic(1);
		else if (strcmp(argv[i], "-fno-PIC") == 0 || strcmp(argv[i], "-fno-pic") == 0
			 || strcmp(argv[i], "-fno-PIE") == 0 || strcmp(argv[i], "-fno-pie") == 0)
			gen_set_pic(0);
#ifdef NIRCC_GCC_COMPAT
		else if ((strcmp(argv[i], "-isystem") == 0
			  || strcmp(argv[i], "-idirafter") == 0
			  || strcmp(argv[i], "-iquote") == 0) && i + 1 < argc)
			pp_add_include(argv[++i]);
		else if (strncmp(argv[i], "-isystem", 8) == 0
			 || strncmp(argv[i], "-idirafter", 10) == 0)
			pp_add_include(argv[i] + (argv[i][2] == 's' ? 8 : 10));
		else if ((strcmp(argv[i], "-x") == 0 || strcmp(argv[i], "-MF") == 0
			  || strcmp(argv[i], "-MT") == 0 || strcmp(argv[i], "-MQ") == 0
			  || strcmp(argv[i], "-aux-info") == 0
			  || strcmp(argv[i], "-include-pch") == 0) && i + 1 < argc)
			i++;
		else if (strcmp(argv[i], "-ansi") == 0)
			continue;
#endif
		else if (argv[i][0] == '-')
			continue;
		else
			in = argv[i];
	}
	if (!in) {
		fprintf(stderr, "usage: nircc [-m32|-m64] [-o out.s] file.c\n");
		return 1;
	}
	if (outpath && (strcmp(outpath, "/dev/stdout") == 0))
		outpath = NULL;
	target_set(bits);
	types_init();
	cur_file = in;
	src = read_file(in);
	if (nforce_inc) {
		char cwd[1024], *pref, *joined;
		size_t need = 1;
		int k;

		if (!getcwd(cwd, sizeof(cwd)))
			cwd[0] = '\0';
		for (k = 0; k < nforce_inc; k++)
			need += strlen(cwd) + strlen(force_inc[k]) + 16;
		pref = malloc(need + strlen(src) + 1);
		pref[0] = '\0';
		for (k = 0; k < nforce_inc; k++) {
			strcat(pref, "#include \"");
			if (force_inc[k][0] != '/' && access(force_inc[k], R_OK) == 0) {
				strcat(pref, cwd);
				strcat(pref, "/");
			}
			strcat(pref, force_inc[k]);
			strcat(pref, "\"\n");
		}
		joined = pref;
		strcat(joined, src);
		free(src);
		src = joined;
	}
	pre = preprocess(src, in);
    if (only_pp) {
        out = outpath ? fopen(outpath, "w") : stdout;
        if (!out)
            die("cannot write '%s'", outpath);
        fputs(pre, out);
        if (out != stdout)
            fclose(out);
        return 0;
    }
    toks = lex_all(pre);
	unit = parse_unit(toks);
	out = stdout;
	if (outpath) {
		out = fopen(outpath, "w");
		if (!out)
			die("cannot write '%s'", outpath);
	}
	gen_unit(unit, out);
	if (out != stdout)
		fclose(out);
	free(src);
	return 0;
}
