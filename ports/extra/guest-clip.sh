pkgname=guest-clip
pkgver=0.1
pkgrel=1
pkgdesc="X11 clipboard bridge for VirtualBox and VMware guests"
depends="devel xorgproto libx11 libxcb libxau libxdmcp guest-shim"
source=""
sha256=""

build() {
    cd "$srcdir"
    cat > guest-clip.c <<'EOT'
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <unistd.h>

#define CLIP_DEV "/dev/clipboard"
#define CLIPIOC_POLL 0x4301
#define CLIP_MAX 32768
#define SELECTIONS 2

static Display *dpy;
static Window win;
static Atom sel[SELECTIONS], prop[SELECTIONS], utf8, targets;
static char host[CLIP_MAX], last[SELECTIONS][CLIP_MAX];
static long host_len, last_len[SELECTIONS];

static int ignore_error(Display *d, XErrorEvent *e)
{
    (void)d;
    (void)e;
    return 0;
}

static void from_host(void)
{
    long n, len = 0;
    int i, fd = open(CLIP_DEV, O_RDONLY);

    if (fd < 0)
        return;
    while (len < CLIP_MAX && (n = read(fd, host + len, CLIP_MAX - len)) > 0)
        len += n;
    close(fd);
    if (!len)
        return;
    host_len = len;
    for (i = 0; i < SELECTIONS; i++) {
        memcpy(last[i], host, len);
        last_len[i] = len;
        XSetSelectionOwner(dpy, sel[i], win, CurrentTime);
    }
}

static void to_host(int i, const char *data, long len)
{
    int fd;

    if (len <= 0 || len > CLIP_MAX || (len == last_len[i] && !memcmp(last[i], data, len)))
        return;
    memcpy(last[i], data, len);
    last_len[i] = len;
    fd = open(CLIP_DEV, O_WRONLY);
    if (fd < 0)
        return;
    if (write(fd, data, len) != len)
        last_len[i] = 0;
    close(fd);
}

static void receive(const XSelectionEvent *e)
{
    unsigned long count, rest;
    unsigned char *data = 0;
    Atom type;
    int i, format;

    for (i = 0; i < SELECTIONS && sel[i] != e->selection; i++)
        ;
    if (i == SELECTIONS || e->property == None)
        return;
    if (XGetWindowProperty(dpy, win, e->property, 0, CLIP_MAX / 4, True, AnyPropertyType,
                           &type, &format, &count, &rest, &data) != Success)
        return;
    if (data && type == utf8 && format == 8 && !rest && XGetSelectionOwner(dpy, sel[i]) != win)
        to_host(i, (char *)data, (long)count);
    if (data)
        XFree(data);
}

static void serve(const XSelectionRequestEvent *q)
{
    XEvent reply = { 0 };
    Atom property = q->property != None ? q->property : q->target;

    reply.xselection.type = SelectionNotify;
    reply.xselection.requestor = q->requestor;
    reply.xselection.selection = q->selection;
    reply.xselection.target = q->target;
    reply.xselection.time = q->time;
    reply.xselection.property = property;
    if (q->target == targets) {
        Atom list[] = { targets, utf8, XA_STRING };

        XChangeProperty(dpy, q->requestor, property, XA_ATOM, 32, PropModeReplace,
                        (unsigned char *)list, 3);
    } else if (q->target == utf8 || q->target == XA_STRING) {
        XChangeProperty(dpy, q->requestor, property, q->target, 8, PropModeReplace,
                        (unsigned char *)host, (int)host_len);
    } else {
        reply.xselection.property = None;
    }
    XSendEvent(dpy, q->requestor, False, 0, &reply);
}

int main(void)
{
    int i, xfd, dev, seq, seen = 0;

    dpy = XOpenDisplay(0);
    if (!dpy)
        return 1;
    dev = open(CLIP_DEV, O_RDWR);
    if (dev < 0 || ioctl(dev, CLIPIOC_POLL, 0) < 0)
        return 1;
    XSetErrorHandler(ignore_error);
    win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 0, 0, 1, 1, 0, 0, 0);
    sel[0] = XInternAtom(dpy, "CLIPBOARD", False);
    sel[1] = XA_PRIMARY;
    prop[0] = XInternAtom(dpy, "GUEST_CLIPBOARD", False);
    prop[1] = XInternAtom(dpy, "GUEST_PRIMARY", False);
    utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    targets = XInternAtom(dpy, "TARGETS", False);
    xfd = ConnectionNumber(dpy);

    for (;;) {
        struct timeval tv = { 0, 300000 };
        fd_set set;

        while (XPending(dpy)) {
            XEvent e;

            XNextEvent(dpy, &e);
            if (e.type == SelectionNotify)
                receive(&e.xselection);
            else if (e.type == SelectionRequest)
                serve(&e.xselectionrequest);
        }
        FD_ZERO(&set);
        FD_SET(xfd, &set);
        if (select(xfd + 1, &set, 0, 0, &tv) != 0)
            continue;
        seq = ioctl(dev, CLIPIOC_POLL, 0);
        if (seq > 0 && seq != seen) {
            seen = seq;
            from_host();
        }
        for (i = 0; i < SELECTIONS; i++)
            if (XGetSelectionOwner(dpy, sel[i]) != win)
                XConvertSelection(dpy, sel[i], utf8, prop[i], win, CurrentTime);
        XFlush(dpy);
    }
}
EOT
    cc -O2 -D_DEFAULT_SOURCE -o guest-clip guest-clip.c -lX11 -lxcb -lXau -lXdmcp
}

package() {
    mkdir -p "$pkgdir/usr/bin"
    cp "$srcdir/guest-clip" "$pkgdir/usr/bin/guest-clip"
    chmod 755 "$pkgdir/usr/bin/guest-clip"
}
