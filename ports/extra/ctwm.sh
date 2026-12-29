pkgname=ctwm
pkgver=4.1.0
pkgrel=2
pkgdesc="Claude's tab window manager, an extended twm"
depends="devel xz yacc xorgproto libx11 libxcb libxau libxdmcp libxext libice libsm libxt libxmu libxpm st xorg-server"
source="https://www.ctwm.org/dist/ctwm-4.1.0.tar.xz"
sha256="dffc4724dda6d5637e96c44e476aee87850ff144312f589dd856e1e8bf192029"

build() {
    cd "$srcdir"
    [ -d ctwm-4.1.0 ] || xz -dc ctwm-4.1.0.tar.xz | tar -xf -
    cd "$srcdir/ctwm-4.1.0"
    mkdir -p build
    cp gen/lex.c gen/gram.tab.c gen/gram.tab.h build/
    sh tools/mk_version_in.sh gen/version.c.in | sed 's/%%VCSTYPE%%/NULL/;s/%%REVISION%%/NULL/' > build/version.c
    sh tools/mk_deftwmrc.sh system.ctwmrc > build/deftwmrc.c
    sh tools/mk_event_names.sh event_names.list > build/event_names_table.h
    sh tools/mk_function_bits.sh functions_defs.list build
    (cd build && sh ../tools/mk_atoms.sh ../ctwm_atoms.in ctwm_atoms CTWM)
    (cd build && sh ../tools/mk_atoms.sh ../ewmh_atoms.in ewmh_atoms EWMH)
    cat > build/ctwm_config.h <<'EOT'
#define SYSTEM_INIT_FILE "/usr/share/ctwm/system.ctwmrc"
#define PIXMAP_DIRECTORY "/usr/share/ctwm/images"
#define USE_XPM
#define XPM
#define USE_EWMH
#define EWMH
#define USE_SREGEX
#define USE_SYS_REGEX
#define USE_SESSION
#define SESSION
EOT
    cat > build/corefont.h <<'EOT'
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

typedef struct {
    XFontStruct *font;
    char *name;
    XFontSetExtents ext;
} CoreFont;

static inline XFontSet core_create(Display *d, const char *names, char ***missing, int *count, char **def)
{
    CoreFont *c = calloc(1, sizeof(*c));
    char *first = strdup(names);

    *missing = 0;
    *count = 0;
    *def = "";
    if (!c || !first)
        return 0;
    first[strcspn(first, ",")] = 0;
    c->font = XLoadQueryFont(d, first);
    if (!c->font)
        c->font = XLoadQueryFont(d, "fixed");
    free(first);
    if (!c->font) {
        free(c);
        return 0;
    }
    c->name = "fixed";
    c->ext.max_logical_extent.y = -c->font->ascent;
    c->ext.max_logical_extent.width = c->font->max_bounds.width;
    c->ext.max_logical_extent.height = c->font->ascent + c->font->descent;
    c->ext.max_ink_extent = c->ext.max_logical_extent;
    return (XFontSet)c;
}

static inline void core_free(Display *d, XFontSet s)
{
    CoreFont *c = (CoreFont *)s;

    XFreeFont(d, c->font);
    free(c);
}

static inline XFontSetExtents *core_extents(XFontSet s)
{
    return &((CoreFont *)s)->ext;
}

static inline int core_fonts(XFontSet s, XFontStruct ***fonts, char ***names)
{
    CoreFont *c = (CoreFont *)s;

    *fonts = &c->font;
    *names = &c->name;
    return 1;
}

static inline int core_text(XFontSet s, const char *text, int len, XRectangle *ink, XRectangle *logical)
{
    XFontStruct *f = ((CoreFont *)s)->font;
    int width = XTextWidth(f, text, len);
    XRectangle r;

    r.x = 0;
    r.y = -f->ascent;
    r.width = width;
    r.height = f->ascent + f->descent;
    if (ink)
        *ink = r;
    if (logical)
        *logical = r;
    return width;
}

static inline void core_draw(Display *d, Drawable w, XFontSet s, GC gc, int x, int y, const char *text, int len)
{
    XSetFont(d, gc, ((CoreFont *)s)->font->fid);
    XDrawString(d, w, gc, x, y, text, len);
}

static inline void core_image(Display *d, Drawable w, XFontSet s, GC gc, int x, int y, const char *text, int len)
{
    XSetFont(d, gc, ((CoreFont *)s)->font->fid);
    XDrawImageString(d, w, gc, x, y, text, len);
}

#define XCreateFontSet core_create
#define XFreeFontSet core_free
#define XExtentsOfFontSet core_extents
#define XFontsOfFontSet core_fonts
#define XmbTextExtents core_text
#define XmbDrawString core_draw
#define XmbDrawImageString core_image
EOT
    SRCS="add_window animate clargs clicktofocus colormaps ctopts ctwm_main ctwm_shutdown
        ctwm_takeover ctwm_wrap cursor drawing event_core event_handlers event_names event_utils
        functions functions_icmgr_wsmgr functions_identify functions_misc functions_warp
        functions_win functions_win_moveresize functions_workspaces gc iconmgr icons
        icons_builtin image image_bitmap image_bitmap_builtin image_xwd image_xpm list
        mask_screen menus mwmhints occupation otp parse parse_be parse_yacc r_area r_area_list
        r_layout signals util vscreen win_decorations win_decorations_init win_iconify win_ops
        win_regions win_resize win_ring win_utils workspace_config workspace_manager
        workspace_utils xparsegeometry session ewmh ext/repl_str
        build/ctwm_atoms build/ewmh_atoms build/deftwmrc build/gram.tab build/lex build/version"
    OBJS=
    for f in $SRCS; do
        echo "  CC $f.c"
        cc -O2 -D_GNU_SOURCE -include sys/select.h -Dlrand48=random -include corefont.h -Ibuild -I. -c "$f.c" -o "$f.o"
        OBJS="$OBJS $f.o"
    done
    cc -o ctwm $OBJS -lXpm -lXmu -lXt -lSM -lICE -lXext -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/ctwm-4.1.0"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/share/ctwm"
    cp ctwm "$pkgdir/usr/bin/ctwm"
    chmod 755 "$pkgdir/usr/bin/ctwm"
    sed 's/xterm/st/g' system.ctwmrc > "$pkgdir/usr/share/ctwm/system.ctwmrc"
    cp -R xpm "$pkgdir/usr/share/ctwm/images"
}
