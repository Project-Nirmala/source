#include "internal.h"

void papaya__damage(struct papaya_context *ctx, int x, int y, int width, int height)
{
    struct papaya_rect *d = &ctx->damage;
    int x2 = x + width;
    int y2 = y + height;

    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    if (x2 > ctx->display.width) {
        x2 = ctx->display.width;
    }
    if (y2 > ctx->display.height) {
        y2 = ctx->display.height;
    }
    if (x >= x2 || y >= y2) {
        return;
    }
    if (d->x1 >= d->x2) {
        d->x1 = x;
        d->y1 = y;
        d->x2 = x2;
        d->y2 = y2;
        return;
    }
    if (x < d->x1) {
        d->x1 = x;
    }
    if (y < d->y1) {
        d->y1 = y;
    }
    if (x2 > d->x2) {
        d->x2 = x2;
    }
    if (y2 > d->y2) {
        d->y2 = y2;
    }
}

void papaya__damage_all(struct papaya_context *ctx)
{
    papaya__damage(ctx, 0, 0, ctx->display.width, ctx->display.height);
}

void papaya__damage_window(struct papaya_window *win)
{
    papaya__damage(win->ctx, win->position[0], win->position[1],
                   win->size[0], win->size[1]);
}

struct papaya_window *papaya__window_at(struct papaya_context *ctx, int x, int y)
{
    struct papaya_window *win;
    struct papaya_window *hit = NULL;

    for (win = ctx->windows; win; win = win->next) {
        if (win->visible && win->front >= 0 &&
            x >= win->position[0] && y >= win->position[1] &&
            x - win->position[0] < win->size[0] &&
            y - win->position[1] < win->size[1]) {
            hit = win;
        }
    }
    return hit;
}

static uint32_t blend(uint32_t dst, uint32_t src, unsigned alpha)
{
    uint32_t out = 0xFF000000u;
    int shift;

    for (shift = 0; shift < 24; shift += 8) {
        unsigned s = (src >> shift) & 0xFF;
        unsigned d = (dst >> shift) & 0xFF;
        unsigned c = (s * alpha + d * (255 - alpha) + 127) / 255;

        out |= (uint32_t)c << shift;
    }
    return out;
}

static void draw_window(struct papaya_context *ctx, const struct papaya_window *win)
{
    const struct papaya_buffer *buf = win->buffers[win->front];
    const struct papaya_rect *d = &ctx->damage;
    int translucent = win->transparency == PAPAYA_TRANSPARENCY_SOURCE_OVER;
    int x;
    int y;

    for (y = d->y1; y < d->y2; y++) {
        int wy = y - win->position[1];
        int64_t sy;
        uint32_t *out;

        if (wy < 0 || wy >= win->size[1]) {
            continue;
        }
        sy = win->source_position[1] +
             (int64_t)wy * win->source_size[1] / win->size[1];
        if (sy < 0 || sy >= buf->height) {
            continue;
        }
        out = ctx->shadow + (size_t)y * (size_t)ctx->display.width;
        for (x = d->x1; x < d->x2; x++) {
            int wx = x - win->position[0];
            int64_t sx;
            uint32_t pixel;
            unsigned alpha;

            if (wx < 0 || wx >= win->size[0]) {
                continue;
            }
            sx = win->source_position[0] +
                 (int64_t)wx * win->source_size[0] / win->size[0];
            if (sx < 0 || sx >= buf->width) {
                continue;
            }
            pixel = buf->pixels[(size_t)sy * (size_t)buf->width + (size_t)sx];
            alpha = (unsigned)win->alpha;
            if (translucent && buf->format == PAPAYA_FORMAT_RGBA8888) {
                alpha = alpha * (pixel >> 24) / 255;
            }
            if (!translucent || alpha == 255) {
                out[x] = pixel | 0xFF000000u;
            } else if (alpha) {
                out[x] = blend(out[x], pixel, alpha);
            }
        }
    }
}

int papaya__compose(struct papaya_context *ctx)
{
    const struct papaya_window *win;
    struct papaya_rect *d = &ctx->damage;
    int x;
    int y;

    if (d->x1 >= d->x2 || !papaya__platform_active(ctx)) {
        return 0;
    }
    for (y = d->y1; y < d->y2; y++) {
        uint32_t *out = ctx->shadow + (size_t)y * (size_t)ctx->display.width;

        for (x = d->x1; x < d->x2; x++) {
            out[x] = PAPAYA_BACKGROUND;
        }
    }
    for (win = ctx->windows; win; win = win->next) {
        if (win->visible && win->front >= 0) {
            draw_window(ctx, win);
        }
    }
    papaya__platform_present(ctx, d);
    memset(d, 0, sizeof(*d));
    return 0;
}
