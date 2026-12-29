pkgname=cwm
pkgver=7.4
pkgrel=1
pkgdesc="OpenBSD calm window manager using X core fonts"
depends="devel yacc xorgproto libx11 libxcb libxau libxdmcp st xorg-server"
source="https://github.com/leahneukirchen/cwm/archive/refs/tags/v7.4.tar.gz"
sha256="b4f275143c8c716d7df1cfbb230f888c72aa861708e144d1749858f1cc6fcac0"

build() {
    cd "$srcdir/cwm-7.4"
    mkdir -p compat/X11/Xft compat/X11/extensions
    cat > compat/X11/Xft/Xft.h <<'EOT'
#ifndef CWM_COMPAT_XFT_H
#define CWM_COMPAT_XFT_H

#include <stdlib.h>
#include <X11/Xlib.h>

typedef unsigned char FcChar8;

typedef struct {
    unsigned short red, green, blue, alpha;
} XRenderColor;

typedef struct {
    unsigned long pixel;
    XRenderColor color;
} XftColor;

typedef struct {
    int ascent, descent, height;
    XFontStruct *core;
} XftFont;

typedef struct {
    int xOff;
} XGlyphInfo;

typedef struct {
    Display *dpy;
    Drawable drawable;
    GC gc;
} XftDraw;

static inline XftFont *XftFontOpenName(Display *dpy, int screen, const char *name)
{
    XftFont *font = malloc(sizeof(*font));
    XFontStruct *core = XLoadQueryFont(dpy, name);

    (void)screen;
    if (!core)
        core = XLoadQueryFont(dpy, "fixed");
    if (!font || !core) {
        free(font);
        return 0;
    }
    font->core = core;
    font->ascent = core->ascent;
    font->descent = core->descent;
    font->height = core->ascent + core->descent;
    return font;
}

#define XftFontOpenXlfd XftFontOpenName

static inline void XftFontClose(Display *dpy, XftFont *font)
{
    XFreeFont(dpy, font->core);
    free(font);
}

static inline int XftColorAllocValue(Display *dpy, Visual *visual, Colormap cmap,
                                     const XRenderColor *in, XftColor *out)
{
    XColor c;

    (void)visual;
    c.red = in->red;
    c.green = in->green;
    c.blue = in->blue;
    c.flags = DoRed | DoGreen | DoBlue;
    if (!XAllocColor(dpy, cmap, &c))
        return 0;
    out->pixel = c.pixel;
    out->color = *in;
    return 1;
}

static inline int XftColorAllocName(Display *dpy, Visual *visual, Colormap cmap,
                                    const char *name, XftColor *out)
{
    XColor c;
    XRenderColor in;

    if (!XParseColor(dpy, cmap, name, &c))
        return 0;
    in.red = c.red;
    in.green = c.green;
    in.blue = c.blue;
    in.alpha = 0xffff;
    return XftColorAllocValue(dpy, visual, cmap, &in, out);
}

static inline void XftColorFree(Display *dpy, Visual *visual, Colormap cmap, XftColor *color)
{
    (void)visual;
    XFreeColors(dpy, cmap, &color->pixel, 1, 0);
}

static inline XftDraw *XftDrawCreate(Display *dpy, Drawable drawable, Visual *visual, Colormap cmap)
{
    XftDraw *draw = malloc(sizeof(*draw));

    (void)visual;
    (void)cmap;
    if (!draw)
        return 0;
    draw->dpy = dpy;
    draw->drawable = drawable;
    draw->gc = XCreateGC(dpy, drawable, 0, 0);
    return draw;
}

static inline void XftDrawDestroy(XftDraw *draw)
{
    XFreeGC(draw->dpy, draw->gc);
    free(draw);
}

static inline void XftDrawRect(XftDraw *draw, const XftColor *color, int x, int y,
                               unsigned int w, unsigned int h)
{
    XSetForeground(draw->dpy, draw->gc, color->pixel);
    XFillRectangle(draw->dpy, draw->drawable, draw->gc, x, y, w, h);
}

static inline void XftDrawStringUtf8(XftDraw *draw, const XftColor *color, XftFont *font,
                                     int x, int y, const FcChar8 *text, int len)
{
    XSetForeground(draw->dpy, draw->gc, color->pixel);
    XSetFont(draw->dpy, draw->gc, font->core->fid);
    XDrawString(draw->dpy, draw->drawable, draw->gc, x, y, (const char *)text, len);
}

static inline void XftTextExtentsUtf8(Display *dpy, XftFont *font, const FcChar8 *text,
                                      int len, XGlyphInfo *extents)
{
    (void)dpy;
    extents->xOff = XTextWidth(font->core, (const char *)text, len);
}

#endif
EOT
    cat > compat/X11/extensions/Xrandr.h <<'EOT'
#ifndef CWM_COMPAT_XRANDR_H
#define CWM_COMPAT_XRANDR_H

#include <X11/Xlib.h>

#define RRScreenChangeNotify 0
#define RRScreenChangeNotifyMask 0

typedef unsigned long RRCrtc;

typedef struct {
    int ncrtc;
    RRCrtc *crtcs;
} XRRScreenResources;

typedef struct {
    int x, y;
    unsigned int width, height;
    int mode;
    int noutput;
} XRRCrtcInfo;

typedef struct {
    Window root;
    int width, height;
} XRRScreenChangeNotifyEvent;

static inline int XRRQueryExtension(Display *dpy, int *event_base, int *error_base)
{
    (void)dpy;
    *event_base = 0;
    *error_base = 0;
    return 0;
}

static inline void XRRSelectInput(Display *dpy, Window window, int mask)
{
    (void)dpy;
    (void)window;
    (void)mask;
}

static inline XRRScreenResources *XRRGetScreenResources(Display *dpy, Window window)
{
    (void)dpy;
    (void)window;
    return 0;
}

static inline XRRCrtcInfo *XRRGetCrtcInfo(Display *dpy, XRRScreenResources *sr, RRCrtc crtc)
{
    (void)dpy;
    (void)sr;
    (void)crtc;
    return 0;
}

static inline void XRRFreeCrtcInfo(XRRCrtcInfo *ci)
{
    (void)ci;
}

static inline void XRRFreeScreenResources(XRRScreenResources *sr)
{
    (void)sr;
}

static inline int XRRUpdateConfiguration(XEvent *event)
{
    (void)event;
    return 0;
}

#endif
EOT
    sed 's/"xterm"/"st"/g' conf.c > conf.c.new
    mv conf.c.new conf.c
    yacc -o parse.c parse.y
    OBJS=
    for f in calmwm screen xmalloc client menu search util xutil conf xevents group kbfunc strlcpy strlcat parse strtonum reallocarray; do
        echo "  CC $f.c"
        cc -O2 -D_GNU_SOURCE -Icompat -I. -c "$f.c" -o "$f.o"
        OBJS="$OBJS $f.o"
    done
    cc -o cwm $OBJS -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/cwm-7.4"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/share/man/man1" "$pkgdir/usr/share/man/man5"
    cp cwm "$pkgdir/usr/bin/cwm"
    chmod 755 "$pkgdir/usr/bin/cwm"
    cp cwm.1 "$pkgdir/usr/share/man/man1/cwm.1"
    cp cwmrc.5 "$pkgdir/usr/share/man/man5/cwmrc.5"
}
