#include "internal.h"

static void insert_window(struct papaya_window *win)
{
    struct papaya_window **link = &win->ctx->windows;

    while (*link && (*link)->zorder <= win->zorder) {
        link = &(*link)->next;
    }
    win->next = *link;
    *link = win;
}

static void remove_window(struct papaya_window *win)
{
    struct papaya_window **link = &win->ctx->windows;

    while (*link && *link != win) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = win->next;
    }
}

static void free_buffers(struct papaya_window *win)
{
    int i;

    for (i = 0; i < win->buffer_count; i++) {
        free(win->buffers[i]->data);
        free(win->buffers[i]);
        win->buffers[i] = NULL;
    }
    win->buffer_count = 0;
    win->front = -1;
    win->render = 0;
}

int papaya_create_window(papaya_window_t *pwin, papaya_context_t ctx)
{
    struct papaya_window *win;

    if (!pwin || !ctx) {
        return papaya__fail(EINVAL);
    }
    win = calloc(1, sizeof(*win));
    if (!win) {
        return papaya__fail(ENOMEM);
    }
    win->ctx = ctx;
    win->size[0] = ctx->display.width;
    win->size[1] = ctx->display.height;
    win->source_size[0] = win->size[0];
    win->source_size[1] = win->size[1];
    win->buffer_size[0] = win->size[0];
    win->buffer_size[1] = win->size[1];
    win->format = PAPAYA_FORMAT_RGBX8888;
    win->alpha = 255;
    win->visible = 1;
    win->front = -1;
    win->clip_size[0] = PAPAYA_MAX_DIMENSION;
    win->clip_size[1] = PAPAYA_MAX_DIMENSION;
    insert_window(win);
    papaya__emit(ctx, PAPAYA_EVENT_CREATE, win, 0, 0);
    *pwin = win;
    return 0;
}

int papaya_destroy_window(papaya_window_t win)
{
    struct papaya_context *ctx;
    int i;

    if (!win) {
        return papaya__fail(EINVAL);
    }
    ctx = win->ctx;
    papaya__damage_window(win);
    remove_window(win);
    if (ctx->focus == win) {
        ctx->focus = NULL;
    }
    for (i = 0; i < ctx->queue_count; i++) {
        struct papaya_event *ev;

        ev = &ctx->queue[(ctx->queue_head + i) % PAPAYA_QUEUE_SIZE];
        if (ev->window == win) {
            ev->window = NULL;
        }
    }
    for (i = 0; i < PAPAYA_MAX_NOTIFY; i++) {
        if (ctx->notify[i].window == win) {
            ctx->notify[i].used = 0;
        }
    }
    papaya__emit(ctx, PAPAYA_EVENT_CLOSE, win, 0, 0);
    free_buffers(win);
    free(win);
    return 0;
}

int papaya_create_window_buffers(papaya_window_t win, int count)
{
    int i;

    if (!win || count < 1 || count > PAPAYA_MAX_BUFFERS) {
        return papaya__fail(EINVAL);
    }
    if (win->buffer_count) {
        return papaya__fail(EBUSY);
    }
    for (i = 0; i < count; i++) {
        struct papaya_buffer *buf;
        buf = calloc(1, sizeof(*buf));
        if (!buf) {
            free_buffers(win);
            return papaya__fail(ENOMEM);
        }
        buf->width = win->buffer_size[0];
        buf->height = win->buffer_size[1];
        buf->format = win->format;
        buf->stride = papaya__stride(buf->format, buf->width);
        buf->data = calloc(1, papaya__buffer_bytes(buf->format, buf->stride, buf->height));
        if (!buf->data) {
            free(buf);
            free_buffers(win);
            return papaya__fail(ENOMEM);
        }
        win->buffers[i] = buf;
        win->buffer_count++;
    }
    return 0;
}

int papaya_destroy_window_buffers(papaya_window_t win)
{
    if (!win) {
        return papaya__fail(EINVAL);
    }
    papaya__damage_window(win);
    free_buffers(win);
    return 0;
}

static void damage_dirty_rect(struct papaya_window *win, const int *r)
{
    int64_t x1 = (int64_t)r[0] - win->source_position[0];
    int64_t y1 = (int64_t)r[1] - win->source_position[1];
    int64_t x2 = x1 + r[2];
    int64_t y2 = y1 + r[3];

    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x2 > win->size[0]) {
        x2 = win->size[0];
    }
    if (y2 > win->size[1]) {
        y2 = win->size[1];
    }
    if (x1 >= x2 || y1 >= y2) {
        return;
    }
    papaya__damage(win->ctx, win->position[0] + (int)x1, win->position[1] + (int)y1,
                   (int)(x2 - x1), (int)(y2 - y1));
}

