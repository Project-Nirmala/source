#ifndef _LIBC_MATH_H
#define _LIBC_MATH_H

double __builtin_nan(const char *s);
float __builtin_nanf(const char *s);
float __builtin_inff(void);

#define HUGE_VAL   (__builtin_huge_val())
#define HUGE_VALF  (1.0f / 0.0f)
#define HUGE_VALL  ((long double)(1.0 / 0.0))
#define INFINITY   (__builtin_inff())
#define NAN        (0.0f / 0.0f)

#define M_E        2.7182818284590452354
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_SQRT2    1.41421356237309504880

#define isnan(x)    __builtin_isnan(x)
#define isinf(x)    __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x)  __builtin_signbit(x)

double fabs(double x);
double floor(double x);
double ceil(double x);
float  ceilf(float x);
float  floorf(float x);
double trunc(double x);
double round(double x);
double fmod(double x, double y);
double sqrt(double x);
float  sqrtf(float x);
double cbrt(double x);
double exp(double x);
double log(double x);
double log2(double x);
double log10(double x);
double pow(double x, double y);
double sin(double x);
double cos(double x);
double tan(double x);
double atan(double x);
double atan2(double y, double x);
double asin(double x);
double acos(double x);
double sinh(double x);
double cosh(double x);
double tanh(double x);
double hypot(double x, double y);
double modf(double x, double *ip);
double frexp(double x, int *e);
double ldexp(double x, int e);
double copysign(double x, double y);

static inline int __islessgreater(double x, double y)
{
    return x < y || x > y;
}

static inline int __isunordered(double x, double y)
{
    return x != x || y != y;
}

#define isgreater(x, y)      ((x) > (y))
#define isgreaterequal(x, y) ((x) >= (y))
#define isless(x, y)         ((x) < (y))
#define islessequal(x, y)    ((x) <= (y))
#define islessgreater(x, y)  __islessgreater((x), (y))
#define isunordered(x, y)    __isunordered((x), (y))

#endif
