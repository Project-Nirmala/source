#include <X11/Xlib.h>
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    Display *d = XOpenDisplay(NULL);
    if (!d) { fprintf(stderr, "xhello: cannot open display\n"); return 1; }
    int s = DefaultScreen(d);
    Window w = XCreateSimpleWindow(d, RootWindow(d, s), 100, 100, 400, 200, 2, BlackPixel(d, s), 0x3366aa);
    XSelectInput(d, w, ExposureMask | KeyPressMask);
    XMapWindow(d, w);
    GC gc = XCreateGC(d, w, 0, NULL);
    XFontStruct *f = XLoadQueryFont(d, "fixed");
    if (f) XSetFont(d, gc, f->fid);
    XSetForeground(d, gc, WhitePixel(d, s));
    printf("xhello: connected, vendor %s, font %s\n", ServerVendor(d), f ? "ok" : "missing");
    fflush(stdout);
    for (;;) {
        XEvent e;
        XNextEvent(d, &e);
        if (e.type == Expose) XDrawString(d, w, gc, 20, 40, "hello from NirmalaSYS", 21);
        if (e.type == KeyPress) printf("xhello: key %u\n", e.xkey.keycode), fflush(stdout);
    }
}
