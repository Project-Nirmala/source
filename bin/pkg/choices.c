#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "common.h"

static int
split_fields(char *line, char *f[5])
{
	int i;

	for (i = 0; i < 5; i++) {
		f[i] = line;
		if (i < 4 && (line = strchr(line, '|')))
			*line++ = 0;
		else if (i < 4)
			line = f[i] + strlen(f[i]);
	}
	return *f[0] != 0;
}

static int
count_labels(const char *s)
{
	int n = *s ? 1 : 0;

	for (; *s; s++)
		n += *s == ',';
	return n;
}

static char *
label_at(const char *s, int k)
{
	for (; k > 1 && (s = strchr(s, ',')); k--)
		s++;
	return s ? xasprintf("%.*s", (int)strcspn(s, ","), s) : xstrdup("");
}

static int
number_in(const char *s, int n)
{
	long v;

	if (!*s || strspn(s, "0123456789") != strlen(s))
		return 0;
	v = atol(s);
	return v >= 1 && v <= n ? (int)v : 0;
}

static char *
join(char *a, const char *sep, const char *b)
{
	char *r = xasprintf("%s%s%s", a, *a ? sep : "", b);

	free(a);
	return r;
}

static char *
normalize(const char *type, const char *value, int n)
{
	struct strv words = { 0 };
	char *copy, *out, *p, num[16];
	int k;
	size_t i;

	if (!strcmp(type, "yn")) {
		if (!strcmp(value, "y") || !strcmp(value, "Y") || !strcmp(value, "yes") ||
		    !strcmp(value, "YES") || !strcmp(value, "Yes") || !strcmp(value, "1"))
			return xstrdup("1");
		if (!strcmp(value, "n") || !strcmp(value, "N") || !strcmp(value, "no") ||
		    !strcmp(value, "NO") || !strcmp(value, "No") || !strcmp(value, "0"))
			return xstrdup("0");
		return NULL;
	}
	if (!strcmp(type, "menu"))
		return number_in(value, n) ? xstrdup(value) : NULL;
	out = xstrdup("");
	if (!strcmp(value, "a") || !strcmp(value, "A") || !strcmp(value, "all") || !strcmp(value, "ALL")) {
		for (k = 1; k <= n; k++) {
			snprintf(num, sizeof(num), "%d", k);
			out = join(out, " ", num);
		}
		return out;
	}
	if (!strcmp(value, "n") || !strcmp(value, "N") || !strcmp(value, "none") ||
	    !strcmp(value, "NONE") || !strcmp(value, "0"))
		return out;
	copy = xstrdup(value);
	for (p = copy; *p; p++)
		if (*p == ',')
			*p = ' ';
	sv_split(&words, copy);
	free(copy);
	for (i = 0; i < words.n; i++) {
		if (!number_in(words.v[i], n)) {
			free(out);
			sv_free(&words);
			return NULL;
		}
		out = join(out, " ", words.v[i]);
	}
	sv_free(&words);
	return out;
}

static char *
saved_value(const char *pkg, const char *name)
{
	char *path = xasprintf("%s/choices/%s", dbdir, pkg), *text = slurp(path), *line, *save = NULL, *res = NULL;
	size_t len = strlen(name);

	for (line = text; line && *line && !res; line = save) {
		if ((save = strchr(line, '\n')))
			*save++ = 0;
		if (!strncmp(line, name, len) && line[len] == '=')
			res = xstrdup(line + len + 1);
	}
	free(text);
	free(path);
	return res;
}

static char *
quoted(const char *s)
{
	char *out = xstrdup("'"), *t;

	for (; *s; s++) {
		t = *s == '\'' ? xasprintf("%s'\\''", out) : xasprintf("%s%c", out, *s);
		free(out);
		out = t;
	}
	t = xasprintf("%s'", out);
	free(out);
	return t;
}

