#include "internal.h"

#define VT_POLL_MS 100

int papaya_create_event(papaya_event_t *pev)
{
    struct papaya_event *ev;

    if (!pev) {
        return papaya__fail(EINVAL);
    }
    ev = calloc(1, sizeof(*ev));
    if (!ev) {
        return papaya__fail(ENOMEM);
    }
    *pev = ev;
    return 0;
}

int papaya_destroy_event(papaya_event_t ev)
{
    if (!ev) {
        return papaya__fail(EINVAL);
    }
    free(ev);
    return 0;
}

static void refresh_after_switch(struct papaya_context *ctx)
{
    int active = papaya__platform_active(ctx);

    if (active && !ctx->was_active) {
        ctx->modifiers &= PAPAYA_MOD_CAPSLOCK;
        ctx->extended = 0;
        ctx->buttons = 0;
        papaya__damage_all(ctx);
        papaya__compose(ctx);
    }
    if (active != ctx->was_active) {
        papaya__emit(ctx, PAPAYA_EVENT_DISPLAY, NULL, 0, active ? PAPAYA_FLAG_ACTIVE : 0);
    }
    ctx->was_active = active;
}

int papaya_get_event(papaya_context_t ctx, papaya_event_t ev, int64_t timeout_ns)
{
    int64_t deadline = 0;
    int polled = 0;

    if (!ctx || !ev) {
        return papaya__fail(EINVAL);
    }
    if (timeout_ns > 0) {
        int64_t now = papaya__platform_time_ns();

        deadline = INT64_MAX;
        if (timeout_ns < INT64_MAX - now) {
            deadline = now + timeout_ns;
        }
    }
    for (;;) {
        int wait_ms = VT_POLL_MS;

        refresh_after_switch(ctx);
        if (ctx->cursor_dirty) {
            papaya__compose(ctx);
        }
        if (ctx->queue_count) {
            break;
        }
        if (timeout_ns == 0) {
            if (polled) {
                break;
            }
            wait_ms = 0;
            polled = 1;
        } else if (timeout_ns > 0) {
            int64_t left = deadline - papaya__platform_time_ns();

            if (left <= 0) {
                break;
            }
            if (left < (int64_t)VT_POLL_MS * 1000000) {
                wait_ms = (int)((left + 999999) / 1000000);
            }
        }
        if (papaya__platform_wait(ctx, wait_ms) < 0) {
            return -1;
        }
    }
    memset(ev, 0, sizeof(*ev));
    if (ctx->queue_count) {
        *ev = ctx->queue[ctx->queue_head];
        ctx->queue_head = (ctx->queue_head + 1) % PAPAYA_QUEUE_SIZE;
        ctx->queue_count--;
    }
    return 0;
}

int papaya_get_event_property_iv(papaya_event_t ev, int pname, int *param)
{
    if (!ev || !param) {
        return papaya__fail(EINVAL);
    }
    switch (pname) {
    case PAPAYA_PROPERTY_TYPE:
        param[0] = ev->type;
        return 0;
    case PAPAYA_PROPERTY_FLAGS:
        param[0] = ev->flags;
        return 0;
    case PAPAYA_PROPERTY_SCAN:
        param[0] = ev->scan;
        return 0;
    case PAPAYA_PROPERTY_SYMBOL:
        param[0] = ev->symbol;
        return 0;
    case PAPAYA_PROPERTY_MODIFIERS:
        param[0] = ev->modifiers;
        return 0;
    case PAPAYA_PROPERTY_BUTTONS:
        param[0] = ev->buttons;
        return 0;
    case PAPAYA_PROPERTY_MOUSE_WHEEL:
        param[0] = ev->wheel;
        return 0;
    case PAPAYA_PROPERTY_POSITION:
        param[0] = ev->position[0];
        param[1] = ev->position[1];
        return 0;
    case PAPAYA_PROPERTY_SOURCE_POSITION:
        param[0] = ev->source_position[0];
        param[1] = ev->source_position[1];
        return 0;
    case PAPAYA_PROPERTY_NAME:
        param[0] = ev->property;
        return 0;
    case PAPAYA_PROPERTY_TOUCH_ID:
        param[0] = ev->touch_id;
        return 0;
    case PAPAYA_PROPERTY_PRESSURE:
        param[0] = ev->pressure;
        return 0;
    case PAPAYA_PROPERTY_DEVICE:
        param[0] = ev->device;
        return 0;
    case PAPAYA_PROPERTY_AXES:
        memcpy(param, ev->axes, sizeof(ev->axes));
        return 0;
    default:
        return papaya__fail(EINVAL);
    }
}

int papaya_get_event_property_pv(papaya_event_t ev, int pname, void **param)
{
    if (!ev || !param) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_WINDOW) {
        *param = ev->window;
    } else if (pname == PAPAYA_PROPERTY_DISPLAY) {
        *param = ev->display;
    } else if (pname == PAPAYA_PROPERTY_USER_DATA) {
        *param = ev->user;
    } else {
        return papaya__fail(EINVAL);
    }
    return 0;
}

int papaya_set_event_property_pv(papaya_event_t ev, int pname, void **param)
{
    if (!ev || !param) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_WINDOW) {
        ev->window = *param;
    } else if (pname == PAPAYA_PROPERTY_USER_DATA) {
        ev->user = *param;
    } else {
        return papaya__fail(EINVAL);
    }
    return 0;
}

