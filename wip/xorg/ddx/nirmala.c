/*
 * Xnirmala: X server DDX for the Nirmala OS.
 * Screen: /dev/fb0 (mmap, 32bpp truecolor, software cursor).
 * Input:  /dev/kbd (raw set-1 scancodes) and /dev/mouse (relative PS/2).
 */
#ifdef HAVE_DIX_CONFIG_H
#include <dix-config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/kbd.h>
#include <sys/mouse.h>

#include <X11/X.h>
#include <X11/Xproto.h>
#include <X11/Xos.h>
#include "scrnintstr.h"
#include "servermd.h"
#include "fb.h"
#include "shadow.h"
#include "colormapst.h"
#include "gcstruct.h"
#include "input.h"
#include "inputstr.h"
#include "mi.h"
#include "mipointer.h"
#include "micmap.h"
#include "dix.h"
#include "miline.h"
#include "xkbsrv.h"
#include "xserver-properties.h"
#include "exevents.h"
#include "extinit.h"

/* ---------------------------------------------------------------- screen */

#define FBIOGET_VSCREENINFO 0x4600
#define FBIOGET_FSCREENINFO 0x4602
#define KDSETMODE           0x4B3A

struct nfb_bitfield { unsigned offset, length, msb_right; };
struct nfb_var {
    unsigned xres, yres, xres_virtual, yres_virtual, xoffset, yoffset;
    unsigned bits_per_pixel, grayscale;
    struct nfb_bitfield red, green, blue, transp;
    unsigned rest[16];
};
struct nfb_fix {
    char id[16];
    unsigned long smem_start;
    unsigned smem_len, type, type_aux, visual;
    unsigned short xpanstep, ypanstep, ywrapstep;
    unsigned line_length;
    unsigned long mmio_start;
    unsigned mmio_len, accel;
    unsigned short capabilities, reserved[2];
};

static const char *fb_path = "/dev/fb0";
static const char *kbd_path = "/dev/kbd";
static const char *mouse_path = "/dev/mouse";

static int fb_fd = -1;
static unsigned char *fb_mem;
static size_t fb_len;
static unsigned char *shadow_mem;
static CreateScreenResourcesProcPtr saved_create_resources;
static struct nfb_var fbv;
static struct nfb_fix fbf;
static CloseScreenProcPtr saved_close_screen;

static DeviceIntPtr kbd_dev, mouse_dev;
static int kbd_fd = -1, mouse_fd = -1;

static Bool
nirCursorOffScreen(ScreenPtr *ppScreen, int *x, int *y)
{
    return FALSE;
}

static void
nirCrossScreen(ScreenPtr pScreen, Bool entering)
{
}

static miPointerScreenFuncRec nirPointerCursorFuncs = {
    nirCursorOffScreen,
    nirCrossScreen,
    miPointerWarpCursor
};

static void
nirShadowUpdate(ScreenPtr pScreen, shadowBufPtr pBuf)
{
    RegionPtr damage = DamageRegion(pBuf->pDamage);
    BoxPtr box = RegionRects(damage);
    int count = RegionNumRects(damage);
    size_t stride = (size_t) fbv.xres * 4;

    while (count--) {
        size_t left = (size_t) box->x1 * 4;
        size_t width = (size_t) (box->x2 - box->x1) * 4;
        int y;

        for (y = box->y1; y < box->y2; y++)
            memcpy(fb_mem + y * (size_t) fbf.line_length + left,
                   shadow_mem + y * stride + left, width);
        box++;
    }
}

static Bool
nirCreateScreenResources(ScreenPtr pScreen)
{
    Bool ok;

    pScreen->CreateScreenResources = saved_create_resources;
    ok = pScreen->CreateScreenResources(pScreen);
    pScreen->CreateScreenResources = nirCreateScreenResources;
    return ok && shadowAdd(pScreen, pScreen->GetScreenPixmap(pScreen),
                           nirShadowUpdate, NULL, 0, NULL);
}

static Bool
nirCloseScreen(ScreenPtr pScreen)
{
    Bool ok;

    pScreen->CloseScreen = saved_close_screen;
    if (pScreen->devPrivate)
        (*pScreen->DestroyPixmap) (pScreen->devPrivate);
    pScreen->devPrivate = NULL;
    ok = pScreen->CloseScreen(pScreen);
    free(shadow_mem);
    shadow_mem = NULL;
    return ok;
}

