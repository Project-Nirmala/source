#include <fbcon.h>
#include <limine.h>
#include <sys/errno.h>
#include <mm.h>
#include <kern.h>
#include <tty.h>

#define EARLY_SIZE 4096
#define FLUSH_TICKS 2

#define K_SEL     (1u << 16)
#define K_PTR     (1u << 17)
#define K_CUR     (1u << 18)
#define K_INVALID 0xFFFFFFFFu

static uint32_t *fb;
static uint64_t fb_pa, fb_len;
static uint32_t  stride;
static uint32_t  width, height;
static int       cw = FONT_WIDTH, ch = FONT_HEIGHT, scale = 1;
static int       cols, rows;
static uint8_t   rshift, gshift, bshift, rsize, gsize, bsize;
static bool      ready;

static char     early[EARLY_SIZE];
static size_t   early_len;

#define SEL_COLOR 15
#define PTR_COLOR 14

static uint32_t *shown;

static int      dirty_top, dirty_bot = -1;
static int      cur_row_shown;
static bool     timer_live;
static unsigned ticks_since_paint;

static struct {
    int  col, row;
    bool visible;
} ptr_ov;

static struct {
    int  start, end;
    bool active;
} sel_ov;

static const uint8_t palette[16][3] = {
    { 0, 0, 0 }, { 170, 0, 0 }, { 0, 170, 0 }, { 170, 85, 0 },
    { 0, 0, 170 }, { 170, 0, 170 }, { 0, 170, 170 }, { 170, 170, 170 },
    { 85, 85, 85 }, { 255, 85, 85 }, { 85, 255, 85 }, { 255, 255, 85 },
    { 85, 85, 255 }, { 255, 85, 255 }, { 85, 255, 255 }, { 255, 255, 255 },
};

struct vc {
    uint8_t  *cells, *attrs;
    int      cx, cy, saved_cx, saved_cy, smtop, smbot;
    bool     cursor_on, reverse, bold, private_csi, gfx;
    uint32_t fg_idx, bg_idx;
    int      esc_state, params[4], nparams;
    struct {
        uint8_t *cells, *attrs;
        int      cx, cy, top, bot;
        uint32_t fg, bg;
        bool     bold, reverse, on;
    } alt;
};

#define VC_INIT { .smbot = -1, .cursor_on = true, .fg_idx = 7 }

static struct vc vcs[NVT] = { VC_INIT, VC_INIT, VC_INIT, VC_INIT, VC_INIT, VC_INIT };
static struct vc *vc = &vcs[0], *vis = &vcs[0];

static uint32_t pack(uint32_t idx)
{
    const uint8_t *c = palette[idx & 15];

    return (uint32_t)(c[0] >> (8 - rsize)) << rshift |
           (uint32_t)(c[1] >> (8 - gsize)) << gshift |
           (uint32_t)(c[2] >> (8 - bsize)) << bshift;
}

static uint8_t cur_attr(void)
{
    uint32_t fg = vc->fg_idx, bg = vc->bg_idx;

    if (vc->bold && fg < 8)
        fg += 8;
    return (uint8_t)(vc->reverse ? bg | fg << 4 : fg | bg << 4);
}

static void damage(int top, int bot)
{
    if (vc != vis)
        return;
    if (dirty_bot < dirty_top) {
        dirty_top = top;
        dirty_bot = bot;
        return;
    }
    if (top < dirty_top)
        dirty_top = top;
    if (bot > dirty_bot)
        dirty_bot = bot;
}

static void invalidate(void)
{
    if (vc != vis)
        return;
    memset(shown, 0xFF, (size_t)cols * rows * sizeof(*shown));
    damage(0, rows - 1);
}

static void set_cells(size_t at, size_t n, uint8_t c)
{
    memset(vc->cells + at, c, n);
    memset(vc->attrs + at, cur_attr(), n);
}

static void fill_cells(int x0, int y0, int x1, int y1)
{
    int y;

    if (x0 >= x1 || y0 >= y1)
        return;
    for (y = y0; y < y1; y++)
        set_cells((size_t)y * cols + x0, (size_t)(x1 - x0), ' ');
    damage(y0, y1 - 1);
}

