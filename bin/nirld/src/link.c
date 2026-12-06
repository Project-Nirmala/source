#include "ld.h"

static struct archive **grp;
static int ngrp;
static int capgrp;
static int linking;
static int ingroup;
static int whole;
static int capitems;

void add_libdir(const char *d)
{
	libdirs = xrealloc(libdirs, sizeof(*libdirs) * (size_t)(nlibdirs + 1));
	libdirs[nlibdirs++] = xstrdup(d);
}

static int exists(const char *p)
{
	FILE *f;

	f = fopen(p, "rb");
	if (!f)
		return 0;
	fclose(f);
	return 1;
}

static int so_kind(const char *p)
{
	size_t len;
	unsigned char *b;

	if (!exists(p))
		return 0;
	b = read_file(p, &len);
	if (b && len >= 4 && memcmp(b, "\177ELF", 4) == 0)
		return 1;
	return 2;
}

static char *find_lib(const char *name)
{
	char *p;
	int i;
	int so;

	if (name[0] == ':') {
		for (i = 0; i < nlibdirs; i++) {
			p = xalloc(strlen(libdirs[i]) + strlen(name) + 4);
			sprintf(p, "%s/%s", libdirs[i], name + 1);
			if (exists(p))
				return p;
		}
		if (exists(name + 1))
			return xstrdup(name + 1);
		die("cannot find -l%s", name);
	}
	for (i = 0; i < nlibdirs; i++) {
		p = xalloc(strlen(libdirs[i]) + strlen(name) + 8);
		sprintf(p, "%s/lib%s.so", libdirs[i], name);
		so = so_kind(p);
		if (so == 1 && !opt_static)
			return p;
		sprintf(p, "%s/lib%s.a", libdirs[i], name);
		if (exists(p))
			return p;
		if (so == 2) {
			sprintf(p, "%s/lib%s.so", libdirs[i], name);
			return p;
		}
	}
	die("cannot find -l%s", name);
	return NULL;
}

static void link_path(const char *path)
{
	unsigned char *buf;
	size_t len;
	struct archive *a;

	buf = read_file(path, &len);
	if (!buf)
		die("cannot open %s", path);
	if (len >= 8 && memcmp(buf, "!<arch>\n", 8) == 0) {
		a = archive_open(path, buf, len);
		if (whole) {
			ar_load_all(a);
			return;
		}
		if (ingroup) {
			if (ngrp == capgrp) {
				capgrp = capgrp ? capgrp * 2 : 8;
				grp = xrealloc(grp, sizeof(*grp) * (size_t)capgrp);
			}
			grp[ngrp++] = a;
		} else {
			while (ar_scan(a))
				;
		}
		return;
	}
	if (len >= 18 && memcmp(buf, "\177ELF", 4) == 0 && rd(buf + 16, 2) == ET_DYN) {
		dso_load(path, buf, len);
		return;
	}
	if (len >= 4 && memcmp(buf, "\177ELF", 4) != 0) {
		script_parse(path, buf, len, 1);
		return;
	}
	obj_load(obj_parse(path, buf, len));
}

static void close_group(void)
{
	int i;
	int n;

	do {
		n = 0;
		for (i = 0; i < ngrp; i++)
			n += ar_scan(grp[i]);
	} while (n);
	ngrp = 0;
}

static void process(int kind, const char *arg)
{
	switch (kind) {
	case IT_FILE:
		link_path(arg);
		break;
	case IT_LIB:
		link_path(find_lib(arg));
		break;
	case IT_GROUP_START:
		ingroup = 1;
		break;
	case IT_GROUP_END:
		ingroup = 0;
		close_group();
		break;
	case IT_WHOLE_ON:
		whole = 1;
		break;
	case IT_WHOLE_OFF:
		whole = 0;
		break;
	}
}

void item_add(int kind, const char *arg)
{
	if (linking) {
		process(kind, arg);
		return;
	}
	if (nitems == capitems) {
		capitems = capitems ? capitems * 2 : 16;
		items = xrealloc(items, sizeof(*items) * (size_t)capitems);
	}
	items[nitems].kind = kind;
	items[nitems].arg = arg ? xstrdup(arg) : NULL;
	nitems++;
}

void link_inputs(void)
{
	int i;
	int n;

	linking = 1;
	n = nitems;
	for (i = 0; i < n; i++)
		process(items[i].kind, items[i].arg);
	if (ingroup)
		close_group();
	if (ninputs == 0)
		die("no input objects were linked");
}