static Bool
nirOpenFramebuffer(void)
{
    int mode = 1;

    fb_fd = open(fb_path, O_RDWR);
    if (fb_fd < 0) {
        ErrorF("Xnirmala: cannot open %s: errno %d\n", fb_path, errno);
        return FALSE;
    }
    if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &fbv) < 0 ||
        ioctl(fb_fd, FBIOGET_FSCREENINFO, &fbf) < 0) {
        ErrorF("Xnirmala: framebuffer ioctl failed\n");
        return FALSE;
    }
    if (fbv.bits_per_pixel != 32) {
        ErrorF("Xnirmala: need a 32bpp framebuffer, got %u\n", fbv.bits_per_pixel);
        return FALSE;
    }
    fb_len = fbf.smem_len;
    fb_mem = mmap(0, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == (unsigned char *) -1) {
        fb_mem = NULL;
        ErrorF("Xnirmala: cannot mmap framebuffer\n");
        return FALSE;
    }
    ioctl(fb_fd, KDSETMODE, (unsigned long) mode);
    memset(fb_mem, 0, fb_len);
    return TRUE;
}

static Bool
nirScreenInit(ScreenPtr pScreen, int argc, char **argv)
{
    unsigned long rmask, gmask, bmask;
    int dpi = monitorResolution ? monitorResolution : 96;

    if (!fb_mem && !nirOpenFramebuffer())
        return FALSE;

    rmask = ((1UL << fbv.red.length) - 1) << fbv.red.offset;
    gmask = ((1UL << fbv.green.length) - 1) << fbv.green.offset;
    bmask = ((1UL << fbv.blue.length) - 1) << fbv.blue.offset;

    shadow_mem = calloc((size_t) fbv.xres * fbv.yres, 4);
    if (!shadow_mem)
        return FALSE;

    miSetVisualTypesAndMasks(24, ((1 << TrueColor) | (1 << DirectColor)),
                             8, TrueColor, rmask, gmask, bmask);
    miSetPixmapDepths();

    if (!fbScreenInit(pScreen, shadow_mem, fbv.xres, fbv.yres, dpi, dpi,
                      fbv.xres, 32))
        return FALSE;
    if (!noRenderExtension)
        fbPictureInit(pScreen, 0, 0);

    if (!shadowSetup(pScreen))
        return FALSE;
    saved_create_resources = pScreen->CreateScreenResources;
    pScreen->CreateScreenResources = nirCreateScreenResources;

    miDCInitialize(pScreen, &nirPointerCursorFuncs);

    pScreen->blackPixel = 0;
    pScreen->whitePixel = (unsigned long) (rmask | gmask | bmask);

    if (!fbCreateDefColormap(pScreen))
        return FALSE;

    miSetZeroLineBias(pScreen, 0);
    saved_close_screen = pScreen->CloseScreen;
    pScreen->CloseScreen = nirCloseScreen;
    return TRUE;
}

void
InitOutput(ScreenInfo *screen_info, int argc, char **argv)
{
    static const int depths[] = { 1, 4, 8, 16, 24, 32 };
    unsigned i;
    int n = 0;

    for (i = 0; i < sizeof(depths) / sizeof(depths[0]); i++) {
        int d = depths[i];

        screen_info->formats[n].depth = d;
        screen_info->formats[n].bitsPerPixel = d == 1 ? 1 : d <= 8 ? 8 : d <= 16 ? 16 : 32;
        screen_info->formats[n].scanlinePad = BITMAP_SCANLINE_PAD;
        n++;
    }
    screen_info->imageByteOrder = IMAGE_BYTE_ORDER;
    screen_info->bitmapScanlineUnit = BITMAP_SCANLINE_UNIT;
    screen_info->bitmapScanlinePad = BITMAP_SCANLINE_PAD;
    screen_info->bitmapBitOrder = BITMAP_BIT_ORDER;
    screen_info->numPixmapFormats = n;

    if (AddScreen(nirScreenInit, argc, argv) == -1)
        FatalError("Couldn't add screen");
}

/* ----------------------------------------------------------------- input */