static void put_cell(int col, int row, char c)
{
    uint8_t u = (uint8_t)c >= 0x20 && (uint8_t)c < 0x7F ? (uint8_t)c : '?';

    set_cells((size_t)row * cols + col, 1, u);
    damage(row, row);
}

static void paint_cell(int col, int row, uint32_t key)
{
    const uint8_t *g = font8x16[(key & 0xFF) - 0x20];
    uint32_t fgc = pack(key >> 8), bgc = pack(key >> 12);
    uint32_t mask = 0, cmask = pack(15), line[FONT_WIDTH * 8];
    uint32_t y, x, sx, sy;

    if (key & K_SEL)
        mask ^= pack(SEL_COLOR);
    if (key & K_PTR)
        mask ^= pack(PTR_COLOR);
    for (y = 0; y < FONT_HEIGHT; y++) {
        uint8_t bits = g[y];

        for (x = 0; x < FONT_WIDTH; x++) {
            uint32_t v = ((bits & (0x80 >> x)) ? fgc : bgc) ^ mask;

            for (sx = 0; sx < (uint32_t)scale; sx++)
                line[x * scale + sx] = v;
        }
        for (sy = 0; sy < (uint32_t)scale; sy++) {
            uint32_t py = y * scale + sy;
            uint32_t *out = fb + (size_t)((uint32_t)row * ch + py) * stride + (uint32_t)col * cw;

            if ((key & K_CUR) && py >= (uint32_t)(ch - 2 * scale)) {
                for (x = 0; x < (uint32_t)cw; x++)
                    out[x] = line[x] ^ cmask;
            } else {
                memcpy(out, line, (size_t)cw * 4);
            }
        }
    }
}

void fbcon_sync(void)
{
    int col, row, curcol;

    if (!ready || vis->gfx)
        return;
    curcol = vc->cx < cols ? vc->cx : cols - 1;
    damage(cur_row_shown, cur_row_shown);
    damage(vc->cy, vc->cy);
    for (row = dirty_top; row <= dirty_bot; row++) {
        for (col = 0; col < cols; col++) {
            size_t i = (size_t)row * cols + col;
            uint32_t key = vc->cells[i] | (uint32_t)vc->attrs[i] << 8;

            if (sel_ov.active && (int)i >= sel_ov.start && (int)i <= sel_ov.end)
                key |= K_SEL;
            if (ptr_ov.visible && col == ptr_ov.col && row == ptr_ov.row)
                key |= K_PTR;
            if (vc->cursor_on && col == curcol && row == vc->cy)
                key |= K_CUR;
            if (shown[i] != key) {
                paint_cell(col, row, key);
                shown[i] = key;
            }
        }
    }
    cur_row_shown = vc->cy;
    dirty_top = 0;
    dirty_bot = -1;
    ticks_since_paint = 0;
    /*
     * fb is mapped Write-Combining: writes may sit in the WC buffer
     * instead of hitting memory right away. sfence drains it so what we
     * just drew is actually visible before this call returns.
     */
    cpu_sfence();
}

void fbcon_flush(void)
{
    if (!timer_live || ticks_since_paint >= FLUSH_TICKS)
        fbcon_sync();
}

void fbcon_tick(void)
{
    timer_live = true;
    if (ticks_since_paint < FLUSH_TICKS)
        ticks_since_paint++;
    if (dirty_bot >= dirty_top)
        fbcon_flush();
}

