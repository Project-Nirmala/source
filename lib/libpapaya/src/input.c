#include "internal.h"

#define SCAN_COUNT 58

static const char plain_map[SCAN_COUNT + 1] =
    "\0\033" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";

static const char shift_map[SCAN_COUNT + 1] =
    "\0\033" "!@#$%^&*()_+\b\tQWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";

void papaya__push(struct papaya_context *ctx, const struct papaya_event *ev)
{
    struct papaya_event *slot;

    if (ctx->queue_count == PAPAYA_QUEUE_SIZE) {
        ctx->queue_head = (ctx->queue_head + 1) % PAPAYA_QUEUE_SIZE;
        ctx->queue_count--;
    }
    slot = &ctx->queue[(ctx->queue_head + ctx->queue_count) % PAPAYA_QUEUE_SIZE];
    *slot = *ev;
    if (!slot->timestamp) {
        slot->timestamp = papaya__platform_time_ns();
    }
    ctx->queue_count++;
}

void papaya__emit(struct papaya_context *ctx, int type, struct papaya_window *win,
                  int property, int flags)
{
    struct papaya_event ev = { 0 };

    if (!(ctx->event_mask & PAPAYA_EVENT_BIT(type))) {
        return;
    }
    ev.type = type;
    ev.property = property;
    ev.flags = flags;
    ev.display = &ctx->display;
    if (win) {
        memcpy(ev.id, win->id, sizeof(ev.id));
        if (type != PAPAYA_EVENT_CLOSE) {
            ev.window = win;
        }
    }
    papaya__push(ctx, &ev);
}

static int extended_symbol(int code)
{
    switch (code) {
    case 0x48:
        return PAPAYA_KEY_UP;
    case 0x50:
        return PAPAYA_KEY_DOWN;
    case 0x4B:
        return PAPAYA_KEY_LEFT;
    case 0x4D:
        return PAPAYA_KEY_RIGHT;
    case 0x47:
        return PAPAYA_KEY_HOME;
    case 0x4F:
        return PAPAYA_KEY_END;
    case 0x49:
        return PAPAYA_KEY_PAGE_UP;
    case 0x51:
        return PAPAYA_KEY_PAGE_DOWN;
    case 0x52:
        return PAPAYA_KEY_INSERT;
    case 0x53:
        return PAPAYA_KEY_DELETE;
    case 0x1C:
        return '\r';
    case 0x35:
        return '/';
    default:
        return 0;
    }
}

static int modifier_bit(int code)
{
    switch (code) {
    case 0x2A:
    case 0x36:
        return PAPAYA_MOD_SHIFT;
    case 0x1D:
        return PAPAYA_MOD_CTRL;
    case 0x38:
        return PAPAYA_MOD_ALT;
    default:
        return 0;
    }
}

static int key_symbol(int code, int modifiers)
{
    int shifted = (modifiers & PAPAYA_MOD_SHIFT) != 0;
    int symbol;

    if (code >= SCAN_COUNT) {
        return 0;
    }
    symbol = (unsigned char)plain_map[code];
    if (symbol >= 'a' && symbol <= 'z' && (modifiers & PAPAYA_MOD_CAPSLOCK)) {
        shifted = !shifted;
    }
    if (shifted) {
        symbol = (unsigned char)shift_map[code];
    }
    return symbol;
}

static struct papaya_window *focused_window(struct papaya_context *ctx)
{
    struct papaya_window *win;
    struct papaya_window *top = NULL;

    if (ctx->focus && ctx->focus->visible) {
        return ctx->focus;
    }
    for (win = ctx->windows; win; win = win->next) {
        if (win->visible) {
            top = win;
        }
    }
    return top;
}

void papaya__input_key(struct papaya_context *ctx, uint8_t byte)
{
    struct papaya_event ev = { 0 };
    int code = byte & 0x7F;
    int down = (byte & 0x80) == 0;
    int extended;
    int bit;

    if (byte == 0xE0) {
        ctx->extended = 1;
        return;
    }
    extended = ctx->extended;
    ctx->extended = 0;
    if (extended && (code == 0x2A || code == 0x36)) {
        return;
    }
    bit = modifier_bit(code);
    if (bit && down) {
        ctx->modifiers |= bit;
    } else if (bit) {
        ctx->modifiers &= ~bit;
    }
    if (code == 0x3A && down) {
        ctx->modifiers ^= PAPAYA_MOD_CAPSLOCK;
    }
    ev.type = PAPAYA_EVENT_KEYBOARD;
    ev.scan = code;
    if (extended) {
        ev.scan |= 0xE000;
        ev.symbol = extended_symbol(code);
    } else {
        ev.symbol = key_symbol(code, ctx->modifiers);
    }
    if (down) {
        ev.flags = PAPAYA_FLAG_KEY_DOWN;
    }
    ev.modifiers = ctx->modifiers;
    ev.window = focused_window(ctx);
    papaya__push(ctx, &ev);
}

void papaya__input_pointer(struct papaya_context *ctx, int x, int y, int buttons, int wheel)
{
    struct papaya_event ev = { 0 };
    struct papaya_window *win;

    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    if (x >= ctx->display.width) {
        x = ctx->display.width - 1;
    }
    if (y >= ctx->display.height) {
        y = ctx->display.height - 1;
    }
    win = papaya__window_at(ctx, x, y);
    if (buttons && !ctx->buttons) {
        if (ctx->focus != win) {
            if (ctx->focus) {
                papaya__emit(ctx, PAPAYA_EVENT_FOCUS, ctx->focus, 0, 0);
            }
            if (win) {
                papaya__emit(ctx, PAPAYA_EVENT_FOCUS, win, 0, PAPAYA_FLAG_FOCUSED);
            }
        }
        ctx->focus = win;
    } else if (buttons && ctx->focus) {
        win = ctx->focus;
    }
    ctx->pointer[0] = x;
    ctx->pointer[1] = y;
    ctx->buttons = buttons;
    ctx->cursor_dirty = 1;
    ev.type = PAPAYA_EVENT_POINTER;
    ev.position[0] = x;
    ev.position[1] = y;
    ev.buttons = buttons;
    ev.wheel = wheel;
    ev.modifiers = ctx->modifiers;
    ev.window = win;
    if (win) {
        ev.source_position[0] = x - win->position[0];
        ev.source_position[1] = y - win->position[1];
    }
    papaya__push(ctx, &ev);
}