/* PS/2 set-1 (after E0) -> Linux keycode; plain 1..0x58 map 1:1 */
static int
nirKeycode(int ext, int sc)
{
    if (!ext)
        return (sc >= 1 && sc <= 0x58) ? sc : 0;
    switch (sc) {
    case 0x1C: return 96;   /* KP_Enter */
    case 0x1D: return 97;   /* Right Ctrl */
    case 0x35: return 98;   /* KP_Divide */
    case 0x37: return 99;   /* Print */
    case 0x38: return 100;  /* Right Alt */
    case 0x47: return 102;  /* Home */
    case 0x48: return 103;  /* Up */
    case 0x49: return 104;  /* Page Up */
    case 0x4B: return 105;  /* Left */
    case 0x4D: return 106;  /* Right */
    case 0x4F: return 107;  /* End */
    case 0x50: return 108;  /* Down */
    case 0x51: return 109;  /* Page Down */
    case 0x52: return 110;  /* Insert */
    case 0x53: return 111;  /* Delete */
    case 0x5B: return 125;  /* Left Super */
    case 0x5C: return 126;  /* Right Super */
    case 0x5D: return 127;  /* Menu */
    }
    return 0;
}

static void
nirKbdReady(int fd, int ready, void *data)
{
    unsigned char buf[64];
    static int ext;
    long n, i;

    n = read(fd, buf, sizeof(buf));
    for (i = 0; i < n; i++) {
        int sc = buf[i], rel, code;

        if (sc == 0xE0) {
            ext = 1;
            continue;
        }
        if (sc == 0xE1) {
            ext = 0;
            continue;
        }
        rel = sc & 0x80;
        sc &= 0x7F;
        code = nirKeycode(ext, sc);
        ext = 0;
        if (!code || !kbd_dev)
            continue;
        QueueKeyboardEvents(kbd_dev, rel ? KeyRelease : KeyPress, code + 8);
    }
}

static void
nirMouseReady(int fd, int ready, void *data)
{
    struct mouse_event ev[16];
    static unsigned char last;
    long n, i;
    static ValuatorMask *maskp;
    ValuatorMask *mask;

    if (!maskp)
        maskp = valuator_mask_new(2);
    mask = maskp;
    n = read(fd, ev, sizeof(ev)) / (long) sizeof(ev[0]);
    for (i = 0; i < n && mouse_dev; i++) {
        unsigned char changed = last ^ ev[i].buttons;
        int b;

        if (ev[i].dx || ev[i].dy) {
            int v[2];

            v[0] = ev[i].dx;
            v[1] = -ev[i].dy;
            valuator_mask_set_range(mask, 0, 2, v);
            QueuePointerEvents(mouse_dev, MotionNotify, 0, POINTER_RELATIVE, mask);
        }
        for (b = 0; b < 3; b++) {
            if (changed & (1 << b)) {
                valuator_mask_zero(mask);
                QueuePointerEvents(mouse_dev,
                                   (ev[i].buttons & (1 << b)) ? ButtonPress : ButtonRelease,
                                   b + 1, 0, mask);
            }
        }
        if (ev[i].dz) {
            int btn = ev[i].dz < 0 ? 4 : 5, k = ev[i].dz < 0 ? -ev[i].dz : ev[i].dz;

            while (k-- > 0) {
                valuator_mask_zero(mask);
                QueuePointerEvents(mouse_dev, ButtonPress, btn, 0, mask);
                QueuePointerEvents(mouse_dev, ButtonRelease, btn, 0, mask);
            }
        }
        last = ev[i].buttons;
    }
}

static int
nirKeybdProc(DeviceIntPtr pDevice, int onoff)
{
    DevicePtr pDev = (DevicePtr) pDevice;
    int on = 1;

    switch (onoff) {
    case DEVICE_INIT:
        InitKeyboardDeviceStruct(pDevice, NULL, NULL, NULL);
        break;
    case DEVICE_ON:
        kbd_fd = open(kbd_path, O_RDONLY | O_NONBLOCK);
        if (kbd_fd >= 0) {
            ioctl(kbd_fd, NIR_KBDRAW, &on);
            SetNotifyFd(kbd_fd, nirKbdReady, X_NOTIFY_READ, NULL);
        }
        else
            ErrorF("Xnirmala: cannot open %s\n", kbd_path);
        pDev->on = TRUE;
        break;
    case DEVICE_OFF:
    case DEVICE_CLOSE:
        if (kbd_fd >= 0) {
            RemoveNotifyFd(kbd_fd);
            close(kbd_fd);
            kbd_fd = -1;
        }
        pDev->on = FALSE;
        break;
    }
    return Success;
}

