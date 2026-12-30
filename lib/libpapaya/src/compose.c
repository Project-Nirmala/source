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

static int clipped(const struct papaya_window *win, int wx, int wy)
{
    return wx < win->clip_position[0] || wy < win->clip_position[1] ||
           wx - win->clip_position[0] >= win->clip_size[0] ||
           wy - win->clip_position[1] >= win->clip_size[1];
}

struct papaya_window *papaya__window_at(struct papaya_context *ctx, int x, int y)
{
    struct papaya_window *win;
    struct papaya_window *hit = NULL;

    for (win = ctx->windows; win; win = win->next) {
        if (win->visible && win->front >= 0 &&
            x >= win->position[0] && y >= win->position[1] &&
            x - win->position[0] < win->size[0] &&
            y - win->position[1] < win->size[1] &&
            !clipped(win, x - win->position[0], y - win->position[1])) {
            hit = win;
        }
    }
    return hit;
}

static void orient(const struct papaya_window *win, int wx, int wy,
                   int *u, int *v, int *cw, int *ch)
{
    int w = win->size[0];
    int h = win->size[1];

    *cw = w;
    *ch = h;
    *u = wx;
    *v = wy;
    if (win->rotation == 90) {
        *u = wy;
        *v = w - 1 - wx;
        *cw = h;
        *ch = w;
    } else if (win->rotation == 180) {
        *u = w - 1 - wx;
        *v = h - 1 - wy;
    } else if (win->rotation == 270) {
        *u = h - 1 - wy;
        *v = wx;
        *cw = h;
        *ch = w;
    }
    if (win->mirror) {
        *u = *cw - 1 - *u;
    }
    if (win->flip) {
        *v = *ch - 1 - *v;
    }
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
        uint32_t *out = ctx->shadow + (size_t)y * (size_t)ctx->display.width;

        if (wy < 0 || wy >= win->size[1]) {
            continue;
        }
        for (x = d->x1; x < d->x2; x++) {
            int wx = x - win->position[0];
            int u, v, cw, ch;
            int64_t sx, sy;
            uint32_t pixel;
            unsigned alpha;

            if (wx < 0 || wx >= win->size[0] || clipped(win, wx, wy)) {
                continue;
            }
            orient(win, wx, wy, &u, &v, &cw, &ch);
            sx = win->source_position[0] + (int64_t)u * win->source_size[0] / cw;
            sy = win->source_position[1] + (int64_t)v * win->source_size[1] / ch;
            if (sx < 0 || sx >= buf->width || sy < 0 || sy >= buf->height) {
                continue;
            }
            pixel = papaya__load(buf, (int)sx, (int)sy);
            alpha = (unsigned)win->alpha;
            if (translucent && papaya__has_alpha(buf->format)) {
                alpha = alpha * (pixel >> 24) / 255;
            }
            if (!translucent || alpha == 255) {
                out[x] = pixel | 0xFF000000u;
            } else if (alpha) {
                out[x] = papaya__blend(out[x], pixel, alpha);
            }
        }
    }
}

static const char *const arrow[] = {
    "X",
    "XX",
    "X.X",
    "X..X",
    "X...X",
    "X....X",
    "X.....X",
    "X......X",
    "X.......X",
    "X........X",
    "X.....XXXXX",
    "X..X..X",
    "X.X X..X",
    "XX  X..X",
    "X    X..X",
    "     X..X",
    "      XX"
};

static uint32_t cursor_ink(int shape, int x, int y)
{
    if (shape == PAPAYA_CURSOR_ARROW) {
        int rows = (int)(sizeof(arrow) / sizeof(arrow[0]));

        if (x < 0 || y < 0 || y >= rows || x >= (int)strlen(arrow[y]) || arrow[y][x] == ' ') {
            return 0;
        }
        return arrow[y][x] == 'X' ? 0xFF000000u : 0xFFFFFFFFu;
    }
    if (x >= -1 && x <= 1 && y >= -8 && y <= 8) {
        return !x && y > -8 && y < 8 ? 0xFFFFFFFFu : 0xFF000000u;
    }
    if (y >= -1 && y <= 1 && x >= -8 && x <= 8) {
        return !y && x > -8 && x < 8 ? 0xFFFFFFFFu : 0xFF000000u;
    }
    return 0;
}

static void draw_cursor(struct papaya_context *ctx)
{
    const struct papaya_window *win;
    const struct papaya_rect *d = &ctx->damage;
    int shape = ctx->display.cursor;
    int i;
    int j;

    win = papaya__window_at(ctx, ctx->pointer[0], ctx->pointer[1]);
    if (win && win->cursor != PAPAYA_CURSOR_NONE) {
        shape = win->cursor;
    }
    if (shape == PAPAYA_CURSOR_NONE) {
        return;
    }
    for (j = -PAPAYA_CURSOR_SIZE; j < PAPAYA_CURSOR_SIZE; j++) {
        for (i = -PAPAYA_CURSOR_SIZE; i < PAPAYA_CURSOR_SIZE; i++) {
            int x = ctx->pointer[0] + i;
            int y = ctx->pointer[1] + j;
            uint32_t ink = cursor_ink(shape, i, j);

            if (ink && x >= d->x1 && x < d->x2 && y >= d->y1 && y < d->y2) {
                ctx->shadow[(size_t)y * (size_t)ctx->display.width + (size_t)x] = ink;
            }
        }
    }
}

static void damage_cursor(struct papaya_context *ctx, const int *at)
{
    papaya__damage(ctx, at[0] - PAPAYA_CURSOR_SIZE, at[1] - PAPAYA_CURSOR_SIZE,
                   PAPAYA_CURSOR_SIZE * 2, PAPAYA_CURSOR_SIZE * 2);
}

int papaya__compose(struct papaya_context *ctx)
{
    const struct papaya_window *win;
    struct papaya_rect *d = &ctx->damage;
    int x;
    int y;

    if (ctx->cursor_dirty) {
        damage_cursor(ctx, ctx->cursor_drawn);
        damage_cursor(ctx, ctx->pointer);
    }
    if (d->x1 >= d->x2 || !papaya__platform_active(ctx)) {
        return 0;
    }
    for (y = d->y1; y < d->y2; y++) {
        uint32_t *out = ctx->shadow + (size_t)y * (size_t)ctx->display.width;

        for (x = d->x1; x < d->x2; x++) {
            out[x] = ctx->display.background;
        }
    }
    for (win = ctx->windows; win; win = win->next) {
        if (win->visible && win->front >= 0) {
            draw_window(ctx, win);
        }
    }
    draw_cursor(ctx);
    ctx->cursor_dirty = 0;
    ctx->cursor_drawn[0] = ctx->pointer[0];
    ctx->cursor_drawn[1] = ctx->pointer[1];
    papaya__platform_present(ctx, d);
    memset(d, 0, sizeof(*d));
    return 0;
}
