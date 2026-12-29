/* SPDX-License-Identifier: BSD-2-Clause */
/* VMware SVGA II (VirtualBox VMSVGA, VMware, QEMU vmware-svga): 2D mode setting. */
#include <svga.h>
#include <pci.h>
#include <io.h>
#include <mm.h>
#include <fbcon.h>
#include <cmdline.h>
#include <kern.h>
#include <sys/errno.h>

#define SVGA_VENDOR 0x15AD
#define SVGA_DEVICE 0x0405
#define SVGA_ID_2   0x90000002u

enum {
    REG_ID = 0, REG_ENABLE = 1, REG_WIDTH = 2, REG_HEIGHT = 3, REG_MAX_WIDTH = 4,
    REG_MAX_HEIGHT = 5, REG_BPP = 7, REG_PITCH = 12, REG_FB_OFFSET = 14,
    REG_VRAM_SIZE = 15, REG_MEM_SIZE = 19, REG_CONFIG_DONE = 20, REG_TRACES = 45,
};

enum { FIFO_MIN = 0, FIFO_MAX = 1, FIFO_NEXT = 2, FIFO_STOP = 3 };

#define FIFO_START   4096u
#define VRAM_MAP_MAX (32u << 20)

static uint16_t io;
static uint64_t vram_pa, map_len;
static uint8_t *vram;

static uint32_t reg_read(uint32_t r)
{
    outl(io, r);
    return inl((uint16_t)(io + 1));
}

static void reg_write(uint32_t r, uint32_t v)
{
    outl(io, r);
    outl((uint16_t)(io + 1), v);
}

int svga_set_mode(uint32_t width, uint32_t height)
{
    uint32_t oldw, oldh, pitch, off;
    int err = 0;

    if (!vram)
        return -ENODEV;
    if (fbcon_gfx_active())
        return -EBUSY;
    if (width < 640 || height < 400 || width > reg_read(REG_MAX_WIDTH) ||
        height > reg_read(REG_MAX_HEIGHT) || (uint64_t)width * height * 4 > map_len)
        return -EINVAL;
    oldw = reg_read(REG_WIDTH);
    oldh = reg_read(REG_HEIGHT);
    reg_write(REG_WIDTH, width);
    reg_write(REG_HEIGHT, height);
    reg_write(REG_BPP, 32);
    reg_write(REG_ENABLE, 1);
    /* Let the device notice plain framebuffer writes, without update commands. */
    reg_write(REG_TRACES, 1);
    pitch = reg_read(REG_PITCH);
    off = reg_read(REG_FB_OFFSET);
    if (off + (uint64_t)pitch * height > map_len)
        err = -EINVAL;
    else
        err = fbcon_set_mode(vram + off, vram_pa + off, width, height, pitch);
    if (err) {
        reg_write(REG_WIDTH, oldw);
        reg_write(REG_HEIGHT, oldh);
    }
    return err;
}

/* Optional boot argument: video=WIDTHxHEIGHT */
static void boot_mode(void)
{
    char v[16];
    const char *p = v;
    uint32_t n[2] = { 0, 0 };
    int i;

    if (!cmdline_value("video", v, sizeof(v)))
        return;
    for (i = 0; i < 2; i++, p++) {
        while (*p >= '0' && *p <= '9' && n[i] < 100000)
            n[i] = n[i] * 10 + (uint32_t)(*p++ - '0');
        if (i == 0 && *p != 'x')
            return;
    }
    if (svga_set_mode(n[0], n[1]))
        kprintf("[!!] svga: cannot set video=%s\n", v);
}

void svga_init(void)
{
    struct fbcon_fbinfo cur;
    struct pci_dev d;
    volatile uint32_t *fifo;
    uint32_t fifo_size;

    if (!pci_find(SVGA_VENDOR, SVGA_DEVICE, &d) || !(d.bar[0] & 1) || !fbcon_fbinfo(&cur))
        return;
    pci_enable_io_master(&d);
    pci_enable_mem_master(&d);
    io = (uint16_t)(d.bar[0] & ~3u);
    reg_write(REG_ID, SVGA_ID_2);
    if (reg_read(REG_ID) != SVGA_ID_2)
        return;
    vram_pa = d.bar[1] & ~0xFu;
    map_len = reg_read(REG_VRAM_SIZE);
    if (map_len > VRAM_MAP_MAX)
        map_len = VRAM_MAP_MAX;
    fifo_size = reg_read(REG_MEM_SIZE);
    if (fifo_size < 2 * FIFO_START)
        return;
    fifo = vmm_map_mmio(d.bar[2] & ~0xFu, fifo_size);
    vram = vmm_map_mmio_wc(vram_pa, map_len);
    if (!fifo || !vram) {
        vram = NULL;
        return;
    }
    fifo[FIFO_MIN] = FIFO_START;
    fifo[FIFO_MAX] = fifo_size;
    fifo[FIFO_NEXT] = FIFO_START;
    fifo[FIFO_STOP] = FIFO_START;
    /* Keep the boot resolution while taking over from the firmware mode. */
    if (svga_set_mode(cur.width, cur.height)) {
        vram = NULL;
        return;
    }
    reg_write(REG_CONFIG_DONE, 1);
    kprintf("[ok] video: vmsvga %ux%u, %u MiB\n", cur.width, cur.height,
            (unsigned)(reg_read(REG_VRAM_SIZE) >> 20));
    boot_mode();
}
