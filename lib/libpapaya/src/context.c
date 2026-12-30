#include "internal.h"

int papaya__fail(int code)
{
    errno = code;
    return -1;
}

int papaya__copy_id(char *dst, int len, const char *src)
{
    if (!src || len < 0 || len >= PAPAYA_ID_SIZE) {
        return papaya__fail(EINVAL);
    }
    memcpy(dst, src, (size_t)len);
    dst[len] = '\0';
    return 0;
}

int papaya__read_id(char *dst, int len, const char *src)
{
    size_t used;

    if (!dst || len <= 0) {
        return papaya__fail(EINVAL);
    }
    used = strlen(src);
    if (used >= (size_t)len) {
        used = (size_t)len - 1;
    }
    memcpy(dst, src, used);
    dst[used] = '\0';
    return 0;
}

int papaya_create_context(papaya_context_t *pctx, int flags)
{
    struct papaya_context *ctx;
    size_t pixels;

    if (!pctx || flags != PAPAYA_APPLICATION_CONTEXT) {
        return papaya__fail(EINVAL);
    }
    ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        return papaya__fail(ENOMEM);
    }
    if (papaya__platform_open(ctx) < 0) {
        free(ctx);
        return -1;
    }
    pixels = (size_t)ctx->display.width * (size_t)ctx->display.height;
    ctx->shadow = calloc(pixels, sizeof(uint32_t));
    if (!ctx->shadow) {
        papaya__platform_close(ctx);
        free(ctx);
        return papaya__fail(ENOMEM);
    }
    ctx->pointer[0] = ctx->display.width / 2;
    ctx->pointer[1] = ctx->display.height / 2;
    ctx->was_active = 1;
    ctx->display.ctx = ctx;
    ctx->display.background = PAPAYA_BACKGROUND;
    papaya__damage_all(ctx);
    *pctx = ctx;
    return 0;
}

int papaya_destroy_context(papaya_context_t ctx)
{
    if (!ctx) {
        return papaya__fail(EINVAL);
    }
    while (ctx->windows) {
        papaya_destroy_window(ctx->windows);
    }
    papaya__platform_close(ctx);
    free(ctx->shadow);
    free(ctx);
    return 0;
}

int papaya_flush_context(papaya_context_t ctx, int flags)
{
    if (!ctx || (flags & ~PAPAYA_WAIT_IDLE)) {
        return papaya__fail(EINVAL);
    }
    return papaya__compose(ctx);
}

int papaya_get_context_property_iv(papaya_context_t ctx, int pname, int *param)
{
    if (!ctx || !param) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_DISPLAY_COUNT) {
        *param = 1;
    } else if (pname == PAPAYA_PROPERTY_EVENT_MASK) {
        *param = ctx->event_mask;
    } else if (pname == PAPAYA_PROPERTY_EVENT_FDS) {
        papaya__platform_fds(ctx, param);
    } else {
        return papaya__fail(EINVAL);
    }
    return 0;
}

int papaya_set_context_property_iv(papaya_context_t ctx, int pname, const int *param)
{
    if (!ctx || !param || pname != PAPAYA_PROPERTY_EVENT_MASK) {
        return papaya__fail(EINVAL);
    }
    ctx->event_mask = *param;
    return 0;
}

int papaya_get_context_property_llv(papaya_context_t ctx, int pname, long long *param)
{
    int value;

    if (!param || pname == PAPAYA_PROPERTY_EVENT_FDS) {
        return papaya__fail(EINVAL);
    }
    if (papaya_get_context_property_iv(ctx, pname, &value) < 0) {
        return -1;
    }
    *param = value;
    return 0;
}

int papaya_get_context_property_pv(papaya_context_t ctx, int pname, void **param)
{
    if (!ctx || !param) {
        return papaya__fail(EINVAL);
    }
    if (pname == PAPAYA_PROPERTY_DISPLAYS) {
        param[0] = &ctx->display;
    } else if (pname == PAPAYA_PROPERTY_USER_DATA) {
        param[0] = ctx->user;
    } else {
        return papaya__fail(EINVAL);
    }
    return 0;
}

int papaya_set_context_property_pv(papaya_context_t ctx, int pname, void **param)
{
    if (!ctx || !param || pname != PAPAYA_PROPERTY_USER_DATA) {
        return papaya__fail(EINVAL);
    }
    ctx->user = param[0];
    return 0;
}

int papaya_get_context_property_cv(papaya_context_t ctx, int pname, int len, char *param)
{
    if (!ctx || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__read_id(param, len, ctx->id);
}

int papaya_set_context_property_cv(papaya_context_t ctx, int pname, int len, const char *param)
{
    if (!ctx || pname != PAPAYA_PROPERTY_ID_STRING) {
        return papaya__fail(EINVAL);
    }
    return papaya__copy_id(ctx->id, len, param);
}

int papaya_set_display_property_iv(papaya_display_t disp, int pname, const int *param)
{
    if (disp && param && pname == PAPAYA_PROPERTY_CURSOR &&
        *param >= PAPAYA_CURSOR_NONE && *param <= PAPAYA_CURSOR_CROSS) {
        disp->cursor = *param;
        disp->ctx->cursor_dirty = 1;
        return 0;
    }
    if (!disp || !param || pname != PAPAYA_PROPERTY_BACKGROUND) {
        return papaya__fail(EINVAL);
    }
    disp->background = (uint32_t)*param | 0xFF000000u;
    papaya__damage_all(disp->ctx);
    return 0;
}

int papaya_get_display_property_iv(papaya_display_t disp, int pname, int *param)
{
    if (!disp || !param) {
        return papaya__fail(EINVAL);
    }
    switch (pname) {
    case PAPAYA_PROPERTY_CURSOR:
        param[0] = disp->cursor;
        return 0;
    case PAPAYA_PROPERTY_BACKGROUND:
        param[0] = (int)disp->background;
        return 0;
    case PAPAYA_PROPERTY_SIZE:
        param[0] = disp->width;
        param[1] = disp->height;
        return 0;
    case PAPAYA_PROPERTY_FORMAT:
        param[0] = PAPAYA_FORMAT_RGBX8888;
        return 0;
    default:
        return papaya__fail(EINVAL);
    }
}