static int clamp_int(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int reg_bot(void)
{
    return vc->smbot < 0 || vc->smbot >= rows ? rows - 1 : vc->smbot;
}

static void scroll_region(int top, int bot)
{
    size_t from = (size_t)(top + 1) * cols, to = (size_t)top * cols;
    size_t n = (size_t)(bot - top) * cols;

    memmove(vc->cells + to, vc->cells + from, n);
    memmove(vc->attrs + to, vc->attrs + from, n);
    set_cells((size_t)bot * cols, (size_t)cols, ' ');
    damage(top, bot);
}

static void newline(void)
{
    if (vc->cy == reg_bot())
        scroll_region(vc->smtop, vc->cy);
    else if (vc->cy < rows - 1)
        vc->cy++;
}

static void clamp(void)
{
    if (vc->cx < 0)
        vc->cx = 0;
    if (vc->cx > cols)
        vc->cx = cols;
    if (vc->cy < 0)
        vc->cy = 0;
    if (vc->cy >= rows)
        vc->cy = rows - 1;
}

static int param(int i, int def)
{
    return i < vc->nparams && vc->params[i] > 0 ? vc->params[i] : def;
}

static void erase_display(int mode)
{
    if (mode == 0) {
        fill_cells(vc->cx < cols ? vc->cx : cols, vc->cy, cols, vc->cy + 1);
        fill_cells(0, vc->cy + 1, cols, rows);
    } else if (mode == 1) {
        fill_cells(0, 0, cols, vc->cy);
        fill_cells(0, vc->cy, (vc->cx < cols ? vc->cx : cols - 1) + 1, vc->cy + 1);
    } else {
        fill_cells(0, 0, cols, rows);
        invalidate();
    }
}

static void erase_line(int mode)
{
    if (mode == 0)
        fill_cells(vc->cx < cols ? vc->cx : cols, vc->cy, cols, vc->cy + 1);
    else if (mode == 1)
        fill_cells(0, vc->cy, (vc->cx < cols ? vc->cx : cols - 1) + 1, vc->cy + 1);
    else
        fill_cells(0, vc->cy, cols, vc->cy + 1);
}

static void sgr(void)
{
    int i;

    if (vc->nparams == 0) {
        vc->reverse = vc->bold = false;
        vc->fg_idx = 7;
        vc->bg_idx = 0;
        return;
    }
    for (i = 0; i < vc->nparams; i++) {
        int p = vc->params[i];

        if (p == 0) {
            vc->reverse = vc->bold = false;
            vc->fg_idx = 7;
            vc->bg_idx = 0;
        } else if (p == 1) {
            vc->bold = true;
        } else if (p == 22) {
            vc->bold = false;
        } else if (p == 7) {
            vc->reverse = true;
        } else if (p == 27) {
            vc->reverse = false;
        } else if (p >= 30 && p <= 37) {
            vc->fg_idx = (uint32_t)(p - 30);
        } else if (p == 39) {
            vc->fg_idx = 7;
        } else if (p >= 40 && p <= 47) {
            vc->bg_idx = (uint32_t)(p - 40);
        } else if (p == 49) {
            vc->bg_idx = 0;
        } else if (p >= 90 && p <= 97) {
            vc->fg_idx = (uint32_t)(p - 90 + 8);
        }
    }
}

static void alt_enter(void)
{
    if (vc->alt.on) {
        erase_display(2);
        vc->cx = vc->cy = 0;
        return;
    }
    if (!vc->alt.attrs)
        vc->alt.attrs = kzalloc((size_t)cols * rows);
    if (!vc->alt.cells)
        vc->alt.cells = kzalloc((size_t)cols * rows);
    if (!vc->alt.attrs || !vc->alt.cells) {
        erase_display(2);
        vc->cx = vc->cy = 0;
        return;
    }
    memcpy(vc->alt.attrs, vc->attrs, (size_t)cols * rows);
    memcpy(vc->alt.cells, vc->cells, (size_t)cols * rows);
    vc->alt.cx = vc->cx;
    vc->alt.cy = vc->cy;
    vc->alt.top = vc->smtop;
    vc->alt.bot = vc->smbot;
    vc->alt.fg = vc->fg_idx;
    vc->alt.bg = vc->bg_idx;
    vc->alt.bold = vc->bold;
    vc->alt.reverse = vc->reverse;
    vc->alt.on = true;
    vc->reverse = vc->bold = false;
    vc->fg_idx = 7;
    vc->bg_idx = 0;
    erase_display(2);
    vc->cx = vc->cy = 0;
    vc->smtop = 0;
    vc->smbot = -1;
}

static void alt_leave(void)
{
    if (!vc->alt.on)
        return;
    memcpy(vc->attrs, vc->alt.attrs, (size_t)cols * rows);
    memcpy(vc->cells, vc->alt.cells, (size_t)cols * rows);
    invalidate();
    vc->cx = vc->alt.cx;
    vc->cy = vc->alt.cy;
    vc->smtop = vc->alt.top;
    vc->smbot = vc->alt.bot;
    vc->fg_idx = vc->alt.fg;
    vc->bg_idx = vc->alt.bg;
    vc->bold = vc->alt.bold;
    vc->reverse = vc->alt.reverse;
    vc->alt.on = false;
}

static void csi(char final)
{
    int n = param(0, 1);

    if (vc->private_csi) {
        int mode = vc->nparams ? vc->params[0] : 0;

        if (final == 'h' || final == 'l') {
            if (mode == 25) {
                vc->cursor_on = final == 'h';
            } else if (mode == 1049 || mode == 1047 || mode == 47) {
                if (final == 'h')
                    alt_enter();
                else
                    alt_leave();
            }
        }
        return;
    }
    switch (final) {
    case 'H':
    case 'f':
        vc->cy = param(0, 1) - 1;
        vc->cx = param(1, 1) - 1;
        break;
    case 'A': vc->cy -= n; break;
    case 'B': vc->cy += n; break;
    case 'C': vc->cx += n; break;
    case 'D': vc->cx -= n; break;
    case 'G': vc->cx = n - 1; break;
    case 'd': vc->cy = n - 1; break;
    case 'J': erase_display(vc->nparams ? vc->params[0] : 0); break;
    case 'K': erase_line(vc->nparams ? vc->params[0] : 0); break;
    case 'm': sgr(); break;
    case 'r': {
        int t = param(0, 1) - 1, b = param(1, rows) - 1;

        if (t < 0 || b >= rows || t >= b) {
            t = 0;
            b = rows - 1;
        }
        vc->smtop = t;
        vc->smbot = b;
        vc->cx = 0;
        vc->cy = 0;
        break;
    }
    case 's': vc->saved_cx = vc->cx; vc->saved_cy = vc->cy; break;
    case 'u': vc->cx = vc->saved_cx; vc->cy = vc->saved_cy; break;
    default: break;
    }
    clamp();
}

static void feed(char c)
{
    if (vc->esc_state == 1) {
        if (c == '[') {
            vc->esc_state = 2;
            vc->nparams = 0;
            vc->params[0] = vc->params[1] = vc->params[2] = vc->params[3] = 0;
            vc->private_csi = false;
            return;
        }
        vc->esc_state = 0;
        if (c == '7') {
            vc->saved_cx = vc->cx;
            vc->saved_cy = vc->cy;
        } else if (c == '8') {
            vc->cx = vc->saved_cx;
            vc->cy = vc->saved_cy;
        }
        return;
    }
    if (vc->esc_state == 2) {
        if (c == '?') {
            vc->private_csi = true;
        } else if (c >= '0' && c <= '9') {
            if (vc->nparams == 0)
                vc->nparams = 1;
            if (vc->nparams <= 4)
                vc->params[vc->nparams - 1] = vc->params[vc->nparams - 1] * 10 + (c - '0');
        } else if (c == ';') {
            if (vc->nparams == 0)
                vc->nparams = 1;
            if (vc->nparams < 4)
                vc->nparams++;
        } else if (c >= 0x40 && c <= 0x7E) {
            vc->esc_state = 0;
            csi(c);
        } else if (c < 0x20 || c > 0x7E) {
            vc->esc_state = 0;
        }
        return;
    }
    switch (c) {
    case 0x1B:
        vc->esc_state = 1;
        break;
    case '\n':
        newline();
        break;
    case '\r':
        vc->cx = 0;
        break;
    case '\b':
        if (vc->cx > 0)
            vc->cx--;
        break;
    case '\t':
        vc->cx = (vc->cx + 8) & ~7;
        if (vc->cx >= cols)
            vc->cx = cols - 1;
        break;
    default:
        if ((uint8_t)c < 0x20 || (uint8_t)c == 0x7F)
            break;
        if (vc->cx >= cols) {
            vc->cx = 0;
            newline();
        }
        put_cell(vc->cx, vc->cy, c);
        vc->cx++;
        break;
    }
}

void fbcon_vt_putc(int n, char c)
{
    if (!ready) {
        if (!n && early_len < EARLY_SIZE)
            early[early_len++] = c;
        return;
    }
    vc = &vcs[n];
    if (vc == vis && sel_ov.active) {
        sel_ov.active = false;
        damage(0, rows - 1);
    }
    feed(c);
    vc = vis;
}

void fbcon_putc(char c)
{
    fbcon_vt_putc(0, c);
}

static bool vc_alloc(struct vc *set, int ncols, int nrows)
{
    int i;

    for (i = 0; i < NVT; i++) {
        set[i].cells = kzalloc((size_t)ncols * nrows);
        set[i].attrs = kzalloc((size_t)ncols * nrows);
        if (!set[i].cells || !set[i].attrs)
            break;
    }
    if (i != NVT) {
        while (i >= 0) {
            kfree(set[i].cells);
            kfree(set[i].attrs);
            i--;
        }
        return false;
    }
    return true;
}

static void vc_clear_all(void)
{
    int i;

    for (i = 0; i < NVT; i++) {
        vc = &vcs[i];
        vc->cx = vc->cy = vc->saved_cx = vc->saved_cy = 0;
        vc->smtop = 0;
        vc->smbot = -1;
        fill_cells(0, 0, cols, rows);
    }
    vc = vis;
}

void fbcon_vt_show(int n)
{
    struct vc *next;

    if (!ready) {
        return;
    }
    next = &vcs[n];
    if (next == vis) {
        return;
    }
    vis = next;
    vc = next;
    ptr_ov.visible = false;
    sel_ov.active = false;
    cur_row_shown = 0;
    if (vis->gfx)
        return;
    memset(fb, 0, fb_len);
    invalidate();
    fbcon_sync();
}

void fbcon_init(struct limine_framebuffer_response *resp)
{
    struct limine_framebuffer *f;
    uint64_t bytes, pa;
    size_t i, n;
    char saved[EARLY_SIZE];

    if (!resp || resp->framebuffer_count == 0)
        return;
    f = resp->framebuffers[0];
    if (f->bpp != 32 || f->width < FONT_WIDTH * 20 || f->height < FONT_HEIGHT * 5)
        return;
    bytes = f->pitch * f->height;
    pa = (uint64_t)(uintptr_t)f->address - hhdm_offset;
    fb = vmm_map_mmio_wc(pa, bytes);
    fb_pa = pa;
    fb_len = bytes;
    stride = (uint32_t)(f->pitch / 4);
    width = (uint32_t)f->width;
    height = (uint32_t)f->height;
    rsize = f->red_mask_size;
    rshift = f->red_mask_shift;
    gsize = f->green_mask_size;
    gshift = f->green_mask_shift;
    bsize = f->blue_mask_size;
    bshift = f->blue_mask_shift;
#if defined(CONFIG_FBCON_SCALE) && CONFIG_FBCON_SCALE > 0
    scale = CONFIG_FBCON_SCALE;
#else
    scale = (int)(width / (80 * FONT_WIDTH));
    if ((int)(height / (25 * FONT_HEIGHT)) < scale)
        scale = (int)(height / (25 * FONT_HEIGHT));
#endif
    if (scale < 1)
        scale = 1;
    if (scale > 8)
        scale = 8;
    cw = FONT_WIDTH * scale;
    ch = FONT_HEIGHT * scale;
    cols = (int)(width / cw);
    rows = (int)(height / ch);
    shown = kzalloc((size_t)cols * rows * sizeof(*shown));
    if (!shown || !vc_alloc(vcs, cols, rows)) {
        kfree(shown);
        return;
    }
    memset(fb, 0, bytes);
    vc_clear_all();
    invalidate();
    ready = true;

    n = early_len;
    memcpy(saved, early, n);
    early_len = 0;
    for (i = 0; i < n; i++)
        fbcon_putc(saved[i]);
    fbcon_sync();
}

int fbcon_cols(void)
{
    return ready ? cols : 0;
}

int fbcon_rows(void)
{
    return ready ? rows : 0;
}

void fbcon_pixel_info(unsigned *w, unsigned *h, unsigned *cellw, unsigned *cellh)
{
    *w = ready ? (unsigned)cols * (unsigned)cw : 0;
    *h = ready ? (unsigned)rows * (unsigned)ch : 0;
    *cellw = ready ? (unsigned)cw : 0;
    *cellh = ready ? (unsigned)ch : 0;
}

bool fbcon_text_ready(void)
{
    return ready && vis->cells;
}

bool fbcon_selection_active(void)
{
    return sel_ov.active;
}

size_t fbcon_text_copy(unsigned start, void *dst, size_t len)
{
    size_t total = (size_t)cols * rows;

    if (!vc->cells || start >= total)
        return 0;
    if (len > total - start)
        len = total - start;
    memcpy(dst, vc->cells + start, len);
    return len;
}

void fbcon_set_pointer(int col, int row, bool visible)
{
    if (vis->gfx || !fbcon_text_ready())
        return;
    damage(ptr_ov.row, ptr_ov.row);
    ptr_ov.col = clamp_int(col, 0, cols - 1);
    ptr_ov.row = clamp_int(row, 0, rows - 1);
    ptr_ov.visible = visible;
    damage(ptr_ov.row, ptr_ov.row);
    fbcon_sync();
}

void fbcon_set_selection(int start, int end)
{
    int last;

    if (vis->gfx || !fbcon_text_ready())
        return;
    last = cols * rows - 1;
    if (start < 0 || end < start || start > last) {
        sel_ov.active = false;
    } else {
        sel_ov.start = start;
        sel_ov.end = end > last ? last : end;
        sel_ov.active = true;
    }
    damage(0, rows - 1);
    fbcon_sync();
}

bool fbcon_fbinfo(struct fbcon_fbinfo *o)
{
    if (!ready)
        return false;
    o->pa = fb_pa;
    o->len = fb_len;
    o->kva = fb;
    o->width = width;
    o->height = height;
    o->pitch = stride * 4;
    o->rsize = (uint8_t)rsize;
    o->rshift = (uint8_t)rshift;
    o->gsize = (uint8_t)gsize;
    o->gshift = (uint8_t)gshift;
    o->bsize = (uint8_t)bsize;
    o->bshift = (uint8_t)bshift;
    return true;
}

void fbcon_vt_gfx(int n, bool on)
{
    struct vc *target = &vcs[n];

    if (!ready) {
        return;
    }
    if (target->gfx == on) {
        return;
    }
    target->gfx = on;
    if (on) {
        return;
    }
    if (target != vis) {
        return;
    }
    memset(fb, 0, fb_len);
    invalidate();
    fbcon_sync();
}

bool fbcon_vt_gfx_active(int n)
{
    return vcs[n].gfx;
}

int fbcon_set_mode(void *kva, uint64_t pa, uint32_t w, uint32_t h, uint32_t pitch)
{
    struct vc next[NVT];
    uint32_t *nshown;
    int i, s, ncols, nrows;

    if (!ready || vis->gfx)
        return -EBUSY;
    for (i = 0; i < NVT; i++)
        if (vcs[i].alt.on)
            return -EBUSY;
#if defined(CONFIG_FBCON_SCALE) && CONFIG_FBCON_SCALE > 0
    s = CONFIG_FBCON_SCALE;
#else
    s = (int)(w / (80 * FONT_WIDTH));
    if ((int)(h / (25 * FONT_HEIGHT)) < s)
        s = (int)(h / (25 * FONT_HEIGHT));
#endif
    s = clamp_int(s, 1, 8);
    ncols = (int)(w / (FONT_WIDTH * s));
    nrows = (int)(h / (FONT_HEIGHT * s));
    nshown = kzalloc((size_t)ncols * nrows * sizeof(*nshown));
    if (!nshown || !vc_alloc(next, ncols, nrows)) {
        kfree(nshown);
        return -ENOMEM;
    }
    ready = false;
    for (i = 0; i < NVT; i++) {
        kfree(vcs[i].cells);
        kfree(vcs[i].attrs);
        kfree(vcs[i].alt.cells);
        kfree(vcs[i].alt.attrs);
        vcs[i].alt.cells = vcs[i].alt.attrs = NULL;
        vcs[i].cells = next[i].cells;
        vcs[i].attrs = next[i].attrs;
    }
    kfree(shown);
    shown = nshown;
    fb = kva;
    fb_pa = pa;
    fb_len = (uint64_t)pitch * h;
    stride = pitch / 4;
    width = w;
    height = h;
    scale = s;
    cw = FONT_WIDTH * s;
    ch = FONT_HEIGHT * s;
    cols = ncols;
    rows = nrows;
    cur_row_shown = 0;
    ptr_ov.visible = sel_ov.active = false;
    dirty_top = 0;
    dirty_bot = -1;
    memset(fb, 0, fb_len);
    vc_clear_all();
    invalidate();
    ready = true;
    fbcon_sync();
    return 0;
}

bool fbcon_gfx_active(void)
{
    return vis->gfx;
}
