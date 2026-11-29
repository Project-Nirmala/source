#include <math.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>

static uint64_t bits(double x)
{
    uint64_t u;

    memcpy(&u, &x, sizeof(u));
    return u;
}

static double from_bits(uint64_t u)
{
    double x;

    memcpy(&x, &u, sizeof(x));
    return x;
}

double fabs(double x)
{
    return from_bits(bits(x) & ~(1ULL << 63));
}

double copysign(double x, double y)
{
    return from_bits((bits(x) & ~(1ULL << 63)) | (bits(y) & (1ULL << 63)));
}

double trunc(double x)
{
    if (!(fabs(x) < 4503599627370496.0))
        return x;
    return copysign((double)(long long)x, x);
}

double floor(double x)
{
    double t = trunc(x);

    return (t > x) ? t - 1.0 : t;
}

double ceil(double x)
{
    double t = trunc(x);

    return (t < x) ? t + 1.0 : t;
}

double round(double x)
{
    double t = trunc(x);

    if (fabs(x - t) >= 0.5)
        t += copysign(1.0, x);
    return t;
}

double sqrt(double x)
{
    double r;

    if (x < 0.0) {
        errno = EDOM;
        return NAN;
    }
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

double fmod(double x, double y)
{
    double r;

    if (y == 0.0 || isinf(x)) {
        errno = EDOM;
        return NAN;
    }
    if (isnan(x) || isnan(y))
        return NAN;
    if (isinf(y))
        return x;
    __asm__("fldl %2\n\tfldl %1\n"
            "1:\tfprem\n\tfnstsw %%ax\n\ttestb $4, %%ah\n\tjnz 1b\n\tfstp %%st(1)"
            : "=t"(r) : "m"(x), "m"(y) : "ax", "cc");
    return r;
}

#define EXP2_SEQ "fld %%st(0)\n\tfrndint\n\tfxch\n\tfsub %%st(1), %%st\n\tf2xm1\n\tfld1\n\tfaddp\n\tfscale\n\tfstp %%st(1)"

static double log2_x87(double x)
{
    double r;

    __asm__("fld1\n\tfldl %1\n\tfyl2x" : "=t"(r) : "m"(x));
    return r;
}

double exp(double x)
{
    if (isnan(x))
        return x;
    if (x > 709.782712893384) {
        errno = ERANGE;
        return HUGE_VAL;
    }
    if (x < -745.2) {
        errno = ERANGE;
        return 0.0;
    }
    {
        double r;

        __asm__("fldl %1\n\tfldl2e\n\tfmulp\n\t" EXP2_SEQ : "=t"(r) : "m"(x));
        return r;
    }
}

double log2(double x)
{
    if (isnan(x))
        return x;
    if (x < 0.0) {
        errno = EDOM;
        return NAN;
    }
    if (x == 0.0) {
        errno = ERANGE;
        return -HUGE_VAL;
    }
    if (isinf(x))
        return x;
    return log2_x87(x);
}

double log(double x)
{
    double r;

    if (isnan(x))
        return x;
    if (x < 0.0) {
        errno = EDOM;
        return NAN;
    }
    if (x == 0.0) {
        errno = ERANGE;
        return -HUGE_VAL;
    }
    if (isinf(x))
        return x;
    __asm__("fldln2\n\tfldl %1\n\tfyl2x" : "=t"(r) : "m"(x));
    return r;
}

double log10(double x)
{
    double r;

    if (isnan(x))
        return x;
    if (x < 0.0) {
        errno = EDOM;
        return NAN;
    }
    if (x == 0.0) {
        errno = ERANGE;
        return -HUGE_VAL;
    }
    if (isinf(x))
        return x;
    __asm__("fldlg2\n\tfldl %1\n\tfyl2x" : "=t"(r) : "m"(x));
    return r;
}

static int is_int(double y)
{
    return fabs(y) >= 9007199254740992.0 || y == trunc(y);
}

static int is_odd(double y)
{
    return fabs(y) < 9007199254740992.0 && y == trunc(y) && fmod(y, 2.0) != 0.0;
}

double pow(double x, double y)
{
    double r;

    if (y == 0.0 || x == 1.0)
        return 1.0;
    if (isnan(x) || isnan(y))
        return NAN;
    if (x == 0.0) {
        if (y < 0.0) {
            errno = ERANGE;
            return is_odd(y) ? copysign(HUGE_VAL, x) : HUGE_VAL;
        }
        return is_odd(y) ? x : 0.0;
    }
    if (isinf(y)) {
        double a = fabs(x);

        if (a == 1.0)
            return 1.0;
        return (a > 1.0) == (y > 0.0) ? HUGE_VAL : 0.0;
    }
    if (isinf(x)) {
        if (x > 0.0)
            return y > 0.0 ? HUGE_VAL : 0.0;
        if (y > 0.0)
            return is_odd(y) ? -HUGE_VAL : HUGE_VAL;
        return is_odd(y) ? -0.0 : 0.0;
    }
    if (x < 0.0) {
        if (!is_int(y)) {
            errno = EDOM;
            return NAN;
        }
        r = pow(-x, y);
        return is_odd(y) ? -r : r;
    }
    if (y == 1.0)
        return x;
    r = y * log2_x87(x);
    if (r > 1024.0) {
        errno = ERANGE;
        return HUGE_VAL;
    }
    if (r < -1080.0) {
        errno = ERANGE;
        return 0.0;
    }
    __asm__("fldl %1\n\tfldl %2\n\tfyl2x\n\t" EXP2_SEQ : "=t"(r) : "m"(y), "m"(x));
    return r;
}

double sin(double x)
{
    double r;

    if (isnan(x))
        return x;
    if (isinf(x)) {
        errno = EDOM;
        return NAN;
    }
    if (fabs(x) >= 9.0e18)
        x = fmod(x, 6.283185307179586476925286766559);
    __asm__("fldl %1\n\tfsin" : "=t"(r) : "m"(x));
    return r;
}

double cos(double x)
{
    double r;

    if (isnan(x))
        return x;
    if (isinf(x)) {
        errno = EDOM;
        return NAN;
    }
    if (fabs(x) >= 9.0e18)
        x = fmod(x, 6.283185307179586476925286766559);
    __asm__("fldl %1\n\tfcos" : "=t"(r) : "m"(x));
    return r;
}

double tan(double x)
{
    double r;

    if (isnan(x) || isinf(x))
        return NAN;
    if (fabs(x) >= 9.0e18)
        x = fmod(x, 3.1415926535897932384626433832795);
    __asm__("fldl %1\n\tfptan\n\tfstp %%st(0)" : "=t"(r) : "m"(x));
    return r;
}

double atan2(double y, double x)
{
    double r;

    if (isnan(x) || isnan(y))
        return NAN;
    __asm__("fldl %1\n\tfldl %2\n\tfpatan" : "=t"(r) : "m"(y), "m"(x));
    return r;
}

double atan(double x)
{
    return atan2(x, 1.0);
}

double asin(double x)
{
    if (x > 1.0 || x < -1.0) {
        errno = EDOM;
        return NAN;
    }
    return atan2(x, sqrt((1.0 - x) * (1.0 + x)));
}

double acos(double x)
{
    if (x > 1.0 || x < -1.0) {
        errno = EDOM;
        return NAN;
    }
    return atan2(sqrt((1.0 - x) * (1.0 + x)), x);
}

double sinh(double x)
{
    double e;

    if (fabs(x) < 0.5) {
        double x2 = x * x;

        return x * (1.0 + x2 / 6.0 * (1.0 + x2 / 20.0 * (1.0 + x2 / 42.0 * (1.0 + x2 / 72.0 *
               (1.0 + x2 / 110.0 * (1.0 + x2 / 156.0 * (1.0 + x2 / 210.0)))))));
    }
    e = exp(fabs(x));
    return copysign((e - 1.0 / e) / 2.0, x);
}

double cosh(double x)
{
    double e = exp(fabs(x));

    return (e + 1.0 / e) / 2.0;
}

double tanh(double x)
{
    double e;

    if (x > 20.0)
        return 1.0;
    if (x < -20.0)
        return -1.0;
    if (fabs(x) < 0.5)
        return sinh(x) / cosh(x);
    e = exp(2.0 * x);
    return (e - 1.0) / (e + 1.0);
}

double hypot(double x, double y)
{
    return sqrt(x * x + y * y);
}

double modf(double x, double *ip)
{
    double t = trunc(x);

    *ip = t;
    if (isinf(x))
        return copysign(0.0, x);
    return copysign(x - t, x);
}

double frexp(double x, int *e)
{
    uint64_t u = bits(x);
    int ex = (int)((u >> 52) & 0x7ff);

    *e = 0;
    if (x == 0.0 || isnan(x) || isinf(x))
        return x;
    if (!ex) {
        x *= 18014398509481984.0;
        u = bits(x);
        ex = (int)((u >> 52) & 0x7ff) - 54;
    }
    *e = ex - 1022;
    return from_bits((u & ~(0x7ffULL << 52)) | (1022ULL << 52));
}

double ldexp(double x, int e)
{
    if (x == 0.0 || isnan(x) || isinf(x))
        return x;
    while (e > 1000) {
        x *= 0x1p1000;
        e -= 1000;
    }
    while (e < -1000) {
        x *= 0x1p-1000;
        e += 1000;
    }
    return x * from_bits((uint64_t)(e + 1023) << 52);
}
