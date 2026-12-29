#include <assert.h>
#include <stdio.h>
#include "../lib/libpapaya/src/internal.h"

#define WIDTH 64
#define HEIGHT 48

static uint32_t screen[WIDTH * HEIGHT];
static int64_t fake_time;

int papaya__platform_open(struct papaya_context *ctx)
{
    ctx->display.width = WIDTH;
    ctx->display.height = HEIGHT;
    return 0;
}

void papaya__platform_close(struct papaya_context *ctx)
{
    (void)ctx;
}

int papaya__platform_active(struct papaya_context *ctx)
{
    (void)ctx;
    return 1;
}

void papaya__platform_present(struct papaya_context *ctx, const struct papaya_rect *rect)
{
    int x;
    int y;

    for (y = rect->y1; y < rect->y2; y++) {
        for (x = rect->x1; x < rect->x2; x++) {
            screen[y * WIDTH + x] = ctx->shadow[y * WIDTH + x];
        }
    }
}

int papaya__platform_wait(struct papaya_context *ctx, int timeout_ms)
{
    (void)ctx;
    fake_time += (int64_t)timeout_ms * 1000000;
    return 0;
}

int64_t papaya__platform_time_ns(void)
{
    return fake_time;
}

int main(void)
{
    papaya_context_t ctx;
    papaya_window_t win;
    papaya_event_t ev;
    void *buffers[2];
    void *first;
    void *target;
    int size[2] = { 8, 8 };
    int position[2] = { -4, 2 };
    int red[] = {
        PAPAYA_BLIT_COLOR, (int)0xFFFF0000u,
        PAPAYA_BLIT_END
    };
    int bad[] = {
        PAPAYA_BLIT_DESTINATION_WIDTH, 9,
        PAPAYA_BLIT_END
    };
    int value;

    assert(papaya_create_context(&ctx, 0) == 0);
    assert(papaya_create_window(&win, ctx) == 0);
    assert(papaya_set_window_property_iv(win, PAPAYA_PROPERTY_SIZE, size) == 0);
    assert(papaya_set_window_property_iv(win, PAPAYA_PROPERTY_SOURCE_SIZE, size) == 0);
    assert(papaya_set_window_property_iv(win, PAPAYA_PROPERTY_BUFFER_SIZE, size) == 0);
    assert(papaya_set_window_property_iv(win, PAPAYA_PROPERTY_POSITION, position) == 0);
    assert(papaya_create_window_buffers(win, 2) == 0);
    assert(papaya_set_window_property_iv(win, PAPAYA_PROPERTY_BUFFER_SIZE, size) == -1);
    assert(errno == EBUSY);
    assert(papaya_get_window_property_pv(win, PAPAYA_PROPERTY_RENDER_BUFFERS, buffers) == 0);
    first = buffers[0];
    assert(papaya_fill(ctx, first, bad) == -1);
    assert(papaya_fill(ctx, first, red) == 0);
    assert(papaya_post_window(win, first, 0, NULL, 0) == 0);
    assert(screen[2 * WIDTH] == 0xFFFF0000u);
    assert(screen[2 * WIDTH + 4] == PAPAYA_BACKGROUND);
    assert(screen[0] == PAPAYA_BACKGROUND);
    assert(papaya_get_window_property_pv(win, PAPAYA_PROPERTY_RENDER_BUFFERS, buffers) == 0);
    assert(buffers[0] != first);
    target = buffers[0];
    assert(papaya_blit(ctx, target, first, NULL) == 0);

    assert(papaya_create_event(&ev) == 0);
    assert(papaya_get_event(ctx, ev, 0) == 0);
    assert(papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_TYPE, &value) == 0);
    assert(value == PAPAYA_EVENT_NONE);
    assert(papaya_get_event(ctx, ev, 250000000) == 0);
    assert(fake_time == 250000000);
    papaya__input_key(ctx, 0x2A);
    papaya__input_key(ctx, 0x1E);
    assert(papaya_get_event(ctx, ev, -1) == 0);
    assert(papaya_get_event(ctx, ev, -1) == 0);
    assert(papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_SYMBOL, &value) == 0);
    assert(value == 'A');
    papaya__input_pointer(ctx, 1, 3, 1, 0);
    assert(papaya_destroy_window(win) == 0);
    assert(papaya_get_event(ctx, ev, -1) == 0);
    assert(papaya_get_event_property_pv(ev, PAPAYA_PROPERTY_WINDOW, &target) == 0);
    assert(target == NULL);
    assert(papaya_flush_context(ctx, 0) == 0);
    assert(screen[2 * WIDTH] == PAPAYA_BACKGROUND);
    assert(papaya_destroy_event(ev) == 0);
    assert(papaya_destroy_context(ctx) == 0);
    puts("papaya_test: ok");
    return 0;
}
