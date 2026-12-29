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
    default:
        return papaya__fail(EINVAL);
    }
}

int papaya_get_event_property_pv(papaya_event_t ev, int pname, void **param)
{
    if (!ev || !param || pname != PAPAYA_PROPERTY_WINDOW) {
        return papaya__fail(EINVAL);
    }
    *param = ev->window;
    return 0;
}
