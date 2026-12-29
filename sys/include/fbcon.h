#ifndef _NIRMALA_FBCON_H
#define _NIRMALA_FBCON_H

#include <types.h>
#include <vfs.h>

#define FONT_GLYPHS 95
#define FONT_WIDTH  8
#define FONT_HEIGHT 16

extern const uint8_t font8x16[FONT_GLYPHS][FONT_HEIGHT];

struct limine_framebuffer_response;

void fbcon_init(struct limine_framebuffer_response *resp);
void fbcon_putc(char c);
void fbcon_flush(void);
void fbcon_sync(void);
void fbcon_tick(void);
int fbcon_cols(void);
int fbcon_rows(void);
bool fbcon_text_ready(void);
bool fbcon_selection_active(void);
size_t fbcon_text_copy(unsigned start, void *dst, size_t len);
void fbcon_set_pointer(int col, int row, bool visible);
void fbcon_pixel_info(unsigned *w, unsigned *h, unsigned *cellw, unsigned *cellh);
void fbcon_set_selection(int start, int end);

struct fbcon_fbinfo {
    uint64_t pa, len;
    void    *kva;
    uint32_t width, height, pitch;
    uint8_t  rsize, rshift, gsize, gshift, bsize, bshift;
};

bool fbcon_fbinfo(struct fbcon_fbinfo *o);
void fbcon_vt_putc(int n, char c);
void fbcon_vt_show(int n);
void fbcon_vt_gfx(int n, bool on);
bool fbcon_vt_gfx_active(int n);
bool fbcon_gfx_active(void);
int  fbcon_set_mode(void *kva, uint64_t pa, uint32_t w, uint32_t h, uint32_t pitch);

extern struct vnode fbtext_vnode;
extern struct vnode fbdev_vnode;

#endif
