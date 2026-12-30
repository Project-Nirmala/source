#include "internal.h"

int papaya__is_yuv(int format)
{
    return format == PAPAYA_FORMAT_YUY2 || format == PAPAYA_FORMAT_NV12;
}

int papaya__has_alpha(int format)
{
    return format == PAPAYA_FORMAT_RGBA8888 || format == PAPAYA_FORMAT_BGRA8888;
}

int papaya__stride(int format, int width)
{
    switch (format) {
    case PAPAYA_FORMAT_RGB565:
        return (width * 2 + 3) & ~3;
    case PAPAYA_FORMAT_YUY2:
        return ((width + 1) / 2) * 4;
    case PAPAYA_FORMAT_NV12:
        return (width + 3) & ~3;
    default:
        return width * 4;
    }
}

size_t papaya__buffer_bytes(int format, int stride, int height)
{
    size_t rows = (size_t)height;

    if (format == PAPAYA_FORMAT_NV12) {
        rows += (size_t)(height + 1) / 2;
    }
    return (size_t)stride * rows;
}

static unsigned clamp(int v)
{
    return v < 0 ? 0u : v > 255 ? 255u : (unsigned)v;
}

static uint32_t from_yuv(int y, int u, int v)
{
    int c = 298 * (y - 16) + 128;
    int d = u - 128;
    int e = v - 128;

    return 0xFF000000u |
           clamp((c + 409 * e) / 256) << 16 |
           clamp((c - 100 * d - 208 * e) / 256) << 8 |
           clamp((c + 516 * d) / 256);
}

static uint32_t swap_red_blue(uint32_t p)
{
    return (p & 0xFF00FF00u) | ((p >> 16) & 0xFF) | ((p & 0xFF) << 16);
}

uint32_t papaya__load(const struct papaya_buffer *buf, int x, int y)
{
    const uint8_t *row = buf->data + (size_t)y * (size_t)buf->stride;
    const uint8_t *p;
    uint32_t pixel;
    unsigned r, g, b;

    switch (buf->format) {
    case PAPAYA_FORMAT_RGB565:
        pixel = ((const uint16_t *)row)[x];
        r = pixel >> 11;
        g = (pixel >> 5) & 0x3F;
        b = pixel & 0x1F;
        return 0xFF000000u | (r << 3 | r >> 2) << 16 |
               (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
    case PAPAYA_FORMAT_YUY2:
        p = row + (x / 2) * 4;
        return from_yuv(p[(x & 1) * 2], p[1], p[3]);
    case PAPAYA_FORMAT_NV12:
        p = buf->data + (size_t)buf->stride * (size_t)(buf->height + y / 2) + (x / 2) * 2;
        return from_yuv(row[x], p[0], p[1]);
    case PAPAYA_FORMAT_BGRX8888:
    case PAPAYA_FORMAT_BGRA8888:
        return swap_red_blue(((const uint32_t *)row)[x]);
    default:
        return ((const uint32_t *)row)[x];
    }
}

void papaya__store(struct papaya_buffer *buf, int x, int y, uint32_t argb)
{
    uint8_t *row = buf->data + (size_t)y * (size_t)buf->stride;

    switch (buf->format) {
    case PAPAYA_FORMAT_RGB565:
        ((uint16_t *)row)[x] = (uint16_t)(((argb >> 8) & 0xF800) |
                                          ((argb >> 5) & 0x07E0) |
                                          ((argb >> 3) & 0x001F));
        break;
    case PAPAYA_FORMAT_BGRX8888:
    case PAPAYA_FORMAT_BGRA8888:
        ((uint32_t *)row)[x] = swap_red_blue(argb);
        break;
    default:
        ((uint32_t *)row)[x] = argb;
        break;
    }
}

uint32_t papaya__blend(uint32_t dst, uint32_t src, unsigned alpha)
{
    uint32_t out = 0xFF000000u;
    int shift;

    for (shift = 0; shift < 24; shift += 8) {
        unsigned s = (src >> shift) & 0xFF;
        unsigned d = (dst >> shift) & 0xFF;
        unsigned c = (s * alpha + d * (255 - alpha) + 127) / 255;

        out |= (uint32_t)c << shift;
    }
    return out;
}
