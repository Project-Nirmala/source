#include <fbcon.h>
#include <tty.h>
#include <svga.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <vfs.h>
#include <uaccess.h>
#include <sys/errno.h>

#define FBIOGET_VSCREENINFO 0x4600
#define FBIOPUT_VSCREENINFO 0x4601
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY     0x4606
#define FBIOBLANK           0x4611
#define KDSETMODE           0x4B3A
#define KDGETMODE           0x4B3B

struct fb_bitfield {
    uint32_t offset, length, msb_right;
};

struct fb_var_screeninfo {
    uint32_t xres, yres, xres_virtual, yres_virtual, xoffset, yoffset;
    uint32_t bits_per_pixel, grayscale;
    struct fb_bitfield red, green, blue, transp;
    uint32_t nonstd, activate, height, width, accel_flags;
    uint32_t pixclock, left_margin, right_margin, upper_margin, lower_margin;
    uint32_t hsync_len, vsync_len, sync, vmode, rotate, colorspace;
    uint32_t reserved[4];
};

struct fb_fix_screeninfo {
    char          id[16];
    unsigned long smem_start;
    uint32_t      smem_len, type, type_aux, visual;
    uint16_t      xpanstep, ypanstep, ywrapstep;
    uint32_t      line_length;
    unsigned long mmio_start;
    uint32_t      mmio_len, accel;
    uint16_t      capabilities, reserved[2];
};

static int owner_pid[NVT];

static long fb_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    struct fbcon_fbinfo i;

    (void)vn;
    if (!fbcon_fbinfo(&i))
        return -ENODEV;
    if (off >= i.len)
        return 0;
    if (n > i.len - off)
        n = i.len - off;
    memcpy(buf, (uint8_t *)i.kva + off, n);
    return (long)n;
}

static long fb_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    struct fbcon_fbinfo i;

    (void)vn;
    if (!fbcon_fbinfo(&i))
        return -ENODEV;
    if (off >= i.len)
        return -ENOSPC;
    if (n > i.len - off)
        n = i.len - off;
    memcpy((uint8_t *)i.kva + off, buf, n);
    cpu_sfence();
    return (long)n;
}

static long fb_mmap(struct vnode *vn, uint64_t off, uint64_t len)
{
    struct fbcon_fbinfo i;

    (void)vn;
    if (!fbcon_fbinfo(&i))
        return -ENODEV;
    if (off + len > PAGE_ALIGN_UP(i.len) || off + len < off)
        return -EINVAL;
    fbcon_vt_gfx(vt_current(), true);
    owner_pid[vt_current()] = curproc->pid;
    return (long)(i.pa + off);
}

static long fb_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    struct fbcon_fbinfo i;
    int v;

    (void)vn;
    if (!fbcon_fbinfo(&i))
        return -ENODEV;
    switch (req) {
    case FBIOGET_VSCREENINFO: {
        struct fb_var_screeninfo var;

        memset(&var, 0, sizeof(var));
        var.xres = var.xres_virtual = i.width;
        var.yres = var.yres_virtual = i.height;
        var.bits_per_pixel = 32;
        var.red.offset = i.rshift;
        var.red.length = i.rsize;
        var.green.offset = i.gshift;
        var.green.length = i.gsize;
        var.blue.offset = i.bshift;
        var.blue.length = i.bsize;
        var.height = var.width = 0xFFFFFFFFu;
        var.pixclock = 39721;
        var.left_margin = 48;
        var.right_margin = 16;
        var.upper_margin = 33;
        var.lower_margin = 10;
        var.hsync_len = 96;
        var.vsync_len = 2;
        return copy_to_user(arg, &var, sizeof(var)) < 0 ? -EFAULT : 0;
    }
    case FBIOGET_FSCREENINFO: {
        struct fb_fix_screeninfo fix;

        memset(&fix, 0, sizeof(fix));
        memcpy(fix.id, "nirfb", 6);
        fix.smem_start = i.pa;
        fix.smem_len = (uint32_t)i.len;
        fix.visual = 2;
        fix.line_length = i.pitch;
        return copy_to_user(arg, &fix, sizeof(fix)) < 0 ? -EFAULT : 0;
    }
    case FBIOPUT_VSCREENINFO: {
        struct fb_var_screeninfo var;

        if (copy_from_user(&var, arg, sizeof(var)) < 0)
            return -EFAULT;
        if (var.xres == i.width && var.yres == i.height)
            return 0;
        if (curproc->euid)
            return -EPERM;
        v = svga_set_mode(var.xres, var.yres);
        return v == -ENODEV ? 0 : v;
    }
    case FBIOPAN_DISPLAY:
    case FBIOBLANK:
        return 0;
    case KDSETMODE:
        fbcon_vt_gfx(vt_current(), arg == 1);
        if (arg == 1)
            owner_pid[vt_current()] = curproc->pid;
        return 0;
    case KDGETMODE:
        v = fbcon_vt_gfx_active(vt_current()) ? 1 : 0;
        return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
    default:
        return -ENOTTY;
    }
}

static void fb_release(struct vnode *vn)
{
    int i;

    (void)vn;
    i = 0;
    while (i < NVT) {
        if (owner_pid[i] == curproc->pid) {
            fbcon_vt_gfx(i, false);
            owner_pid[i] = 0;
        }
        i++;
    }
}

static const struct vnops fbdev_ops = {
    .read = fb_read,
    .write = fb_write,
    .ioctl = fb_ioctl,
    .release = fb_release,
    .mmap = fb_mmap,
};

struct vnode fbdev_vnode = {
    .type = VCHR,
    .ops = &fbdev_ops,
    .mode = 020660,
    .gid = 44,
    .name = "fb0",
};
