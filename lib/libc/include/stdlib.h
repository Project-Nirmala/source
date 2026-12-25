#ifndef _LIBC_STDLIB_H
#define _LIBC_STDLIB_H

#include <stddef.h>
#include <stdint.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX     32767

extern char **environ;

void *malloc(size_t n);
void *calloc(size_t count, size_t size);
void *realloc(void *p, size_t n);
void  free(void *p);
void *sbrk(long inc);

void exit(int status) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));
int  atexit(void (*fn)(void));
int  system(const char *cmd);

char *getenv(const char *name);
int   setenv(const char *name, const char *value, int overwrite);
int   unsetenv(const char *name);
int   putenv(char *string);

int           atoi(const char *s);
long          atol(const char *s);
double        atof(const char *s);
long          strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
double        strtod(const char *s, char **end);

int  abs(int v);
long labs(long v);
long long llabs(long long v);
int  rand(void);
void srand(unsigned seed);

void  qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
void *bsearch(const void *key, const void *base, size_t n, size_t size,
              int (*cmp)(const void *, const void *));
const char *strerror(int err);

long long strtoll(const char *s, char **end, int base);
#define alloca(n) __builtin_alloca(n)

long random(void);
void srandom(unsigned seed);

char *realpath(const char *path, char *resolved);
int mkstemp(char *tmpl);
int mkstemps(char *tmpl, int suffixlen);
int getsubopt(char **optionp, char *const *tokens, char **valuep);
char *mkdtemp(char *tmpl);
int mkdtemps(char *tmpl, int suffix);

unsigned long long strtoull(const char *s, char **end, int base);

#define MB_CUR_MAX 1
int mblen(const char *s, size_t n);
int mbtowc(wchar_t *wc, const char *s, size_t n);
int wctomb(char *s, wchar_t wc);
void *reallocarray(void *p, size_t n, size_t size);
void *recallocarray(void *p, size_t oldn, size_t newn, size_t size);
long long strtonum(const char *s, long long min, long long max, const char **errstr);
const char *getprogname(void);
void setprogname(const char *name);
typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;
div_t   div(int num, int den);
ldiv_t  ldiv(long num, long den);
lldiv_t lldiv(long long num, long long den);
long long atoll(const char *s);
float   strtof(const char *s, char **end);
long double strtold(const char *s, char **end);
size_t  mbstowcs(wchar_t *dst, const char *src, size_t n);
size_t  wcstombs(char *dst, const wchar_t *src, size_t n);
void arc4random_buf(void *buf, size_t n);
unsigned int arc4random(void);
unsigned int arc4random_uniform(unsigned int bound);
void freezero(void *p, size_t n);
int heapsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
int mergesort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
char *mktemp(char *tmpl);

#endif
