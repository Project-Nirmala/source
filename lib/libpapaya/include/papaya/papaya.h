#ifndef PAPAYA_PAPAYA_H
#define PAPAYA_PAPAYA_H

#include <stdint.h>

typedef struct papaya_context *papaya_context_t;
typedef struct papaya_display *papaya_display_t;
typedef struct papaya_window *papaya_window_t;
typedef struct papaya_buffer *papaya_buffer_t;
typedef struct papaya_event *papaya_event_t;

enum {
    PAPAYA_APPLICATION_CONTEXT = 0
};

enum {
    PAPAYA_FORMAT_RGBX8888 = 1,
    PAPAYA_FORMAT_RGBA8888 = 2,
    PAPAYA_FORMAT_BGRX8888,
    PAPAYA_FORMAT_BGRA8888,
    PAPAYA_FORMAT_RGB565,
    PAPAYA_FORMAT_YUY2,
    PAPAYA_FORMAT_NV12
};

enum {
    PAPAYA_TRANSPARENCY_NONE = 0,
    PAPAYA_TRANSPARENCY_SOURCE_OVER = 1
};

enum {
    PAPAYA_PROPERTY_ALPHA = 1,
    PAPAYA_PROPERTY_BUFFER_COUNT,
    PAPAYA_PROPERTY_BUFFER_SIZE,
    PAPAYA_PROPERTY_BUTTONS,
    PAPAYA_PROPERTY_DISPLAY_COUNT,
    PAPAYA_PROPERTY_DISPLAYS,
    PAPAYA_PROPERTY_FLAGS,
    PAPAYA_PROPERTY_FORMAT,
    PAPAYA_PROPERTY_FRONT_BUFFER,
    PAPAYA_PROPERTY_ID_STRING,
    PAPAYA_PROPERTY_MODIFIERS,
    PAPAYA_PROPERTY_MOUSE_WHEEL,
    PAPAYA_PROPERTY_POINTER,
    PAPAYA_PROPERTY_POSITION,
    PAPAYA_PROPERTY_RENDER_BUFFERS,
    PAPAYA_PROPERTY_SCAN,
    PAPAYA_PROPERTY_SIZE,
    PAPAYA_PROPERTY_SOURCE_POSITION,
    PAPAYA_PROPERTY_SOURCE_SIZE,
    PAPAYA_PROPERTY_STRIDE,
    PAPAYA_PROPERTY_SYMBOL,
    PAPAYA_PROPERTY_TRANSPARENCY,
    PAPAYA_PROPERTY_TYPE,
    PAPAYA_PROPERTY_VISIBLE,
    PAPAYA_PROPERTY_WINDOW,
    PAPAYA_PROPERTY_ZORDER,
    PAPAYA_PROPERTY_USER_DATA,
    PAPAYA_PROPERTY_BACKGROUND,
    PAPAYA_PROPERTY_CURSOR,
    PAPAYA_PROPERTY_ROTATION,
    PAPAYA_PROPERTY_FLIP,
    PAPAYA_PROPERTY_MIRROR,
    PAPAYA_PROPERTY_CLIP_POSITION,
    PAPAYA_PROPERTY_CLIP_SIZE,
    PAPAYA_PROPERTY_EVENT_MASK,
    PAPAYA_PROPERTY_EVENT_FDS,
    PAPAYA_PROPERTY_TIMESTAMP,
    PAPAYA_PROPERTY_NAME,
    PAPAYA_PROPERTY_DISPLAY,
    PAPAYA_PROPERTY_TOUCH_ID,
    PAPAYA_PROPERTY_PRESSURE,
    PAPAYA_PROPERTY_DEVICE,
    PAPAYA_PROPERTY_AXES,
    PAPAYA_PROPERTY_PLANE_OFFSET
};

enum {
    PAPAYA_EVENT_NONE = 0,
    PAPAYA_EVENT_KEYBOARD,
    PAPAYA_EVENT_POINTER,
    PAPAYA_EVENT_CREATE,
    PAPAYA_EVENT_CLOSE,
    PAPAYA_EVENT_PROPERTY,
    PAPAYA_EVENT_POST,
    PAPAYA_EVENT_FOCUS,
    PAPAYA_EVENT_DISPLAY,
    PAPAYA_EVENT_USER,
    PAPAYA_EVENT_TOUCH_DOWN,
    PAPAYA_EVENT_TOUCH_MOVE,
    PAPAYA_EVENT_TOUCH_UP,
    PAPAYA_EVENT_GAMEPAD,
    PAPAYA_EVENT_DEVICE
};

enum {
    PAPAYA_FLAG_KEY_DOWN = 1,
    PAPAYA_FLAG_FOCUSED = 1,
    PAPAYA_FLAG_ACTIVE = 1,
    PAPAYA_FLAG_ATTACHED = 1
};

#define PAPAYA_EVENT_BIT(type) (1 << (type))
#define PAPAYA_AXIS_COUNT 6

enum {
    PAPAYA_WAIT_IDLE = 1,
    PAPAYA_POST_DEFER = 2
};

enum {
    PAPAYA_NOTIFY_POST = 1,
    PAPAYA_NOTIFY_CANCEL = 2
};

enum {
    PAPAYA_CURSOR_NONE = 0,
    PAPAYA_CURSOR_ARROW,
    PAPAYA_CURSOR_CROSS
};

