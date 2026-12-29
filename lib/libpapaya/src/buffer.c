#include "internal.h"

struct blit_args {
    uint32_t color;
    int src[4];
    int dst[4];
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
    default:
        return papaya__fail(EINVAL);
    }
}

int papaya_get_buffer_property_pv(papaya_buffer_t buf, int pname, void **param)
{
    if (!buf || !param || pname != PAPAYA_PROPERTY_POINTER) {
        return papaya__fail(EINVAL);
    }
    *param = buf->pixels;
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
    args.dst[2] = dst->width;
    args.dst[3] = dst->height;
    if (parse_attribs(&args, attribs) < 0 || !inside(dst, args.dst)) {
        return papaya__fail(EINVAL);
    }
    for (y = args.dst[1]; y < args.dst[1] + args.dst[3]; y++) {
        uint32_t *row = dst->pixels + (size_t)y * (size_t)dst->width;

        for (x = args.dst[0]; x < args.dst[0] + args.dst[2]; x++) {
            row[x] = args.color;
        }
    }
    return 0;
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
    args.src[2] = src->width;
    args.src[3] = src->height;
    args.dst[2] = dst->width;
    args.dst[3] = dst->height;
    if (parse_attribs(&args, attribs) < 0 ||
        !inside(src, args.src) || !inside(dst, args.dst)) {
        return papaya__fail(EINVAL);
    }
    for (y = 0; y < args.dst[3]; y++) {
        int sy = args.src[1] + (int)((int64_t)y * args.src[3] / args.dst[3]);
        const uint32_t *in = src->pixels + (size_t)sy * (size_t)src->width;
        uint32_t *out = dst->pixels + (size_t)(args.dst[1] + y) * (size_t)dst->width;

        for (x = 0; x < args.dst[2]; x++) {
            int sx = args.src[0] + (int)((int64_t)x * args.src[2] / args.dst[2]);

            out[args.dst[0] + x] = in[sx];
        }
    }
    return 0;
}