int papaya_post_window(papaya_window_t win, papaya_buffer_t buf, int count,
                       const int *dirty_rects, int flags)
{
    int index = -1;
    int scaled;
    int i;

    if (!win || !buf || count < 0 || (count && !dirty_rects) ||
        (flags & ~(PAPAYA_WAIT_IDLE | PAPAYA_POST_DEFER))) {
        return papaya__fail(EINVAL);
    }
    for (i = 0; i < win->buffer_count; i++) {
        if (win->buffers[i] == buf) {
            index = i;
        }
    }
    if (index < 0) {
        return papaya__fail(EINVAL);
    }
    scaled = win->size[0] != win->source_size[0] || win->size[1] != win->source_size[1];
    if (!count || scaled || win->front < 0 || win->rotation || win->flip || win->mirror) {
        papaya__damage_window(win);
    } else if (win->visible) {
        for (i = 0; i < count; i++) {
            damage_dirty_rect(win, &dirty_rects[i * 4]);
        }
    }
    win->front = index;
    win->render = (index + 1) % win->buffer_count;
    papaya__emit(win->ctx, PAPAYA_EVENT_POST, win, 0, 0);
    for (i = 0; i < PAPAYA_MAX_NOTIFY; i++) {
        struct papaya_notification *n = &win->ctx->notify[i];

        if (n->used && n->window == win) {
            n->used = 0;
            n->event.window = win;
            n->event.timestamp = 0;
            papaya__push(win->ctx, &n->event);
        }
    }
    return (flags & PAPAYA_POST_DEFER) ? 0 : papaya__compose(win->ctx);
}

static int *int_property(struct papaya_window *win, int pname, int *length)
{
    *length = 2;
    switch (pname) {
    case PAPAYA_PROPERTY_POSITION:
        return win->position;
    case PAPAYA_PROPERTY_SIZE:
        return win->size;
    case PAPAYA_PROPERTY_SOURCE_POSITION:
        return win->source_position;
    case PAPAYA_PROPERTY_SOURCE_SIZE:
        return win->source_size;
    case PAPAYA_PROPERTY_BUFFER_SIZE:
        return win->buffer_size;
    case PAPAYA_PROPERTY_CLIP_POSITION:
        return win->clip_position;
    case PAPAYA_PROPERTY_CLIP_SIZE:
        return win->clip_size;
    default:
        break;
    }
    *length = 1;
    switch (pname) {
    case PAPAYA_PROPERTY_FORMAT:
        return &win->format;
    case PAPAYA_PROPERTY_TRANSPARENCY:
        return &win->transparency;
    case PAPAYA_PROPERTY_ALPHA:
        return &win->alpha;
    case PAPAYA_PROPERTY_VISIBLE:
        return &win->visible;
    case PAPAYA_PROPERTY_ZORDER:
        return &win->zorder;
    case PAPAYA_PROPERTY_BUFFER_COUNT:
        return &win->buffer_count;
    case PAPAYA_PROPERTY_CURSOR:
        return &win->cursor;
    case PAPAYA_PROPERTY_ROTATION:
        return &win->rotation;
    case PAPAYA_PROPERTY_FLIP:
        return &win->flip;
    case PAPAYA_PROPERTY_MIRROR:
        return &win->mirror;
    default:
        return NULL;
    }
}

static int valid_value(int pname, const int *v)
{
    switch (pname) {
    case PAPAYA_PROPERTY_SIZE:
    case PAPAYA_PROPERTY_SOURCE_SIZE:
    case PAPAYA_PROPERTY_BUFFER_SIZE:
    case PAPAYA_PROPERTY_CLIP_SIZE:
        return v[0] > 0 && v[1] > 0 &&
               v[0] <= PAPAYA_MAX_DIMENSION && v[1] <= PAPAYA_MAX_DIMENSION;
    case PAPAYA_PROPERTY_POSITION:
    case PAPAYA_PROPERTY_SOURCE_POSITION:
    case PAPAYA_PROPERTY_CLIP_POSITION:
        return v[0] >= -PAPAYA_MAX_DIMENSION && v[1] >= -PAPAYA_MAX_DIMENSION &&
               v[0] <= PAPAYA_MAX_DIMENSION && v[1] <= PAPAYA_MAX_DIMENSION;
    case PAPAYA_PROPERTY_FORMAT:
        return v[0] >= PAPAYA_FORMAT_RGBX8888 && v[0] <= PAPAYA_FORMAT_NV12;
    case PAPAYA_PROPERTY_TRANSPARENCY:
        return v[0] == PAPAYA_TRANSPARENCY_NONE || v[0] == PAPAYA_TRANSPARENCY_SOURCE_OVER;
    case PAPAYA_PROPERTY_ALPHA:
        return v[0] >= 0 && v[0] <= 255;
    case PAPAYA_PROPERTY_CURSOR:
        return v[0] >= PAPAYA_CURSOR_NONE && v[0] <= PAPAYA_CURSOR_CROSS;
    case PAPAYA_PROPERTY_ROTATION:
        return v[0] == 0 || v[0] == 90 || v[0] == 180 || v[0] == 270;
    case PAPAYA_PROPERTY_FLIP:
    case PAPAYA_PROPERTY_MIRROR:
        return v[0] == 0 || v[0] == 1;
    default:
        return 1;
    }
}