enum {
    PAPAYA_QUALITY_NEAREST = 0,
    PAPAYA_QUALITY_BILINEAR = 1
};

enum {
    PAPAYA_MOD_SHIFT = 1,
    PAPAYA_MOD_CTRL = 2,
    PAPAYA_MOD_ALT = 4,
    PAPAYA_MOD_CAPSLOCK = 8
};

enum {
    PAPAYA_KEY_UP = 0x100,
    PAPAYA_KEY_DOWN,
    PAPAYA_KEY_LEFT,
    PAPAYA_KEY_RIGHT,
    PAPAYA_KEY_HOME,
    PAPAYA_KEY_END,
    PAPAYA_KEY_PAGE_UP,
    PAPAYA_KEY_PAGE_DOWN,
    PAPAYA_KEY_INSERT,
    PAPAYA_KEY_DELETE
};

enum {
    PAPAYA_BLIT_END = 0,
    PAPAYA_BLIT_COLOR,
    PAPAYA_BLIT_SOURCE_X,
    PAPAYA_BLIT_SOURCE_Y,
    PAPAYA_BLIT_SOURCE_WIDTH,
    PAPAYA_BLIT_SOURCE_HEIGHT,
    PAPAYA_BLIT_DESTINATION_X,
    PAPAYA_BLIT_DESTINATION_Y,
    PAPAYA_BLIT_DESTINATION_WIDTH,
    PAPAYA_BLIT_DESTINATION_HEIGHT,
    PAPAYA_BLIT_GLOBAL_ALPHA,
    PAPAYA_BLIT_TRANSPARENCY,
    PAPAYA_BLIT_QUALITY
};

int papaya_create_context(papaya_context_t *pctx, int flags);
int papaya_destroy_context(papaya_context_t ctx);
int papaya_flush_context(papaya_context_t ctx, int flags);
int papaya_get_context_property_iv(papaya_context_t ctx, int pname, int *param);
int papaya_get_context_property_pv(papaya_context_t ctx, int pname, void **param);

int papaya_get_display_property_iv(papaya_display_t disp, int pname, int *param);

int papaya_create_window(papaya_window_t *pwin, papaya_context_t ctx);
int papaya_destroy_window(papaya_window_t win);
int papaya_create_window_buffers(papaya_window_t win, int count);
int papaya_destroy_window_buffers(papaya_window_t win);
int papaya_post_window(papaya_window_t win, papaya_buffer_t buf, int count,
                       const int *dirty_rects, int flags);
int papaya_get_window_property_iv(papaya_window_t win, int pname, int *param);
int papaya_get_window_property_pv(papaya_window_t win, int pname, void **param);
int papaya_get_window_property_cv(papaya_window_t win, int pname, int len, char *param);
int papaya_set_window_property_iv(papaya_window_t win, int pname, const int *param);
int papaya_set_window_property_cv(papaya_window_t win, int pname, int len, const char *param);

int papaya_get_buffer_property_iv(papaya_buffer_t buf, int pname, int *param);
int papaya_get_buffer_property_pv(papaya_buffer_t buf, int pname, void **param);

int papaya_fill(papaya_context_t ctx, papaya_buffer_t dst, const int *attribs);
int papaya_blit(papaya_context_t ctx, papaya_buffer_t dst, papaya_buffer_t src,
                const int *attribs);

int papaya_create_event(papaya_event_t *pev);
int papaya_destroy_event(papaya_event_t ev);
int papaya_get_event(papaya_context_t ctx, papaya_event_t ev, int64_t timeout_ns);
int papaya_get_event_property_iv(papaya_event_t ev, int pname, int *param);
int papaya_get_event_property_pv(papaya_event_t ev, int pname, void **param);

int papaya_set_context_property_iv(papaya_context_t ctx, int pname, const int *param);
int papaya_set_context_property_pv(papaya_context_t ctx, int pname, void **param);
int papaya_set_context_property_cv(papaya_context_t ctx, int pname, int len, const char *param);
int papaya_get_context_property_cv(papaya_context_t ctx, int pname, int len, char *param);
int papaya_get_context_property_llv(papaya_context_t ctx, int pname, long long *param);
int papaya_set_display_property_iv(papaya_display_t disp, int pname, const int *param);
int papaya_set_window_property_pv(papaya_window_t win, int pname, void **param);
int papaya_get_window_property_llv(papaya_window_t win, int pname, long long *param);
int papaya_set_window_property_llv(papaya_window_t win, int pname, const long long *param);
int papaya_set_buffer_property_pv(papaya_buffer_t buf, int pname, void **param);
int papaya_get_buffer_property_llv(papaya_buffer_t buf, int pname, long long *param);
int papaya_set_event_property_iv(papaya_event_t ev, int pname, const int *param);
int papaya_set_event_property_pv(papaya_event_t ev, int pname, void **param);
int papaya_set_event_property_cv(papaya_event_t ev, int pname, int len, const char *param);
int papaya_get_event_property_cv(papaya_event_t ev, int pname, int len, char *param);
int papaya_get_event_property_llv(papaya_event_t ev, int pname, long long *param);
int papaya_set_event_property_llv(papaya_event_t ev, int pname, const long long *param);
int papaya_send_event(papaya_context_t ctx, papaya_event_t ev);
int papaya_inject_event(papaya_display_t disp, papaya_event_t ev);
int papaya_notify(papaya_context_t ctx, int flags, papaya_window_t win, papaya_event_t ev);

#endif
