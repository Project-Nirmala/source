#ifndef PKG_COMMON_H
#define PKG_COMMON_H

#include <stddef.h>

struct strv {
	char **v;
	size_t n;
	size_t cap;
};

struct entry {
	char *name;
	char *url;
	char *sum;
	char *base;
	char *repo;
};

struct recipe {
	char *pkgname;
	char *pkgver;
	char *pkgrel;
	char *pkgdesc;
	char *depends;
	char *source;
	char *sha256;
	char *choices;
	char *resume;
	char *handle;
};

extern const char *root;
extern const char *dbdir;
extern const char *cachedir;
extern const char *tmpbase;
extern const char *indexfile;
extern const char *reposfile;
extern const char *appindex_url;

void pkg_init(void);
_Noreturn void die(const char *fmt, ...);
void msg(const char *fmt, ...);
void progress(size_t done, size_t total);
void progress_end(void);
void *xmalloc(size_t n);
char *xstrdup(const char *s);
char *xasprintf(const char *fmt, ...);

void sv_add(struct strv *s, const char *x);
void sv_sort(struct strv *s);
int sv_find(const struct strv *s, const char *x);
void sv_split(struct strv *s, const char *text);
void sv_free(struct strv *s);
int sv_has(const struct strv *s, const char *x);
void check_name(const char *name);

int run(char *const argv[]);
int run_quiet(char *const argv[]);
int run_sh(const char *script, const char *a1, const char *a2, const char *a3);
char *capture(char *const argv[]);
char *pkg_strtok_r(char *s, const char *delim, char **save);
#define strtok_r pkg_strtok_r

char *slurp(const char *path);
int spit(const char *path, const char *data);
int mkdir_p(const char *path);
int rm_rf(const char *path);
int copy_file(const char *src, const char *dst);
int lexists(const char *path);
int is_dir(const char *path);
int same_file(const char *a, const char *b);
void list_manifest(const char *dir, struct strv *out);

int sha256_file(const char *path, char out[65]);

int fetch(const char *url, const char *dest);

void lock_db(void);
void unlock_db(void);
void need_root(void);
int confirm(int assume_yes);

int index_lookup(const char *spec, struct entry *e);
char *fetch_script(const char *spec, struct entry *e);
int recipe_load(const char *script, struct recipe *r);
int is_installed(const char *pkg);
char *installed_ver(const char *pkg);
char *installed_handle(const char *pkg);
char *handle_owner(const char *handle);
char *recipe_version(const struct recipe *r);
char *dep_name(const char *dep);
int version_cmp(const char *a, const char *b);
int dep_satisfied(const char *dep, const char *ver);

int env_on(const char *name);
int verbose(void);
void vmsg(const char *fmt, ...);
extern int fetch_mode;
void choices_resolve(const char *pkg, const char *spec, int force, char **env, char **tag);
void choices_print(const char *pkg, const char *spec);

#endif
