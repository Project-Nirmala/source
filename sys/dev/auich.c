/*
 * Copyright (c) 2000,2001 Michael Shalayeff
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR OR HIS RELATIVES BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF MIND, USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <kern.h>
#include <io.h>
#include <mm.h>
#include <pci.h>
#include <ac97.h>
#include <audio_if.h>
#include <cpu.h>

#define AUICH_NAMBAR        0
#define AUICH_NABMBAR       1

#define AUICH_PCMI          0x00
#define AUICH_PCMO          0x10
#define AUICH_BDBAR         0x00
#define AUICH_CIV           0x04
#define AUICH_LVI           0x05
#define AUICH_STS           0x06
#define   AUICH_LVBCI       0x04
#define   AUICH_BCIS        0x08
#define   AUICH_FIFOE       0x10
#define AUICH_PICB          0x08
#define AUICH_CTRL          0x0b
#define   AUICH_RPBM        0x01
#define   AUICH_RR          0x02
#define   AUICH_FEIE        0x08
#define   AUICH_IOCE        0x10
#define AUICH_IOC           0x80000000u

#define AUICH_GCTRL         0x2c
#define   AUICH_SIS_PCM246_MASK 0x0000c0
#define   AUICH_PCM246_MASK 0x300000
#define   AUICH_ACLSO       0x08
#define   AUICH_WRESET      0x04
#define   AUICH_CRESET      0x02
#define AUICH_GSTS          0x30
#define   AUICH_PCR         0x100
#define AUICH_CAS           0x34
#define AUICH_SEMATIMO      1000
#define AUICH_RESETIMO      500000

#define ICH_SIS_NV_CTL      0x4c
#define   ICH_SIS_CTL_UNMUTE 0x01

struct auich_dmalist {
    uint32_t base;
    uint32_t len;
};

struct auich_softc {
    uint16_t mix, aud;
    struct auich_dmalist *ring[AUDIO_NDIRS];
    uint8_t *bufs[AUDIO_NDIRS];
    paddr_t ring_pa[AUDIO_NDIRS];
    bool sis;
    struct ac97_codec codec;
};

static struct auich_softc auich_sc;

static const struct {
    uint16_t vendor, product;
    const char *name;
} auich_devices[] = {
    { 0x8086, 0x2415, "ICH" },        { 0x8086, 0x2425, "ICH0" },
    { 0x8086, 0x2445, "ICH2" },       { 0x8086, 0x2485, "ICH3" },
    { 0x8086, 0x24c5, "ICH4" },       { 0x8086, 0x24d5, "ICH5" },
    { 0x8086, 0x266e, "ICH6" },       { 0x8086, 0x27de, "ICH7" },
    { 0x8086, 0x25a6, "ESB" },        { 0x8086, 0x2698, "ESB2" },
    { 0x8086, 0x7195, "440MX" },      { 0x1039, 0x7012, "SiS7012" },
    { 0x10de, 0x01b1, "nForce" },     { 0x10de, 0x006a, "nForce2" },
    { 0x10de, 0x008a, "nForce2" },    { 0x10de, 0x00da, "nForce3" },
    { 0x10de, 0x00ea, "nForce3" },    { 0x10de, 0x0059, "nForce4" },
    { 0x10de, 0x003a, "MCP04" },      { 0x10de, 0x026b, "MCP51" },
    { 0x1022, 0x7445, "AMD768" },     { 0x1022, 0x746d, "AMD8111" },
};

static void auich_wait_codec(struct auich_softc *sc)
{
    int i;

    for (i = 0; i < AUICH_SEMATIMO && (inb(sc->aud + AUICH_CAS) & 1); i++)
        io_wait();
}

static uint16_t auich_read_codec(void *v, uint8_t reg)
{
    struct auich_softc *sc = v;

    auich_wait_codec(sc);
    return inw(sc->mix + reg);
}

static void auich_write_codec(void *v, uint8_t reg, uint16_t val)
{
    struct auich_softc *sc = v;

    auich_wait_codec(sc);
    outw(sc->mix + reg, val);
}

static int auich_reset_codec(struct auich_softc *sc)
{
    uint32_t control;
    int i;

    control = inl(sc->aud + AUICH_GCTRL);
    control &= ~(AUICH_ACLSO | (sc->sis ? AUICH_SIS_PCM246_MASK : AUICH_PCM246_MASK));
    control |= (control & AUICH_CRESET) ? AUICH_WRESET : AUICH_CRESET;
    outl(sc->aud + AUICH_GCTRL, control);

    for (i = 0; !(inl(sc->aud + AUICH_GSTS) & AUICH_PCR); i++) {
        if (i == AUICH_RESETIMO)
            return -1;
        io_wait();
    }
    return 0;
}

static uint16_t auich_chan(const struct auich_softc *sc, int dir)
{
    return (uint16_t)(sc->aud + (dir == AUDIO_PLAY ? AUICH_PCMO : AUICH_PCMI));
}

static void auich_halt(void *v, int dir)
{
    struct auich_softc *sc = v;
    uint16_t chan = auich_chan(sc, dir);
    int i;

    outb(chan + AUICH_CTRL, 0);
    outb(chan + AUICH_CTRL, AUICH_RR);
    for (i = 0; i < 100000 && (inb(chan + AUICH_CTRL) & AUICH_RR); i++)
        io_wait();
}

static void *auich_buffer(void *v, int dir)
{
    struct auich_softc *sc = v;

    return sc->bufs[dir];
}

static void auich_trigger(void *v, int dir)
{
    struct auich_softc *sc = v;
    uint16_t chan = auich_chan(sc, dir);

    auich_halt(sc, dir);
    outl(chan + AUICH_BDBAR, (uint32_t)sc->ring_pa[dir]);
    outb(chan + AUICH_LVI, AUDIO_NBLKS - 1);
    outb(chan + AUICH_CTRL, AUICH_IOCE | AUICH_FEIE | AUICH_RPBM);
}

static unsigned auich_position(void *v, int dir)
{
    struct auich_softc *sc = v;

    return inb(auich_chan(sc, dir) + AUICH_CIV) % AUDIO_NBLKS;
}

static unsigned auich_set_rate(void *v, int dir, unsigned rate)
{
    struct auich_softc *sc = v;

    return ac97_set_rate(&sc->codec, dir, rate);
}

static void auich_set_volume(void *v, int port, unsigned left, unsigned right)
{
    struct auich_softc *sc = v;

    ac97_set_volume(&sc->codec, port, left, right);
}

static void auich_intr(struct trapframe *tf)
{
    struct auich_softc *sc = &auich_sc;
    bool ours = false;
    int dir;

    (void)tf;
    for (dir = 0; dir < AUDIO_NDIRS; dir++) {
        uint16_t chan = auich_chan(sc, dir);
        uint16_t sts = (uint16_t)(chan + (sc->sis ? AUICH_PICB : AUICH_STS));
        uint16_t st = inw(sts) & (AUICH_LVBCI | AUICH_BCIS | AUICH_FIFOE);

        if (!st)
            continue;
        outb(chan + AUICH_LVI, (uint8_t)((inb(chan + AUICH_CIV) + AUDIO_NBLKS - 1) % AUDIO_NBLKS));
        outw(sts, st);
        ours = true;
    }
    if (ours)
        audio_intr();
}

static const struct audio_hw_if auich_hw_if = {
    .set_rate   = auich_set_rate,
    .buffer     = auich_buffer,
    .trigger    = auich_trigger,
    .halt       = auich_halt,
    .position   = auich_position,
    .set_volume = auich_set_volume,
};

static int auich_alloc(struct auich_softc *sc, int dir)
{
    paddr_t ring_pa = pmm_alloc_contig(1);
    paddr_t buf_pa = pmm_alloc_contig(AUDIO_NBLKS * AUDIO_BLKSZ / PAGE_SIZE);
    unsigned i;

    if (!ring_pa || !buf_pa || ring_pa > 0xffffffffUL ||
        buf_pa + AUDIO_NBLKS * AUDIO_BLKSZ > 0xffffffffUL)
        return -1;
    sc->ring_pa[dir] = ring_pa;
    sc->ring[dir] = P2V(ring_pa);
    sc->bufs[dir] = P2V(buf_pa);
    for (i = 0; i < AUDIO_NBLKS; i++) {
        sc->ring[dir][i].base = (uint32_t)(buf_pa + i * AUDIO_BLKSZ);
        sc->ring[dir][i].len = AUICH_IOC | (sc->sis ? AUDIO_BLKSZ : AUDIO_BLKSZ / 2);
    }
    return 0;
}

static const char *auich_match(struct pci_dev *d)
{
    unsigned i;

    if (!pci_find_class(0x040100, d))
        return NULL;
    for (i = 0; i < sizeof(auich_devices) / sizeof(auich_devices[0]); i++)
        if (d->vendor == auich_devices[i].vendor && d->device == auich_devices[i].product)
            return auich_devices[i].name;
    return NULL;
}

void auich_init(void)
{
    struct auich_softc *sc = &auich_sc;
    struct pci_dev d;
    const char *name = auich_match(&d);
    int irq;

    if (!name || audio_present())
        return;
    if (!(d.bar[AUICH_NAMBAR] & 1) || !(d.bar[AUICH_NABMBAR] & 1)) {
        kprintf("auich: no I/O BARs\n");
        return;
    }
    pci_enable_io_master(&d);
    sc->mix = d.bar[AUICH_NAMBAR] & ~3u;
    sc->aud = d.bar[AUICH_NABMBAR] & ~3u;
    sc->sis = d.vendor == 0x1039;

    if (auich_reset_codec(sc) < 0) {
        kprintf("auich: codec not ready\n");
        return;
    }
    if (sc->sis)
        outl(sc->aud + ICH_SIS_NV_CTL, inl(sc->aud + ICH_SIS_NV_CTL) | ICH_SIS_CTL_UNMUTE);
    if (auich_alloc(sc, AUDIO_PLAY) < 0 || auich_alloc(sc, AUDIO_RECORD) < 0) {
        kprintf("auich: no DMA memory below 4 GiB\n");
        return;
    }
    sc->codec.cookie = sc;
    sc->codec.read = auich_read_codec;
    sc->codec.write = auich_write_codec;
    if (ac97_attach(&sc->codec) < 0) {
        kprintf("auich: no AC'97 codec\n");
        return;
    }
    auich_halt(sc, AUDIO_PLAY);
    auich_halt(sc, AUDIO_RECORD);
    if ((irq = pci_enable_intx(&d)) < 0) {
        kprintf("auich: no usable IRQ\n");
        return;
    }
    irq_register(irq, auich_intr);
    audio_attach(&auich_hw_if, sc);
    kprintf("[ok] audio: auich (%s) irq %d%s\n", name, irq, sc->codec.vra ? "" : ", 48 kHz only");
}