static int *event_field(struct papaya_event *ev, int pname, int *length)
{
    *length = 1;
    switch (pname) {
    case PAPAYA_PROPERTY_TYPE:
        return &ev->type;
    case PAPAYA_PROPERTY_FLAGS:
        return &ev->flags;
    case PAPAYA_PROPERTY_SCAN:
        return &ev->scan;
    case PAPAYA_PROPERTY_SYMBOL:
        return &ev->symbol;
    case PAPAYA_PROPERTY_MODIFIERS:
        return &ev->modifiers;
    case PAPAYA_PROPERTY_BUTTONS:
        return &ev->buttons;
    case PAPAYA_PROPERTY_MOUSE_WHEEL:
        return &ev->wheel;
    case PAPAYA_PROPERTY_TOUCH_ID:
        return &ev->touch_id;
    case PAPAYA_PROPERTY_PRESSURE:
        return &ev->pressure;
    case PAPAYA_PROPERTY_DEVICE:
        return &ev->device;
    case PAPAYA_PROPERTY_POSITION:
        *length = 2;
        return ev->position;
    case PAPAYA_PROPERTY_AXES:
        *length = PAPAYA_AXIS_COUNT;
        return ev->axes;
    default:
        return NULL;
    }
}

int papaya_set_event_property_iv(papaya_event_t ev, int pname, const int *param)
{
    int *field;
    int length;

    if (!ev || !param) {
        return papaya__fail(EINVAL);
    }
    field = event_field(ev, pname, &length);
    if (!field) {
        return papaya__fail(EINVAL);
    }
    memcpy(field, param, (size_t)length * sizeof(int));
    return 0;
}

int papaya_get_event_property_cv(papaya_event_t ev, int pname, int len, char *param)
{
    if (!ev || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__read_id(param, len, ev->id);
}

int papaya_set_event_property_cv(papaya_event_t ev, int pname, int len, const char *param)
{
    if (!ev || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__copy_id(ev->id, len, param);
}

int papaya_get_event_property_llv(papaya_event_t ev, int pname, long long *param)
{
    if (!ev || !param || pname != PAPAYA_PROPERTY_TIMESTAMP) {
        return papaya__fail(EINVAL);
    }
    *param = ev->timestamp;
    return 0;
}

int papaya_set_event_property_llv(papaya_event_t ev, int pname, const long long *param)
{
    if (!ev || !param || pname != PAPAYA_PROPERTY_TIMESTAMP) {
        return papaya__fail(EINVAL);
    }
    ev->timestamp = *param;
    return 0;
}

static int owns(const struct papaya_context *ctx, const struct papaya_window *target)
{
    const struct papaya_window *win;

    if (!target) {
        return 1;
    }
    for (win = ctx->windows; win; win = win->next) {
        if (win == target) {
            return 1;
        }
    }
    return 0;
}

int papaya_send_event(papaya_context_t ctx, papaya_event_t ev)
{
    if (!ctx || !ev || ev->type == PAPAYA_EVENT_NONE || !owns(ctx, ev->window)) {
        return papaya__fail(EINVAL);
    }
    papaya__push(ctx, ev);
    return 0;
}

int papaya_inject_event(papaya_display_t disp, papaya_event_t ev)
{
    struct papaya_context *ctx;
    struct papaya_event copy;

    if (!disp || !ev) {
        return papaya__fail(EINVAL);
    }
    ctx = disp->ctx;
    copy = *ev;
    copy.timestamp = 0;
    copy.display = disp;
    switch (ev->type) {
    case PAPAYA_EVENT_POINTER:
        papaya__input_pointer(ctx, ev->position[0], ev->position[1],
                              ev->buttons, ev->wheel);
        return 0;
    case PAPAYA_EVENT_KEYBOARD:
        copy.window = ctx->focus && ctx->focus->visible ? ctx->focus : NULL;
        if (!copy.window) {
            struct papaya_window *win;

            for (win = ctx->windows; win; win = win->next) {
                if (win->visible) {
                    copy.window = win;
                }
            }
        }
        break;
    case PAPAYA_EVENT_TOUCH_DOWN:
    case PAPAYA_EVENT_TOUCH_MOVE:
    case PAPAYA_EVENT_TOUCH_UP:
        copy.window = papaya__window_at(ctx, ev->position[0], ev->position[1]);
        if (copy.window) {
            copy.source_position[0] = ev->position[0] - copy.window->position[0];
            copy.source_position[1] = ev->position[1] - copy.window->position[1];
        }
        break;
    case PAPAYA_EVENT_GAMEPAD:
    case PAPAYA_EVENT_DEVICE:
        break;
    default:
        return papaya__fail(EINVAL);
    }
    papaya__push(ctx, &copy);
    return 0;
}

int papaya_notify(papaya_context_t ctx, int flags, papaya_window_t win, papaya_event_t ev)
{
    int i;

    if (!ctx || !win || !owns(ctx, win)) {
        return papaya__fail(EINVAL);
    }
    if (flags == PAPAYA_NOTIFY_CANCEL) {
        for (i = 0; i < PAPAYA_MAX_NOTIFY; i++) {
            if (ctx->notify[i].window == win) {
                ctx->notify[i].used = 0;
            }
        }
        return 0;
    }
    if (flags != PAPAYA_NOTIFY_POST || !ev || ev->type == PAPAYA_EVENT_NONE) {
        return papaya__fail(EINVAL);
    }
    for (i = 0; i < PAPAYA_MAX_NOTIFY; i++) {
        if (!ctx->notify[i].used) {
            ctx->notify[i].used = 1;
            ctx->notify[i].window = win;
            ctx->notify[i].event = *ev;
            return 0;
        }
    }
    return papaya__fail(ENOSPC);
}
