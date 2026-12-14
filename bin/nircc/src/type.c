#include "cc.h"

struct type *ty_void;
struct type *ty_char;
struct type *ty_int;
struct type *ty_long;
struct type *ty_short;
struct type *ty_bool;
struct type *ty_uchar; 
struct type *ty_ushort; 
struct type *ty_uint; 
struct type *ty_ulong;
struct type *ty_float;
struct type *ty_double;
struct type *ty_ldouble;
struct type *ty_llong;
struct type *ty_ullong;
struct type *ty_schar;

static struct type *make(enum type_kind kind, int size, int align)
{
	struct type *t;

	t = xalloc(sizeof *t);
	t->kind = kind;
	t->size = size;
	t->align = align;
	return t;
}

void types_init(void)
{
    ty_void = make(TY_VOID, 1, 1);
    ty_char = make(TY_CHAR, 1, 1);
    ty_char->is_plain = 1;
    ty_schar = make(TY_CHAR, 1, 1);
    ty_int = make(TY_INT, 4, 4);
    ty_long = make(TY_LONG, tg->word, tg->word);
    ty_short = make(TY_SHORT, 2, 2);
    ty_uchar = make(TY_CHAR, 1, 1);
    ty_uchar->is_unsigned = 1;
    ty_bool = make(TY_CHAR, 1, 1);
    ty_bool->is_unsigned = 1;
    ty_bool->is_bool = 1;
    ty_ushort = make(TY_SHORT, 2, 2);
    ty_ushort->is_unsigned = 1;
    ty_uint = make(TY_INT, 4, 4);
    ty_uint->is_unsigned = 1;
    ty_ulong = make(TY_LONG, tg->word, tg->word);
    ty_ulong->is_unsigned = 1;
    ty_float = make(TY_FLOAT, 4, 4);
    ty_double = make(TY_DOUBLE, 8, tg->bits == 64 ? 8 : 4);
    ty_ldouble = make(TY_DOUBLE, 8, tg->bits == 64 ? 8 : 4);
    ty_ldouble->is_ldouble = 1;
    if (tg->bits == 64) {
        ty_llong = make(TY_LONG, 8, 8);
        ty_llong->is_llong = 1;
        ty_ullong = make(TY_LONG, 8, 8);
        ty_ullong->is_llong = 1;
        ty_ullong->is_unsigned = 1;
    } else {
        ty_llong = ty_long;
        ty_ullong = ty_ulong;
    }
}

struct type *promote(struct type *t)
{
    if (t->kind == TY_CHAR || t->kind == TY_SHORT)
        return ty_int;
    return t;
}

struct type *common_type(struct type *a, struct type *b)
{
    if (is_fp(a) || is_fp(b)) {
        if (a->is_ldouble || b->is_ldouble)
            return ty_ldouble;
        if (a->kind == TY_DOUBLE || b->kind == TY_DOUBLE)
            return ty_double;
        return ty_float;
    }
    a = promote(a);
    b = promote(b);
    if (a->size > b->size)
        return a;
    if (b->size > a->size)
        return b;
    if (a->is_unsigned && !b->is_unsigned)
        return a;
    if (b->is_unsigned && !a->is_unsigned)
        return b;
    if (a->is_llong)
        return a;
    if (b->is_llong)
        return b;
    return a->kind == TY_LONG ? a : b;
}

struct type *type_unqual(struct type *t)
{
    struct type *u;

    if (!t->is_const && !t->is_atomic)
        return t;
    u = xalloc(sizeof *u);
    *u = *t;
    u->is_const = 0;
    u->is_atomic = 0;
    return u;
}

struct type *type_const(struct type *t)
{
    struct type *c;

    if (t->is_const || t->kind == TY_STRUCT || t->kind == TY_ARRAY
        || t->kind == TY_FUNC || t->kind == TY_VOID)
        return t;
    c = xalloc(sizeof *c);
    *c = *t;
    c->is_const = 1;
    return c;
}

static int params_compat(struct param *a, struct param *b)
{
    while (a && b) {
        if (!type_compat(a->ty, b->ty))
            return 0;
        a = a->next;
        b = b->next;
    }
    return !a && !b;
}

int type_compat(struct type *a, struct type *b)
{
    if (a == b)
        return 1;
    if (a->kind != b->kind || a->is_unsigned != b->is_unsigned
        || a->is_bool != b->is_bool || a->is_llong != b->is_llong
        || a->is_const != b->is_const
        || a->is_ldouble != b->is_ldouble || a->is_plain != b->is_plain)
        return 0;
    switch (a->kind) {
    case TY_PTR:
        return type_compat(a->base, b->base);
    case TY_ARRAY:
        if (a->len >= 0 && b->len >= 0 && a->len != b->len)
            return 0;
        return type_compat(a->base, b->base);
    case TY_FUNC:
        if (!type_compat(a->base, b->base))
            return 0;
        if (a->nparams < 0 || b->nparams < 0)
            return 1;
        if (a->nparams != b->nparams || a->variadic != b->variadic)
            return 0;
        return params_compat(a->params, b->params);
    case TY_STRUCT:
        return 0;
    default:
        return a->size == b->size;
    }
}

struct type *ptr_to(struct type *base)
{
	struct type *t;

	t = make(TY_PTR, tg->word, tg->word);
	t->base = base;
	return t;
}

struct type *array_of(struct type *base, long len)
{
	struct type *t;

	t = make(TY_ARRAY, len < 0 ? 0 : base->size * (int)len, base->align);
	t->base = base;
	t->len = len;
	return t;
}

struct type *new_struct(int is_union)
{
	struct type *t;

	t = make(TY_STRUCT, 0, 1);
	t->is_union = is_union;
	return t;
}

int align_to(int n, int a)
{
	return (n + a - 1) / a * a;
}

int is_integer(struct type *t)
{
    return t->kind == TY_CHAR || t->kind == TY_SHORT || t->kind == TY_INT
        || t->kind == TY_LONG;
}

int is_ptr(struct type *t)
{
	return t->kind == TY_PTR;
}

int is_fp(struct type *t)
{
	return t->kind == TY_FLOAT || t->kind == TY_DOUBLE;
}

int is_scalar(struct type *t)
{
	return is_integer(t) || is_ptr(t) || is_fp(t);
}

struct type *func_of(struct type *ret)
{
    struct type *t;

    t = make(TY_FUNC, 1, 1);
    t->base = ret;
    t->nparams = -1;
    return t;
}