static char *
ask(const char *type, const char *prompt, const char *labels, int n, const char *def, const char *name)
{
	char ans[256], *val, *p;
	int k;

	for (;;) {
		if (!strcmp(type, "yn"))
			fprintf(stderr, "  %s [%s] ", prompt, *def == '1' ? "Y/n" : "y/N");
		else {
			fprintf(stderr, "  %s\n", prompt);
			for (k = 1; k <= n; k++)
				fprintf(stderr, "    %d) %s\n", k, label_at(labels, k));
			val = xstrdup(def);
			for (p = val; *p; p++)
				if (*p == ' ')
					*p = ',';
			fprintf(stderr, "  %s [%s] ", !strcmp(type, "menu") ? "choice" : "numbers, A=all, N=none", val);
			free(val);
		}
		if (!fgets(ans, sizeof(ans), stdin))
			die("no input for option %s", name);
		ans[strcspn(ans, "\r\n")] = 0;
		if (!*ans)
			return xstrdup(def);
		if ((val = normalize(type, ans, n)))
			return val;
		fputs("  invalid answer, try again\n", stderr);
	}
}

void
choices_resolve(const char *pkg, const char *spec, int force, char **env, char **tag)
{
	char *copy, *line, *next, *answers = xstrdup(""), *path, sum[65];
	int prompt = force || (isatty(0) && !env_on("NIRPKG_NOCONFIRM")), shown = 0;

	*env = xstrdup("");
	*tag = xstrdup("");
	if (!*spec)
		return;
	copy = xstrdup(spec);
	for (line = copy; line; line = next) {
		char *f[5], *val = NULL, *saved, *envname, *t;
		const char *given;
		int n;

		if ((next = strchr(line, '\n')))
			*next++ = 0;
		if (!split_fields(line, f))
			continue;
		if (strspn(f[0], "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != strlen(f[0]) || strchr("0123456789", *f[0]))
			die("%s: bad option name '%s'", pkg, f[0]);
		if (strcmp(f[1], "yn") && strcmp(f[1], "menu") && strcmp(f[1], "multi"))
			die("%s: option %s has unknown type '%s'", pkg, f[0], f[1]);
		n = count_labels(f[4]);
		if (strcmp(f[1], "yn") && n < 1)
			die("%s: option %s has no choices", pkg, f[0]);
		envname = xasprintf("NIRPKG_%s", f[0]);
		given = getenv(envname);
		saved = saved_value(pkg, f[0]);
		if (given) {
			if (!(val = normalize(f[1], given, n)))
				die("%s: bad value '%s' for %s", pkg, given, envname);
		} else if (saved && !force)
			val = normalize(f[1], saved, n);
		if (!val) {
			char *def = saved && *saved ? normalize(f[1], saved, n) : NULL;

			if (!def && !(def = normalize(f[1], f[2], n)))
				die("%s: option %s has a bad default", pkg, f[0]);
			if (prompt) {
				if (!shown++)
					msg("%s: build options", pkg);
				val = ask(f[1], f[3], f[4], n, def, f[0]);
			} else
				val = xstrdup(def);
			free(def);
		}
		t = xasprintf("%s%s=%s\n", answers, f[0], val);
		free(answers);
		answers = t;
		t = xasprintf("%sexport %s=%s\n", *env, f[0], quoted(val));
		free(*env);
		*env = t;
		if (strcmp(f[1], "yn")) {
			struct strv words = { 0 };
			char *labels = xstrdup("");
			size_t i;

			sv_split(&words, val);
			for (i = 0; i < words.n; i++)
				labels = join(labels, ",", label_at(f[4], atoi(words.v[i])));
			t = xasprintf("%sexport %s_LABEL=%s\n", *env, f[0], quoted(labels));
			free(*env);
			*env = t;
			free(labels);
			sv_free(&words);
		}
		free(val);
		free(saved);
		free(envname);
	}
	free(copy);
	path = xasprintf("%s/choices", dbdir);
	mkdir_p(path);
	free(path);
	path = xasprintf("%s/choices/%s", dbdir, pkg);
	if (spit(path, answers) || sha256_file(path, sum))
		die("cannot save options of %s", pkg);
	*tag = xasprintf(".%.8s", sum);
	free(path);
	free(answers);
}

void
choices_print(const char *pkg, const char *spec)
{
	char *copy = xstrdup(spec), *line, *next;

	if (*spec)
		puts("options:");
	for (line = copy; line && *line; line = next) {
		char *f[5], *saved;

		if ((next = strchr(line, '\n')))
			*next++ = 0;
		if (!split_fields(line, f))
			continue;
		saved = saved_value(pkg, f[0]);
		printf("  %s (%s): %s%s%s%s\n", f[0], f[1], f[3], saved ? " [saved: " : "",
		       saved ? saved : "", saved ? "]" : "");
		free(saved);
	}
	free(copy);
}
