#ifndef _LIBC_STRING_H
#define _LIBC_STRING_H

#include <stddef.h>

void  *memcpy(void *d, const void *s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void  *memset(void *d, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strchr(const char *s, int c);
char  *strstr(const char *haystack, const char *needle);
char  *strcpy(char *d, const char *s);
char  *strrchr(const char *s, int c);
char  *strncpy(char *d, const char *s, size_t n);
char  *strcat(char *d, const char *s);
char  *strncat(char *d, const char *s, size_t n);
void  *memchr(const void *s, int c, size_t n);
size_t strspn(const char *s, const char *accept);
size_t strcspn(const char *s, const char *reject);
char  *strpbrk(const char *s, const char *accept);
char  *strdup(const char *s);
char  *strndup(const char *s, size_t n);
size_t strlcpy(char *dst, const char *src, size_t size);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
char  *strcasestr(const char *haystack, const char *needle);

char *strtok(char *s, const char *delim);
char *stpncpy(char *d, const char *s, size_t n);

void *mempcpy(void *d, const void *s, size_t n);
char *stpcpy(char *d, const char *s);
char *strchrnul(const char *s, int c);
char *strsignal(int sig);
const char *strerror(int err);

int ffs(int v);

size_t strlcat(char *dst, const char *src, size_t size);
char  *strsep(char **sp, const char *delim);
size_t strnlen(const char *s, size_t max);
char *strtok_r(char *s, const char *delim, char **save);
void *memmem(const void *h, size_t hl, const void *n, size_t nl);
void *memrchr(const void *s, int c, size_t n);

int    strcoll(const char *a, const char *b);
size_t strxfrm(char *dst, const char *src, size_t n);
void bcopy(const void *src, void *dst, size_t n);
void explicit_bzero(void *p, size_t n);
void bzero(void *p, size_t n);
int timingsafe_bcmp(const void *a, const void *b, size_t n);
int timingsafe_memcmp(const void *a, const void *b, size_t n);
#endif