int papaya_get_window_property_iv(papaya_window_t win, int pname, int *param)
{
    const int *field;
    int length;

    if (!win || !param) {
        return papaya__fail(EINVAL);
    }
    field = int_property(win, pname, &length);
    if (!field) {
        return papaya__fail(EINVAL);
    }
    memcpy(param, field, (size_t)length * sizeof(int));
    return 0;
}

int papaya_set_window_property_iv(papaya_window_t win, int pname, const int *param)
{
    int *field;
    int length;

    if (!win || !param || pname == PAPAYA_PROPERTY_BUFFER_COUNT) {
        return papaya__fail(EINVAL);
    }
    field = int_property(win, pname, &length);
    if (!field || !valid_value(pname, param)) {
        return papaya__fail(EINVAL);
    }
    if (win->buffer_count &&
        (pname == PAPAYA_PROPERTY_BUFFER_SIZE || pname == PAPAYA_PROPERTY_FORMAT)) {
        return papaya__fail(EBUSY);
    }
    papaya__damage_window(win);
    memcpy(field, param, (size_t)length * sizeof(int));
    if (pname == PAPAYA_PROPERTY_ZORDER) {
        remove_window(win);
        insert_window(win);
    }
    papaya__damage_window(win);
    papaya__emit(win->ctx, PAPAYA_EVENT_PROPERTY, win, pname, 0);
    return 0;
}

int papaya_get_window_property_pv(papaya_window_t win, int pname, void **param)
{
    int i;

    if (win && param && pname == PAPAYA_PROPERTY_USER_DATA) {
        param[0] = win->user;
        return 0;
    }
    if (!win || !param || !win->buffer_count) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_RENDER_BUFFERS) {
        for (i = 0; i < win->buffer_count; i++) {
            param[i] = win->buffers[(win->render + i) % win->buffer_count];
        }
        return 0;
    }
    if (pname == PAPAYA_PROPERTY_FRONT_BUFFER && win->front >= 0) {
        param[0] = win->buffers[win->front];
        return 0;
    }
    return papaya__fail(EINVAL);
}

int papaya_set_window_property_pv(papaya_window_t win, int pname, void **param)
{
    if (!win || !param || pname != PAPAYA_PROPERTY_USER_DATA) {
        return papaya__fail(EINVAL);
    }
    win->user = param[0];
    return 0;
}

int papaya_get_window_property_llv(papaya_window_t win, int pname, long long *param)
{
    int value[2];
    int length;
    int i;

    if (!win || !param || !int_property(win, pname, &length)) {
        return papaya__fail(EINVAL);
    }
    if (papaya_get_window_property_iv(win, pname, value) < 0) {
        return -1;
    }
    for (i = 0; i < length; i++) {
        param[i] = value[i];
    }
    return 0;
}

int papaya_set_window_property_llv(papaya_window_t win, int pname, const long long *param)
{
    int value[2] = { 0, 0 };
    int length;
    int i;

    if (!win || !param || !int_property(win, pname, &length)) {
        return papaya__fail(EINVAL);
    }
    for (i = 0; i < length; i++) {
        if (param[i] < INT32_MIN || param[i] > INT32_MAX) {
            return papaya__fail(EINVAL);
        }
        value[i] = (int)param[i];
    }
    return papaya_set_window_property_iv(win, pname, value);
}

int papaya_get_window_property_cv(papaya_window_t win, int pname, int len, char *param)
{
    if (!win || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__read_id(param, len, win->id);
}

int papaya_set_window_property_cv(papaya_window_t win, int pname, int len, const char *param)
{
    if (!win || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__copy_id(win->id, len, param);
}
