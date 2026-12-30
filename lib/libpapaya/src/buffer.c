#include "internal.h"

struct blit_args {
    uint32_t color;
    int src[4];
    int dst[4];
    int alpha;
    int transparency;
    int quality;
};

int papaya_get_buffer_property_iv(papaya_buffer_t buf, int pname, int *param)
{
    if (!buf || !param) {
        return papaya__fail(EINVAL);
    }
    switch (pname) {
    case PAPAYA_PROPERTY_BUFFER_SIZE:
        param[0] = buf->width;
        param[1] = buf->height;
        return 0;
    case PAPAYA_PROPERTY_STRIDE:
        param[0] = buf->stride;
        return 0;
    case PAPAYA_PROPERTY_FORMAT:
        param[0] = buf->format;
        return 0;
    case PAPAYA_PROPERTY_PLANE_OFFSET:
        param[0] = 0;
        param[1] = buf->format == PAPAYA_FORMAT_NV12 ? buf->stride * buf->height : 0;
        return 0;
    default:
        return papaya__fail(EINVAL);
    }
}

int papaya_get_buffer_property_pv(papaya_buffer_t buf, int pname, void **param)
{
    if (buf && param && pname == PAPAYA_PROPERTY_USER_DATA) {
        *param = buf->user;
        return 0;
    }
    if (!buf || !param || pname != PAPAYA_PROPERTY_POINTER) {
        return papaya__fail(EINVAL);
    }
    *param = buf->data;
    return 0;
}

int papaya_set_buffer_property_pv(papaya_buffer_t buf, int pname, void **param)
{
    if (!buf || !param || pname != PAPAYA_PROPERTY_USER_DATA) {
        return papaya__fail(EINVAL);
    }
    buf->user = param[0];
    return 0;
}

int papaya_get_buffer_property_llv(papaya_buffer_t buf, int pname, long long *param)
{
    if (!buf || !param) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_BUFFER_SIZE) {
        param[0] = buf->width;
        param[1] = buf->height;
    } else if (pname == PAPAYA_PROPERTY_STRIDE) {
        param[0] = buf->stride;
    } else if (pname == PAPAYA_PROPERTY_FORMAT) {
        param[0] = buf->format;
    } else {
        return papaya__fail(EINVAL);
    }
    return 0;
}

static int parse_attribs(struct blit_args *args, const int *attribs)
{
    int i;

    for (i = 0; attribs && attribs[i] != PAPAYA_BLIT_END; i += 2) {
        int name = attribs[i];
        int value = attribs[i + 1];

        if (name == PAPAYA_BLIT_COLOR) {
            args->color = (uint32_t)value;
        } else if (name >= PAPAYA_BLIT_SOURCE_X && name <= PAPAYA_BLIT_SOURCE_HEIGHT) {
            args->src[name - PAPAYA_BLIT_SOURCE_X] = value;
        } else if (name >= PAPAYA_BLIT_DESTINATION_X &&
                   name <= PAPAYA_BLIT_DESTINATION_HEIGHT) {
            args->dst[name - PAPAYA_BLIT_DESTINATION_X] = value;
        } else if (name == PAPAYA_BLIT_GLOBAL_ALPHA && value >= 0 && value <= 255) {
            args->alpha = value;
        } else if (name == PAPAYA_BLIT_TRANSPARENCY &&
                   (value == PAPAYA_TRANSPARENCY_NONE ||
                    value == PAPAYA_TRANSPARENCY_SOURCE_OVER)) {
            args->transparency = value;
        } else if (name == PAPAYA_BLIT_QUALITY &&
                   (value == PAPAYA_QUALITY_NEAREST || value == PAPAYA_QUALITY_BILINEAR)) {
            args->quality = value;
        } else {
            return -1;
        }
    }
    return 0;
}

static int inside(const struct papaya_buffer *buf, const int *r)
{
    return r[0] >= 0 && r[1] >= 0 && r[2] > 0 && r[3] > 0 &&
           r[0] < buf->width && r[1] < buf->height &&
           r[2] <= buf->width - r[0] && r[3] <= buf->height - r[1];
}

