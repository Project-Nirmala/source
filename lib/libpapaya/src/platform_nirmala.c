#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/kbd.h>
#include <sys/mouse.h>
#include <sys/vt.h>
#include "internal.h"

#define FB_GET_VAR 0x4600
#define FB_GET_FIX 0x4602
#define INPUT_BATCH 32

struct fb_field {
    uint32_t offset;
    uint32_t length;
    uint32_t msb_right;
};

struct fb_var {
    uint32_t xres;
    uint32_t yres;
    uint32_t virtual_size[2];
    uint32_t offset[2];
    uint32_t bpp;
    uint32_t grayscale;
    struct fb_field red;
    struct fb_field green;
    struct fb_field blue;
    struct fb_field transp;
    uint32_t rest[20];
};

struct fb_fix {
    char id[16];
    unsigned long smem_start;
    uint32_t smem_len;
    uint32_t type;
    uint32_t type_aux;
    uint32_t visual;
    uint16_t steps[3];
    uint32_t line_length;
    unsigned long mmio_start;
    uint32_t mmio_len;
    uint32_t accel;
    uint16_t tail[3];
};

struct platform {
    int fb;
    int kbd;
    int mouse;
    int tty;
    int home_vt;
    uint8_t *map;
    size_t map_length;
    uint32_t pitch;
    int shift[3];
};

static int active_vt(int tty)
{
    struct vt_stat state;

    if (tty < 0 || ioctl(tty, VT_GETSTATE, &state) < 0) {
        return 0;
    }
    return state.v_active;
}

static void open_input(struct platform *p)
{
    int on = 1;

    p->kbd = open("/dev/kbd", O_RDONLY);
    if (p->kbd >= 0 && ioctl(p->kbd, NIR_KBDRAW, &on) < 0) {
        close(p->kbd);
        p->kbd = -1;
    }
    p->mouse = open("/dev/mouse", O_RDONLY);
}

int papaya__platform_open(struct papaya_context *ctx)
{
    struct platform *p;
    struct fb_var var;
    struct fb_fix fix;

    p = calloc(1, sizeof(*p));
    if (!p) {
        return papaya__fail(ENOMEM);
    }
    p->fb = open("/dev/fb0", O_RDWR);
    if (p->fb < 0) {
        free(p);
        return -1;
    }
    if (ioctl(p->fb, FB_GET_VAR, &var) < 0 || ioctl(p->fb, FB_GET_FIX, &fix) < 0 ||
        var.bpp != 32 || !var.xres || !var.yres ||
        var.xres > PAPAYA_MAX_DIMENSION || var.yres > PAPAYA_MAX_DIMENSION) {
        close(p->fb);
        free(p);
        return papaya__fail(ENODEV);
    }
    p->map_length = fix.smem_len;
    p->pitch = fix.line_length;
    p->shift[0] = (int)var.red.offset;
    p->shift[1] = (int)var.green.offset;
    p->shift[2] = (int)var.blue.offset;
    p->map = mmap(NULL, p->map_length, PROT_READ | PROT_WRITE, MAP_SHARED, p->fb, 0);
    if (p->map == MAP_FAILED) {
        close(p->fb);
        free(p);
        return -1;
    }
    p->tty = open("/dev/tty", O_RDWR);
    p->home_vt = active_vt(p->tty);
    open_input(p);
    ctx->display.width = (int)var.xres;
    ctx->display.height = (int)var.yres;
    ctx->platform = p;
    return 0;
}

void papaya__platform_close(struct papaya_context *ctx)
{
    struct platform *p = ctx->platform;

    if (p->kbd >= 0) {
        close(p->kbd);
    }
    if (p->mouse >= 0) {
        close(p->mouse);
    }
    if (p->tty >= 0) {
        close(p->tty);
    }
    munmap(p->map, p->map_length);
    close(p->fb);
    free(p);
    ctx->platform = NULL;
}

int papaya__platform_active(struct papaya_context *ctx)
{
    struct platform *p = ctx->platform;

    return !p->home_vt || active_vt(p->tty) == p->home_vt;
}

void papaya__platform_present(struct papaya_context *ctx, const struct papaya_rect *rect)
{
    struct platform *p = ctx->platform;
    int x;
    int y;

    for (y = rect->y1; y < rect->y2; y++) {
        const uint32_t *in = ctx->shadow + (size_t)y * (size_t)ctx->display.width;
        uint32_t *out = (uint32_t *)(p->map + (size_t)y * p->pitch);

        for (x = rect->x1; x < rect->x2; x++) {
            uint32_t pixel = in[x];

            out[x] = ((pixel >> 16) & 0xFF) << p->shift[0] |
                     ((pixel >> 8) & 0xFF) << p->shift[1] |
                     (pixel & 0xFF) << p->shift[2];
        }
    }
}

static void read_keyboard(struct papaya_context *ctx, int fd)
{
    uint8_t bytes[INPUT_BATCH];
    long n;
    long i;

    n = read(fd, bytes, sizeof(bytes));
    for (i = 0; i < n; i++) {
        papaya__input_key(ctx, bytes[i]);
    }
}

static void read_mouse(struct papaya_context *ctx, int fd)
{
    struct mouse_event events[INPUT_BATCH];
    struct mouse_abs absolute;
    long n;
    long i;

    n = read(fd, events, sizeof(events));
    if (!papaya__platform_active(ctx)) {
        return;
    }
    for (i = 0; i < n / (long)sizeof(events[0]); i++) {
        int x = ctx->pointer[0] + events[i].dx;
        int y = ctx->pointer[1] + events[i].dy;

        if (ioctl(fd, NIR_MOUSEABS, &absolute) == 0 && absolute.valid) {
            x = (int)((uint64_t)absolute.x * (unsigned)ctx->display.width / MOUSE_ABS_MAX);
            y = (int)((uint64_t)absolute.y * (unsigned)ctx->display.height / MOUSE_ABS_MAX);
        }
        papaya__input_pointer(ctx, x, y, events[i].buttons, events[i].dz);
    }
}

int papaya__platform_wait(struct papaya_context *ctx, int timeout_ms)
{
    struct platform *p = ctx->platform;
    struct pollfd fds[2];

    fds[0].fd = p->kbd;
    fds[0].events = POLLIN;
    fds[0].revents = 0;
    fds[1].fd = p->mouse;
    fds[1].events = POLLIN;
    fds[1].revents = 0;
    if (poll(fds, 2, timeout_ms) < 0) {
        return -1;
    }
    if (fds[0].revents & POLLIN) {
        read_keyboard(ctx, p->kbd);
    }
    if (fds[1].revents & POLLIN) {
        read_mouse(ctx, p->mouse);
    }
    return 0;
}

void papaya__platform_fds(struct papaya_context *ctx, int *fds)
{
    struct platform *p = ctx->platform;

    fds[0] = p->kbd;
    fds[1] = p->mouse;
}

int64_t papaya__platform_time_ns(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}
