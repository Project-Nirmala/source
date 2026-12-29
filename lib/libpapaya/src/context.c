#include "internal.h"

int papaya__fail(int code)
{
    errno = code;
    return -1;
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
    if (!ctx || flags) {
        return papaya__fail(EINVAL);
    }
    return papaya__compose(ctx);
}

int papaya_get_context_property_iv(papaya_context_t ctx, int pname, int *param)
{
    if (!ctx || !param || pname != PAPAYA_PROPERTY_DISPLAY_COUNT) {
        return papaya__fail(EINVAL);
    }
    *param = 1;
    return 0;
}

int papaya_get_context_property_pv(papaya_context_t ctx, int pname, void **param)
{
    if (!ctx || !param || pname != PAPAYA_PROPERTY_DISPLAYS) {
        return papaya__fail(EINVAL);
    }
    param[0] = &ctx->display;
    return 0;
}

int papaya_get_display_property_iv(papaya_display_t disp, int pname, int *param)
{
    if (!disp || !param) {
        return papaya__fail(EINVAL);
    }
    switch (pname) {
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
