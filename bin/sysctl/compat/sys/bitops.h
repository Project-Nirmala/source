#include <stdint.h>
#include <string.h>
#define __BITMAP_SIZE(t, n) (((n) + 8 * sizeof(t) - 1) / (8 * sizeof(t)))
#define __BITMAP_TYPE(name, t, n) struct name { t _b[__BITMAP_SIZE(t, n)]; }
#define __BITMAP_BITS(p) (8 * sizeof((p)->_b[0]))
#define __BITMAP_ISSET(i, p) ((p)->_b[(i) / __BITMAP_BITS(p)] & (1U << ((i) % __BITMAP_BITS(p))))
#define __BITMAP_SET(i, p) ((p)->_b[(i) / __BITMAP_BITS(p)] |= 1U << ((i) % __BITMAP_BITS(p)))
#define __BITMAP_ZERO(p) memset((p), 0, sizeof(*(p)))