static int
nirMouseProc(DeviceIntPtr pDevice, int onoff)
{
#define NBUTTONS 5
#define NAXES 2
    BYTE map[NBUTTONS + 1];
    DevicePtr pDev = (DevicePtr) pDevice;
    Atom btn_labels[NBUTTONS] = { 0 };
    Atom axes_labels[NAXES] = { 0 };

    switch (onoff) {
    case DEVICE_INIT:
        map[1] = 1; map[2] = 2; map[3] = 3; map[4] = 4; map[5] = 5;
        btn_labels[0] = XIGetKnownProperty(BTN_LABEL_PROP_BTN_LEFT);
        btn_labels[1] = XIGetKnownProperty(BTN_LABEL_PROP_BTN_MIDDLE);
        btn_labels[2] = XIGetKnownProperty(BTN_LABEL_PROP_BTN_RIGHT);
        btn_labels[3] = XIGetKnownProperty(BTN_LABEL_PROP_BTN_WHEEL_UP);
        btn_labels[4] = XIGetKnownProperty(BTN_LABEL_PROP_BTN_WHEEL_DOWN);
        axes_labels[0] = XIGetKnownProperty(AXIS_LABEL_PROP_REL_X);
        axes_labels[1] = XIGetKnownProperty(AXIS_LABEL_PROP_REL_Y);
        InitPointerDeviceStruct(pDev, map, NBUTTONS, btn_labels,
                                (PtrCtrlProcPtr) NoopDDA,
                                GetMotionHistorySize(), NAXES, axes_labels);
        break;
    case DEVICE_ON:
        mouse_fd = open(mouse_path, O_RDONLY | O_NONBLOCK);
        if (mouse_fd >= 0)
            SetNotifyFd(mouse_fd, nirMouseReady, X_NOTIFY_READ, NULL);
        else
            ErrorF("Xnirmala: cannot open %s\n", mouse_path);
        pDev->on = TRUE;
        break;
    case DEVICE_OFF:
    case DEVICE_CLOSE:
        if (mouse_fd >= 0) {
            RemoveNotifyFd(mouse_fd);
            close(mouse_fd);
            mouse_fd = -1;
        }
        pDev->on = FALSE;
        break;
    }
    return Success;
}

void
InitInput(int argc, char *argv[])
{
    Atom xiclass;

    mouse_dev = AddInputDevice(serverClient, nirMouseProc, TRUE);
    kbd_dev = AddInputDevice(serverClient, nirKeybdProc, TRUE);
    xiclass = MakeAtom(XI_MOUSE, sizeof(XI_MOUSE) - 1, TRUE);
    AssignTypeAndName(mouse_dev, xiclass, "Nirmala mouse");
    xiclass = MakeAtom(XI_KEYBOARD, sizeof(XI_KEYBOARD) - 1, TRUE);
    AssignTypeAndName(kbd_dev, xiclass, "Nirmala keyboard");
    (void) mieqInit();
}

void
CloseInput(void)
{
    mieqFini();
}

void
ProcessInputEvents(void)
{
    mieqProcessInputEvents();
}

void
DDXRingBell(int volume, int pitch, int duration)
{
}

/* ------------------------------------------------------------- ddx hooks */

void
ddxGiveUp(enum ExitCode error)
{
    int off = 0;

    if (kbd_fd >= 0)
        ioctl(kbd_fd, NIR_KBDRAW, &off);
    if (fb_fd >= 0)
        ioctl(fb_fd, KDSETMODE, 0UL);
}

void
OsVendorInit(void)
{
}

void
OsVendorFatalError(const char *f, va_list args)
{
}

void
ddxBeforeReset(void)
{
}

void
ddxUseMsg(void)
{
    ErrorF("-fb path               framebuffer device (default /dev/fb0)\n");
    ErrorF("-kbd path              raw keyboard device (default /dev/kbd)\n");
    ErrorF("-mouse path            mouse device (default /dev/mouse)\n");
}

int
ddxProcessArgument(int argc, char *argv[], int i)
{
    if (!strcmp(argv[i], "-fb") && i + 1 < argc) {
        fb_path = argv[i + 1];
        return 2;
    }
    if (!strcmp(argv[i], "-kbd") && i + 1 < argc) {
        kbd_path = argv[i + 1];
        return 2;
    }
    if (!strcmp(argv[i], "-mouse") && i + 1 < argc) {
        mouse_path = argv[i + 1];
        return 2;
    }
    return 0;
}
