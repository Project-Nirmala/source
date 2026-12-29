#ifndef _LIBC_STDIO_H
#define _LIBC_STDIO_H

#include <stddef.h>
#include <stdarg.h>
#include <sys/types.h>

#define EOF      (-1)
#define BUFSIZ   4096
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF   0
#define _IOLBF   1
#define _IONBF   2

#define FOPEN_MAX 16
#define P_tmpdir  "/tmp"
typedef struct _FILE FILE;

extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;

FILE  *fopen(const char *path, const char *mode);
FILE  *fdopen(int fd, const char *mode);
FILE  *freopen(const char *path, const char *mode, FILE *f);
FILE  *popen(const char *cmd, const char *mode);
int    fclose(FILE *f);
int    pclose(FILE *f);
int    fflush(FILE *f);
size_t fread(void *buf, size_t size, size_t n, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t n, FILE *f);
int    fgetc(FILE *f);
ssize_t getline(char **line, size_t *n, FILE *f);
FILE  *fmemopen(void *buf, size_t size, const char *mode);
int    getc(FILE *f);
int    getchar(void);
int    ungetc(int c, FILE *f);
char  *fgets(char *s, int n, FILE *f);
int    fputc(int c, FILE *f);
int    putc(int c, FILE *f);
int    putchar(int c);
int    fputs(const char *s, FILE *f);
int    puts(const char *s);
int    fseek(FILE *f, long off, int whence);
long   ftell(FILE *f);
void   rewind(FILE *f);
int    feof(FILE *f);
int    ferror(FILE *f);
void   clearerr(FILE *f);

int    getc_unlocked(FILE *f);
int    getchar_unlocked(void);
int    putc_unlocked(int c, FILE *f);
int    putchar_unlocked(int c);
int    feof_unlocked(FILE *f);
int    ferror_unlocked(FILE *f);
int    fflush_unlocked(FILE *f);
size_t fread_unlocked(void *buf, size_t size, size_t n, FILE *f);
size_t fwrite_unlocked(const void *buf, size_t size, size_t n, FILE *f);
char  *fgets_unlocked(char *s, int n, FILE *f);
int    fputs_unlocked(const char *s, FILE *f);
void   flockfile(FILE *f);
int    ftrylockfile(FILE *f);
void   funlockfile(FILE *f);
int    fileno(FILE *f);
int    setvbuf(FILE *f, char *buf, int mode, size_t size);
void   setbuf(FILE *f, char *buf);
int    remove(const char *path);
int    rename(const char *from, const char *to);
void   perror(const char *msg);

int printf(const char *fmt, ...);
int fprintf(FILE *f, const char *fmt, ...);
int dprintf(int fd, const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vprintf(const char *fmt, va_list ap);
int vfprintf(FILE *f, const char *fmt, va_list ap);
int vsprintf(char *buf, const char *fmt, va_list ap);
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);

int sscanf(const char *s, const char *fmt, ...);
int fscanf(FILE *f, const char *fmt, ...);
int vfscanf(FILE *f, const char *fmt, va_list ap);
void setlinebuf(FILE *f);
int vsscanf(const char *s, const char *fmt, va_list ap);

int     fseeko(FILE *f, off_t off, int whence);
off_t   ftello(FILE *f);
FILE   *tmpfile(void);
char   *tempnam(const char *dir, const char *pfx);
int     asprintf(char **out, const char *fmt, ...);
int     vasprintf(char **out, const char *fmt, va_list ap);
ssize_t getdelim(char **line, size_t *n, int delim, FILE *f);

char *fgetln(FILE *f, size_t *len);
#endif
