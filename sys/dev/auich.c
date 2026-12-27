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

#define AUICH_NAMBAR        0
#define AUICH_NABMBAR       1

#define AUICH_PCMO          0x10
#define AUICH_BDBAR         (AUICH_PCMO + 0x00)
#define AUICH_CIV           (AUICH_PCMO + 0x04)
#define AUICH_LVI           (AUICH_PCMO + 0x05)
#define AUICH_STS           (AUICH_PCMO + 0x06)
#define   AUICH_DCH         0x01
#define AUICH_PICB          (AUICH_PCMO + 0x08)
#define AUICH_CTRL          (AUICH_PCMO + 0x0b)
#define   AUICH_RR          0x02
#define   AUICH_RPBM        0x01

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

#define AUICH_NBLKS         32

struct auich_dmalist {
    uint32_t base;
    uint32_t len;
};

struct auich_softc {
    uint16_t mix, aud;
    struct auich_dmalist *ring;
    uint8_t *bufs;
    paddr_t ring_pa;
    unsigned tail;
    bool running;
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

static void auich_halt_output(void *v)
{
    struct auich_softc *sc = v;
    int i;

    outb(sc->aud + AUICH_CTRL, 0);
    outb(sc->aud + AUICH_CTRL, AUICH_RR);
    for (i = 0; i < 100000 && (inb(sc->aud + AUICH_CTRL) & AUICH_RR); i++)
        io_wait();
    outl(sc->aud + AUICH_BDBAR, (uint32_t)sc->ring_pa);
    sc->tail = 0;
    sc->running = false;
}

static void *auich_get_block(void *v)
{
    struct auich_softc *sc = v;

    return sc->bufs + sc->tail * AUDIO_BLKSZ;
}

static bool auich_idle(struct auich_softc *sc)
{
    return !sc->running || (inw(sc->aud + (sc->sis ? AUICH_PICB : AUICH_STS)) & AUICH_DCH);
}

static void auich_start_output(void *v, size_t len)
{
    struct auich_softc *sc = v;
    bool idle = auich_idle(sc);

    sc->ring[sc->tail].len = (uint32_t)(sc->sis ? len : len / 2);
    __asm__ volatile("" ::: "memory");
    if (idle)
        outb(sc->aud + AUICH_CTRL, 0);
    outb(sc->aud + AUICH_LVI, (uint8_t)sc->tail);
    if (idle)
        outb(sc->aud + AUICH_CTRL, AUICH_RPBM);
    sc->tail = (sc->tail + 1) % AUICH_NBLKS;
    sc->running = true;
}

static unsigned auich_queued(void *v)
{
    struct auich_softc *sc = v;

    if (auich_idle(sc))
        return 0;
    return (sc->tail - inb(sc->aud + AUICH_CIV)) % AUICH_NBLKS;
}

static unsigned auich_set_rate(void *v, unsigned rate)
{
    struct auich_softc *sc = v;

    return ac97_set_rate(&sc->codec, rate);
}

static void auich_set_volume(void *v, int port, unsigned left, unsigned right)
{
    struct auich_softc *sc = v;

    ac97_set_volume(&sc->codec, port, left, right);
}

static const struct audio_hw_if auich_hw_if = {
    .nblks        = AUICH_NBLKS,
    .set_rate     = auich_set_rate,
    .get_block    = auich_get_block,
    .start_output = auich_start_output,
    .queued       = auich_queued,
    .halt_output  = auich_halt_output,
    .set_volume   = auich_set_volume,
};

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
    paddr_t buf_pa;
    unsigned i;

    if (!name)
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

    sc->ring_pa = pmm_alloc_contig(1);
    buf_pa = pmm_alloc_contig(AUICH_NBLKS * AUDIO_BLKSZ / PAGE_SIZE);
    if (!sc->ring_pa || !buf_pa || sc->ring_pa > 0xffffffffUL ||
        buf_pa + AUICH_NBLKS * AUDIO_BLKSZ > 0xffffffffUL) {
        kprintf("auich: no DMA memory below 4 GiB\n");
        return;
    }
    sc->ring = P2V(sc->ring_pa);
    sc->bufs = P2V(buf_pa);
    for (i = 0; i < AUICH_NBLKS; i++) {
        sc->ring[i].base = (uint32_t)(buf_pa + i * AUDIO_BLKSZ);
        sc->ring[i].len = 0;
    }

    sc->codec.cookie = sc;
    sc->codec.read = auich_read_codec;
    sc->codec.write = auich_write_codec;
    if (ac97_attach(&sc->codec) < 0) {
        kprintf("auich: no AC'97 codec\n");
        return;
    }
    auich_halt_output(sc);
    audio_attach(&auich_hw_if, sc);
    kprintf("[ok] audio: auich (%s)%s\n", name, sc->codec.vra ? "" : ", 48 kHz only");
}