int papaya_fill(papaya_context_t ctx, papaya_buffer_t dst, const int *attribs)
{
    struct blit_args args = { 0 };
    int x;
    int y;

    if (!ctx || !dst) {
        return papaya__fail(EINVAL);
    }
    if (papaya__is_yuv(dst->format)) {
        return papaya__fail(ENOTSUP);
    }
    args.dst[2] = dst->width;
    args.dst[3] = dst->height;
    if (parse_attribs(&args, attribs) < 0 || !inside(dst, args.dst)) {
        return papaya__fail(EINVAL);
    }
    for (y = args.dst[1]; y < args.dst[1] + args.dst[3]; y++) {
        for (x = args.dst[0]; x < args.dst[0] + args.dst[2]; x++) {
            papaya__store(dst, x, y, args.color);
        }
    }
    return 0;
}

static uint32_t mix(uint32_t a, uint32_t b, unsigned t)
{
    uint32_t out = 0;
    int shift;

    for (shift = 0; shift < 32; shift += 8) {
        unsigned p = (a >> shift) & 0xFF;
        unsigned q = (b >> shift) & 0xFF;

        out |= (uint32_t)((p * (256 - t) + q * t) >> 8) << shift;
    }
    return out;
}

static void sample_axis(int i, int origin, int from, int to, int *a, int *b, unsigned *t)
{
    int64_t pos = (((int64_t)i * 2 + 1) * from * 128) / to - 128;
    int low;

    if (pos < 0) {
        pos = 0;
    }
    low = (int)(pos >> 8);
    *a = origin + low;
    *b = origin + (low + 1 < from ? low + 1 : low);
    *t = (unsigned)(pos & 0xFF);
}

static uint32_t sample(const struct papaya_buffer *src, const struct blit_args *args,
                       int x, int y)
{
    int x0, x1, y0, y1;
    unsigned tx, ty;

    if (args->quality == PAPAYA_QUALITY_NEAREST) {
        return papaya__load(src,
                            args->src[0] + (int)((int64_t)x * args->src[2] / args->dst[2]),
                            args->src[1] + (int)((int64_t)y * args->src[3] / args->dst[3]));
    }
    sample_axis(x, args->src[0], args->src[2], args->dst[2], &x0, &x1, &tx);
    sample_axis(y, args->src[1], args->src[3], args->dst[3], &y0, &y1, &ty);
    return mix(mix(papaya__load(src, x0, y0), papaya__load(src, x1, y0), tx),
               mix(papaya__load(src, x0, y1), papaya__load(src, x1, y1), tx), ty);
}

int papaya_blit(papaya_context_t ctx, papaya_buffer_t dst, papaya_buffer_t src,
                const int *attribs)
{
    struct blit_args args = { 0 };
    int x;
    int y;

    if (!ctx || !dst || !src || dst == src) {
        return papaya__fail(EINVAL);
    }
    if (papaya__is_yuv(dst->format)) {
        return papaya__fail(ENOTSUP);
    }
    args.alpha = 255;
    args.src[2] = src->width;
    args.src[3] = src->height;
    args.dst[2] = dst->width;
    args.dst[3] = dst->height;
    if (parse_attribs(&args, attribs) < 0 ||
        !inside(src, args.src) || !inside(dst, args.dst)) {
        return papaya__fail(EINVAL);
    }
    for (y = 0; y < args.dst[3]; y++) {
        for (x = 0; x < args.dst[2]; x++) {
            int dx = args.dst[0] + x;
            int dy = args.dst[1] + y;
            uint32_t pixel = sample(src, &args, x, y);
            unsigned alpha = (unsigned)args.alpha;

            if (args.transparency && papaya__has_alpha(src->format)) {
                alpha = alpha * (pixel >> 24) / 255;
            }
            if (alpha == 255) {
                papaya__store(dst, dx, dy, pixel);
            } else if (alpha) {
                papaya__store(dst, dx, dy,
                              papaya__blend(papaya__load(dst, dx, dy), pixel, alpha));
            }
        }
    }
    return 0;
}
