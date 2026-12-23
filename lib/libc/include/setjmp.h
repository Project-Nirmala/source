#ifndef _LIBC_SETJMP_H
#define _LIBC_SETJMP_H

/* 8 saved registers, then the savemask flag and mask used by sigsetjmp */
typedef long jmp_buf[10];

int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);
#define sigjmp_buf jmp_buf
int sigsetjmp(sigjmp_buf env, int savemask);
void siglongjmp(sigjmp_buf env, int val);

#endif
