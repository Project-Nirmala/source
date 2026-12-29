#ifndef PAPAYA_INTERNAL_H
#define PAPAYA_INTERNAL_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <papaya/papaya.h>

#define PAPAYA_MAX_BUFFERS 4
#define PAPAYA_MAX_DIMENSION 8192
#define PAPAYA_QUEUE_SIZE 64
#define PAPAYA_ID_SIZE 64
#define PAPAYA_BACKGROUND 0xFF202028u

struct papaya_rect {
    int x1;
    int y1;
    int x2;
    int y2;
};

struct papaya_buffer {
    int width;
    int height;
    int stride;
    int format;
    uint32_t *pixels;
};

struct papaya_display {
    int width;
    int height;
};

struct papaya_window {
    struct papaya_context *ctx;
    struct papaya_window *next;
    int position[2];
    int size[2];
    int source_position[2];
    int source_size[2];
    int buffer_size[2];
    int format;
    int transparency;
    int alpha;
    int visible;
    int zorder;
    char id[PAPAYA_ID_SIZE];
    int buffer_count;
    int front;
    int render;
    struct papaya_buffer *buffers[PAPAYA_MAX_BUFFERS];
};

struct papaya_event {
    int type;
    int flags;
    int scan;
    int symbol;
    int modifiers;
    int buttons;
    int wheel;
    int position[2];
    int source_position[2];
    struct papaya_window *window;
};

struct papaya_context {
    struct papaya_display display;
    struct papaya_window *windows;
    struct papaya_window *focus;
    uint32_t *shadow;
    struct papaya_rect damage;
    struct papaya_event queue[PAPAYA_QUEUE_SIZE];
    int queue_head;
    int queue_count;
    int pointer[2];
    int buttons;
    int modifiers;
    int extended;
    int was_active;
    void *platform;
};

int papaya__platform_open(struct papaya_context *ctx);
void papaya__platform_close(struct papaya_context *ctx);
int papaya__platform_active(struct papaya_context *ctx);
void papaya__platform_present(struct papaya_context *ctx, const struct papaya_rect *rect);
int papaya__platform_wait(struct papaya_context *ctx, int timeout_ms);
int64_t papaya__platform_time_ns(void);

int papaya__fail(int code);
void papaya__damage(struct papaya_context *ctx, int x, int y, int width, int height);
void papaya__damage_all(struct papaya_context *ctx);
void papaya__damage_window(struct papaya_window *win);
int papaya__compose(struct papaya_context *ctx);
struct papaya_window *papaya__window_at(struct papaya_context *ctx, int x, int y);
void papaya__input_key(struct papaya_context *ctx, uint8_t byte);
void papaya__input_pointer(struct papaya_context *ctx, int x, int y, int buttons, int wheel);

#endif
