#ifndef _LIBC_FENV_H
#define _LIBC_FENV_H

#define FE_INVALID   0x01
#define FE_DIVBYZERO 0x04
#define FE_OVERFLOW  0x08
#define FE_UNDERFLOW 0x10
#define FE_INEXACT   0x20
#define FE_ALL_EXCEPT 0x3d

int feclearexcept(int excepts);
int fetestexcept(int excepts);
int feraiseexcept(int excepts);

#endif
