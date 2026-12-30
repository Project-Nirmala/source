#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <papaya/papaya.h>

#define STEP 16

static int paint(papaya_context_t ctx, papaya_window_t win, uint32_t color, uint32_t accent)
{
    void *buffers[2];
    int fill[] = {
        PAPAYA_BLIT_COLOR, (int)color,
        PAPAYA_BLIT_END
    };
    int bar[] = {
        PAPAYA_BLIT_COLOR, (int)accent,
        PAPAYA_BLIT_DESTINATION_HEIGHT, 24,
        PAPAYA_BLIT_END
    };

    if (papaya_get_window_property_pv(win, PAPAYA_PROPERTY_RENDER_BUFFERS, buffers) < 0) {
        return -1;
    }
    if (papaya_fill(ctx, buffers[0], fill) < 0 || papaya_fill(ctx, buffers[0], bar) < 0) {
        return -1;
    }
    return papaya_post_window(win, buffers[0], 0, NULL, 0);
}

static papaya_window_t make_window(papaya_context_t ctx, int x, int y, int zorder, int alpha)
{
    papaya_window_t win;
    int position[2] = { x, y };
    int size[2] = { 320, 240 };
    int format = PAPAYA_FORMAT_RGBA8888;
    int transparency = PAPAYA_TRANSPARENCY_SOURCE_OVER;

    if (papaya_create_window(&win, ctx) < 0) {
        return NULL;
    }
    if (papaya_set_window_property_iv(win, PAPAYA_PROPERTY_POSITION, position) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_SIZE, size) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_SOURCE_SIZE, size) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_BUFFER_SIZE, size) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_FORMAT, &format) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_TRANSPARENCY, &transparency) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_ALPHA, &alpha) < 0 ||
        papaya_set_window_property_iv(win, PAPAYA_PROPERTY_ZORDER, &zorder) < 0 ||
        papaya_create_window_buffers(win, 2) < 0) {
        papaya_destroy_window(win);
        return NULL;
    }
    return win;
}

static int handle_key(papaya_context_t ctx, papaya_event_t ev, papaya_window_t win)
{
    int flags;
    int symbol;
    int position[2];

    papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_FLAGS, &flags);
    papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_SYMBOL, &symbol);
    if (!(flags & PAPAYA_FLAG_KEY_DOWN)) {
        return 0;
    }
    if (symbol == 27 || symbol == 'q') {
        return 1;
    }
    papaya_get_window_property_iv(win, PAPAYA_PROPERTY_POSITION, position);
    if (symbol == PAPAYA_KEY_LEFT) {
        position[0] -= STEP;
    } else if (symbol == PAPAYA_KEY_RIGHT) {
        position[0] += STEP;
    } else if (symbol == PAPAYA_KEY_UP) {
        position[1] -= STEP;
    } else if (symbol == PAPAYA_KEY_DOWN) {
        position[1] += STEP;
    } else {
        return 0;
    }
    papaya_set_window_property_iv(win, PAPAYA_PROPERTY_POSITION, position);
    papaya_flush_context(ctx, 0);
    return 0;
}

static void handle_pointer(papaya_context_t ctx, papaya_event_t ev)
{
    static papaya_window_t dragged;
    static int grab[2];
    void *target;
    int buttons;
    int position[2];

    papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_BUTTONS, &buttons);
    if (!(buttons & 1)) {
        dragged = NULL;
        return;
    }
    if (!dragged) {
        papaya_get_event_property_pv(ev, PAPAYA_PROPERTY_WINDOW, &target);
        dragged = target;
        if (dragged) {
            papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_SOURCE_POSITION, grab);
        }
        return;
    }
    papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_POSITION, position);
    position[0] -= grab[0];
    position[1] -= grab[1];
    papaya_set_window_property_iv(dragged, PAPAYA_PROPERTY_POSITION, position);
    papaya_flush_context(ctx, 0);
}

int main(int argc, char **argv)
{
    papaya_context_t ctx;
    papaya_window_t back;
    papaya_window_t front;
    papaya_event_t ev;
    int64_t timeout = -1;
    int done = 0;
    int status = 1;

    if (argc > 1) {
        timeout = (int64_t)atoi(argv[1]) * 1000000000;
    }
    if (papaya_create_context(&ctx, PAPAYA_APPLICATION_CONTEXT) < 0) {
        printf("papayademo: cannot create context: %s\n", strerror(errno));
        return 1;
    }
    {
        void *displays[1];
        int cursor = PAPAYA_CURSOR_ARROW;

        if (papaya_get_context_property_pv(ctx, PAPAYA_PROPERTY_DISPLAYS, displays) == 0) {
            papaya_set_display_property_iv(displays[0], PAPAYA_PROPERTY_CURSOR, &cursor);
        }
    }
    back = make_window(ctx, 80, 80, 0, 255);
    front = make_window(ctx, 240, 180, 1, 180);
    if (back && front && papaya_create_event(&ev) == 0) {
        if (paint(ctx, back, 0xFF2E7D32u, 0xFFFFB300u) == 0 &&
            paint(ctx, front, 0xFFEF6C00u, 0xFFFFFFFFu) == 0) {
            status = 0;
        }
        while (!status && !done) {
            int type;

            if (papaya_get_event(ctx, ev, timeout) < 0) {
                status = 1;
                break;
            }
            papaya_get_event_property_iv(ev, PAPAYA_PROPERTY_TYPE, &type);
            if (type == PAPAYA_EVENT_NONE) {
                done = 1;
            } else if (type == PAPAYA_EVENT_KEYBOARD) {
                done = handle_key(ctx, ev, front);
            } else if (type == PAPAYA_EVENT_POINTER) {
                handle_pointer(ctx, ev);
            }
        }
        papaya_destroy_event(ev);
    }
    if (status) {
        printf("papayademo: failed: %s\n", strerror(errno));
    }
    papaya_destroy_context(ctx);
    return status;
}
