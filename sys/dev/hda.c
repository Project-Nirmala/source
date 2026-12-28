/*	$OpenBSD: azalia.c,v 1.292 2026/04/04 09:01:13 jsg Exp $	*/
/*	$NetBSD: azalia.h,v 1.6 2006/01/16 14:15:26 kent Exp $	*/

/*-
 * Copyright (c) 2005 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by TAMURA Kent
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */


/* ----------------------------------------------------------------
 * High Definition Audio constant values
 * ---------------------------------------------------------------- */

/* High Definition Audio registers */
#include <kern.h>
#include <io.h>
#include <mm.h>
#include <pci.h>
#include <cpu.h>
#include <audio_if.h>
#include <azalia_reg.h>

#define HDA_MMIO_SIZE   0x4000
#define HDA_RING        256
#define HDA_SPINS       100000
#define HDA_MAX_DACS    4
#define HDA_MAX_DEPTH   8
#define HDA_MAX_CONN    32
#define HDA_SD_SIZE     0x20
#define HDA_PCI_TCSEL   0x44
#define INTEL_DEVC      0x78
#define INTEL_NOSNOOP   0x0800u
#define PINCAP_TRIGGER  0x0002u
#define PINCAP_PRESENCE 0x0004u
#define DEV_SPEAKER     1
#define DEV_HEADPHONE   2

#define SD_CTL          0x00
#define SD_CTL2         0x02
#define SD_STS          0x03
#define SD_LPIB         0x04
#define SD_CBL          0x08
#define SD_LVI          0x0c
#define SD_FMT          0x12
#define SD_BDPL         0x18
#define SD_BDPU         0x1c
#define SD_SRST         0x01
#define SD_RUN          0x02
#define SD_IOCE         0x04
#define SD_STS_ALL      0x1c

#define PIN_HP_AMP      0x80
#define PIN_OUT         0x40
#define PIN_IN          0x20
#define PIN_VREF80      0x04

struct hda_bdl {
    uint64_t addr;
    uint32_t len;
    uint32_t flags;
};

struct hda_path {
    unsigned n;
    uint8_t nid[HDA_MAX_DEPTH];
    uint8_t sel[HDA_MAX_DEPTH];
};

struct hda_stream {
    unsigned reg, index, tag, rate_bit;
    struct hda_bdl *bdl;
    uint8_t *buf;
    paddr_t bdl_pa;
};

struct hda_softc {
    volatile uint8_t *regs;
    uint32_t *corb;
    uint64_t *rirb;
    paddr_t corb_pa, rirb_pa;
    unsigned corb_wp, rirb_rp;
    uint8_t codec, afg;
    uint16_t present;
    uint32_t rates;
    struct hda_path out[HDA_MAX_DACS], in;
    unsigned nout;
    uint8_t out_dev[HDA_MAX_DACS], out_ctl[HDA_MAX_DACS];
    uint32_t out_cap[HDA_MAX_DACS];
    bool has_in;
    unsigned vol[AUDIO_NPORTS][2];
    struct hda_stream st[AUDIO_NDIRS];
};

static struct hda_softc hda_sc;

static const unsigned hda_rates[] = {
    8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000,
};
static const uint16_t hda_formats[] = {
    0x0500, 0x4300, 0x0200, 0x4100, 0x0a00, 0x4000, 0x0000, 0x4800, 0x0800,
};

static uint8_t rd1(struct hda_softc *sc, unsigned r)
{
    return *(volatile uint8_t *)(sc->regs + r);
}

static uint16_t rd2(struct hda_softc *sc, unsigned r)
{
    return *(volatile uint16_t *)(sc->regs + r);
}

static uint32_t rd4(struct hda_softc *sc, unsigned r)
{
    return *(volatile uint32_t *)(sc->regs + r);
}

static void wr1(struct hda_softc *sc, unsigned r, uint8_t v)
{
    *(volatile uint8_t *)(sc->regs + r) = v;
}

static void wr2(struct hda_softc *sc, unsigned r, uint16_t v)
{
    *(volatile uint16_t *)(sc->regs + r) = v;
}

static void wr4(struct hda_softc *sc, unsigned r, uint32_t v)
{
    *(volatile uint32_t *)(sc->regs + r) = v;
}

static void hda_delay(unsigned n)
{
    while (n--)
        io_wait();
}

static uint32_t hda_command(struct hda_softc *sc, unsigned nid, uint32_t verb, uint32_t param)
{
    uint32_t cmd = (uint32_t)sc->codec << 28 | nid << 20;
    unsigned i;

    cmd |= verb >= 0x700 ? verb << 8 | (param & 0xff) : verb << 8 | (param & 0xffff);
    sc->corb_wp = (sc->corb_wp + 1) % HDA_RING;
    sc->corb[sc->corb_wp] = cmd;
    __asm__ volatile("" ::: "memory");
    wr2(sc, HDA_CORBWP, (uint16_t)sc->corb_wp);
    for (i = 0; i < HDA_SPINS; i++) {
        if ((rd2(sc, HDA_RIRBWP) & HDA_RIRBWP_RIRBWP) != sc->rirb_rp) {
            sc->rirb_rp = (sc->rirb_rp + 1) % HDA_RING;
            wr1(sc, HDA_RIRBSTS, 0x05);
            return (uint32_t)*(volatile uint64_t *)&sc->rirb[sc->rirb_rp];
        }
        io_wait();
    }
    return 0;
}

static uint32_t hda_param(struct hda_softc *sc, unsigned nid, unsigned param)
{
    return hda_command(sc, nid, CORB_GET_PARAMETER, param);
}

static uint32_t hda_caps(struct hda_softc *sc, unsigned nid)
{
    return hda_param(sc, nid, COP_AUDIO_WIDGET_CAP);
}

static unsigned hda_connections(struct hda_softc *sc, unsigned nid, uint8_t *list)
{
    uint32_t len = hda_param(sc, nid, COP_CONNECTION_LIST_LENGTH);
    bool wide = len & 0x80;
    unsigned per = wide ? 2 : 4, bits = wide ? 16 : 8;
    unsigned i, n = 0, prev = 0, total = len & 0x7f;
    uint32_t resp = 0;

    for (i = 0; i < total; i++) {
        unsigned entry, id;

        if (i % per == 0)
            resp = hda_command(sc, nid, CORB_GET_CONNECTION_LIST_ENTRY, i);
        entry = resp >> (i % per * bits) & ((1u << bits) - 1);
        id = entry & ((1u << (bits - 1)) - 1);
        if ((entry >> (bits - 1)) && prev)
            for (prev++; prev <= id && n < HDA_MAX_CONN; prev++)
                list[n++] = (uint8_t)prev;
        else if (n < HDA_MAX_CONN)
            list[n++] = (uint8_t)id;
        prev = id;
    }
    return n;
}

static bool hda_find(struct hda_softc *sc, struct hda_path *p, unsigned nid, unsigned type,
                     uint32_t pincap)
{
    uint8_t list[HDA_MAX_CONN];
    uint32_t caps = hda_caps(sc, nid);
    unsigned i, n, kind = COP_AWCAP_TYPE(caps);

    p->nid[p->n] = (uint8_t)nid;
    p->sel[p->n] = 0;
    p->n++;
    if (p->n > 1 && kind == type &&
        (!pincap || ((hda_param(sc, nid, COP_PINCAP) & pincap) &&
                     hda_command(sc, nid, CORB_GET_CONFIGURATION_DEFAULT, 0) >> 30 != 1)))
        return true;
    if (p->n < HDA_MAX_DEPTH &&
        (p->n == 1 || kind == COP_AWTYPE_AUDIO_MIXER || kind == COP_AWTYPE_AUDIO_SELECTOR)) {
        n = hda_connections(sc, nid, list);
        for (i = 0; i < n; i++) {
            p->sel[p->n - 1] = (uint8_t)i;
            if (hda_find(sc, p, list[i], type, pincap))
                return true;
        }
    }
    p->n--;
    return false;
}

static void hda_amp(struct hda_softc *sc, unsigned nid, bool output, unsigned index,
                    unsigned left, unsigned right, bool mute)
{
    uint16_t base = (uint16_t)((output ? 0x8000 : 0x4000) | index << 8 | (mute ? 0x80 : 0));

    hda_command(sc, nid, CORB_SET_AMPLIFIER_GAIN_MUTE, base | 0x2000 | (left & 0x7f));
    hda_command(sc, nid, CORB_SET_AMPLIFIER_GAIN_MUTE, base | 0x1000 | (right & 0x7f));
}

static uint32_t hda_ampcap(struct hda_softc *sc, unsigned nid, bool output)
{
    uint32_t caps = hda_caps(sc, nid);
    unsigned param = output ? COP_OUTPUT_AMPCAP : COP_INPUT_AMPCAP;

    if (!(caps & (output ? 0x4u : 0x2u)))
        return 0;
    return hda_param(sc, caps & 0x8 ? nid : sc->afg, param);
}

static void hda_enable_path(struct hda_softc *sc, const struct hda_path *p)
{
    unsigned i;

    for (i = 0; i < p->n; i++) {
        unsigned nid = p->nid[i];
        uint32_t caps = hda_caps(sc, nid);
        unsigned kind = COP_AWCAP_TYPE(caps);

        hda_command(sc, nid, CORB_SET_POWER_STATE, 0);
        if (i + 1 < p->n && kind != COP_AWTYPE_AUDIO_MIXER)
            hda_command(sc, nid, CORB_SET_CONNECTION_SELECT_CONTROL, p->sel[i]);
        if (caps & 0x4) {
            unsigned db0 = hda_ampcap(sc, nid, true) & 0x7f;

            hda_amp(sc, nid, true, 0, db0, db0, false);
        }
        if ((caps & 0x2) && i + 1 < p->n) {
            unsigned db0 = hda_ampcap(sc, nid, false) & 0x7f;

            hda_amp(sc, nid, false, p->sel[i], db0, db0, false);
        }
    }
}

/* Mute the internal speakers while a headphone is plugged in. */
static void hda_jack_sense(struct hda_softc *sc)
{
    bool plugged = false;
    unsigned i, pin;

    for (i = 0; i < sc->nout; i++) {
        if (sc->out_dev[i] != DEV_HEADPHONE || !(sc->out_cap[i] & PINCAP_PRESENCE))
            continue;
        pin = sc->out[i].nid[0];
        if (sc->out_cap[i] & PINCAP_TRIGGER)
            hda_command(sc, pin, CORB_EXECUTE_PIN_SENSE, 0);
        plugged |= hda_command(sc, pin, CORB_GET_PIN_SENSE, 0) >> 31;
    }
    for (i = 0; i < sc->nout; i++)
        if (sc->out_dev[i] == DEV_SPEAKER)
            hda_command(sc, sc->out[i].nid[0], CORB_SET_PIN_WIDGET_CONTROL,
                        plugged ? 0 : sc->out_ctl[i]);
}

static void hda_apply_volume(struct hda_softc *sc)
{
    unsigned i, l, r, nid;
    uint32_t cap;

    l = sc->vol[AUDIO_PORT_MASTER][0] * sc->vol[AUDIO_PORT_PCM][0] / 100;
    r = sc->vol[AUDIO_PORT_MASTER][1] * sc->vol[AUDIO_PORT_PCM][1] / 100;
    for (i = 0; i < sc->nout; i++) {
        nid = sc->out[i].nid[sc->out[i].n - 1];
        cap = hda_ampcap(sc, nid, true);
        if (cap)
            hda_amp(sc, nid, true, 0, (cap & 0x7f) * l / 100, (cap & 0x7f) * r / 100, !l && !r);
    }
    if (!sc->has_in)
        return;
    nid = sc->in.nid[0];
    cap = hda_ampcap(sc, nid, false);
    l = sc->vol[AUDIO_PORT_REC][0];
    r = sc->vol[AUDIO_PORT_REC][1];
    if (cap)
        hda_amp(sc, nid, false, sc->in.sel[0], (cap >> 8 & 0x7f) * l / 100,
                (cap >> 8 & 0x7f) * r / 100, !l && !r);
}

static void hda_set_volume(void *v, int port, unsigned left, unsigned right)
{
    struct hda_softc *sc = v;

    sc->vol[port][0] = left;
    sc->vol[port][1] = right;
    hda_apply_volume(sc);
}

static unsigned hda_set_rate(void *v, int dir, unsigned rate)
{
    struct hda_softc *sc = v;
    unsigned i, best = 6, diff = ~0u;

    for (i = 0; i < sizeof(hda_rates) / sizeof(hda_rates[0]); i++) {
        unsigned d = hda_rates[i] > rate ? hda_rates[i] - rate : rate - hda_rates[i];

        if ((sc->rates & (1u << i)) && d < diff) {
            best = i;
            diff = d;
        }
    }
    sc->st[dir].rate_bit = best;
    return hda_rates[best];
}

static void *hda_buffer(void *v, int dir)
{
    struct hda_softc *sc = v;

    return sc->st[dir].buf;
}

static void hda_halt(void *v, int dir)
{
    struct hda_softc *sc = v;
    unsigned reg = sc->st[dir].reg, i;

    wr1(sc, reg + SD_CTL, 0);
    for (i = 0; i < HDA_SPINS && (rd1(sc, reg + SD_CTL) & SD_RUN); i++)
        io_wait();
    wr1(sc, reg + SD_STS, SD_STS_ALL);
}

static void hda_converter(struct hda_softc *sc, unsigned nid, const struct hda_stream *s)
{
    hda_command(sc, nid, CORB_SET_CONVERTER_FORMAT, hda_formats[s->rate_bit] | 0x11);
    hda_command(sc, nid, CORB_SET_CONVERTER_STREAM_CHANNEL, s->tag << 4);
}

static void hda_trigger(void *v, int dir)
{
    struct hda_softc *sc = v;
    struct hda_stream *s = &sc->st[dir];
    unsigned reg = s->reg, i;

    hda_halt(sc, dir);
    wr1(sc, reg + SD_CTL, SD_SRST);
    for (i = 0; i < HDA_SPINS && !(rd1(sc, reg + SD_CTL) & SD_SRST); i++)
        io_wait();
    wr1(sc, reg + SD_CTL, 0);
    for (i = 0; i < HDA_SPINS && (rd1(sc, reg + SD_CTL) & SD_SRST); i++)
        io_wait();

    wr4(sc, reg + SD_BDPL, (uint32_t)s->bdl_pa);
    wr4(sc, reg + SD_BDPU, 0);
    wr4(sc, reg + SD_CBL, AUDIO_NBLKS * AUDIO_BLKSZ);
    wr2(sc, reg + SD_LVI, AUDIO_NBLKS - 1);
    wr2(sc, reg + SD_FMT, (uint16_t)(hda_formats[s->rate_bit] | 0x11));
    wr1(sc, reg + SD_CTL2, (uint8_t)(s->tag << 4));

    if (dir == AUDIO_PLAY) {
        hda_jack_sense(sc);
        for (i = 0; i < sc->nout; i++)
            hda_converter(sc, sc->out[i].nid[sc->out[i].n - 1], s);
    } else if (sc->has_in)
        hda_converter(sc, sc->in.nid[0], s);

    wr4(sc, HDA_INTCTL, rd4(sc, HDA_INTCTL) | HDA_INTCTL_GIE | 1u << s->index);
    __asm__ volatile("" ::: "memory");
    wr1(sc, reg + SD_CTL, SD_IOCE | SD_RUN);
}

static unsigned hda_position(void *v, int dir)
{
    struct hda_softc *sc = v;

    return rd4(sc, sc->st[dir].reg + SD_LPIB) / AUDIO_BLKSZ % AUDIO_NBLKS;
}

static void hda_intr(struct trapframe *tf)
{
    struct hda_softc *sc = &hda_sc;
    uint32_t sts = rd4(sc, HDA_INTSTS);
    bool ours = false;
    int dir;

    (void)tf;
    for (dir = 0; dir < AUDIO_NDIRS; dir++)
        if (sts & (1u << sc->st[dir].index)) {
            wr1(sc, sc->st[dir].reg + SD_STS, SD_STS_ALL);
            ours = true;
        }
    if (ours)
        audio_intr();
}

static const struct audio_hw_if hda_hw_if = {
    .set_rate   = hda_set_rate,
    .buffer     = hda_buffer,
    .trigger    = hda_trigger,
    .halt       = hda_halt,
    .position   = hda_position,
    .set_volume = hda_set_volume,
};

static paddr_t hda_dma(unsigned pages)
{
    paddr_t pa = pmm_alloc_contig(pages);

    if (!pa || pa + (uint64_t)pages * PAGE_SIZE > 0xffffffffUL)
        return 0;
    memset(P2V(pa), 0, (size_t)pages * PAGE_SIZE);
    return pa;
}

static int hda_controller_init(struct hda_softc *sc)
{
    unsigned i;
    uint16_t present;

    wr4(sc, HDA_INTCTL, 0);
    wr4(sc, HDA_GCTL, rd4(sc, HDA_GCTL) & ~HDA_GCTL_CRST);
    for (i = 0; i < HDA_SPINS && (rd4(sc, HDA_GCTL) & HDA_GCTL_CRST); i++)
        io_wait();
    hda_delay(1000);
    wr4(sc, HDA_GCTL, rd4(sc, HDA_GCTL) | HDA_GCTL_CRST);
    for (i = 0; i < HDA_SPINS && !(rd4(sc, HDA_GCTL) & HDA_GCTL_CRST); i++)
        io_wait();
    if (!(rd4(sc, HDA_GCTL) & HDA_GCTL_CRST))
        return -1;
    hda_delay(2000);
    present = rd2(sc, HDA_STATESTS) & HDA_STATESTS_SDIWAKE;
    if (!present)
        return -1;
    sc->present = present;

    wr1(sc, HDA_CORBCTL, 0);
    wr1(sc, HDA_RIRBCTL, 0);
    wr4(sc, HDA_CORBLBASE, (uint32_t)sc->corb_pa);
    wr4(sc, HDA_CORBUBASE, 0);
    wr1(sc, HDA_CORBSIZE, HDA_CORBSIZE_CORBSIZE_256);
    wr2(sc, HDA_CORBRP, HDA_CORBRP_CORBRPRST);
    for (i = 0; i < 1000 && !(rd2(sc, HDA_CORBRP) & HDA_CORBRP_CORBRPRST); i++)
        io_wait();
    wr2(sc, HDA_CORBRP, 0);
    for (i = 0; i < 1000 && (rd2(sc, HDA_CORBRP) & HDA_CORBRP_CORBRPRST); i++)
        io_wait();
    wr2(sc, HDA_CORBWP, 0);
    wr4(sc, HDA_RIRBLBASE, (uint32_t)sc->rirb_pa);
    wr4(sc, HDA_RIRBUBASE, 0);
    wr1(sc, HDA_RIRBSIZE, HDA_RIRBSIZE_RIRBSIZE_256);
    wr2(sc, HDA_RIRBWP, HDA_RIRBWP_RIRBWPRST);
    wr2(sc, HDA_RINTCNT, 1);
    wr1(sc, HDA_CORBCTL, HDA_CORBCTL_CORBRUN);
    wr1(sc, HDA_RIRBCTL, HDA_RIRBCTL_RIRBDMAEN | HDA_RIRBCTL_RINTCTL);
    return 0;
}

static int hda_codec_init(struct hda_softc *sc)
{
    uint32_t sub = hda_param(sc, CORB_NID_ROOT, COP_SUBORDINATE_NODE_COUNT);
    unsigned nid, first, count, prio;

    first = COP_START_NID(sub);
    count = COP_NSUBNODES(sub);
    for (nid = first; nid < first + count; nid++)
        if (COP_FTYPE(hda_param(sc, nid, COP_FUNCTION_GROUP_TYPE)) == COP_FTYPE_AUDIO)
            break;
    if (nid >= first + count)
        return -1;
    sc->afg = (uint8_t)nid;
    hda_command(sc, sc->afg, CORB_SET_POWER_STATE, 0);
    hda_delay(1000);
    sc->rates = hda_param(sc, sc->afg, COP_STREAM_FORMATS) & 1 ?
                hda_param(sc, sc->afg, COP_PCM) : 0;
    if (!sc->rates)
        sc->rates = 1u << 6;

    sub = hda_param(sc, sc->afg, COP_SUBORDINATE_NODE_COUNT);
    first = COP_START_NID(sub);
    count = COP_NSUBNODES(sub);
    for (nid = first; nid < first + count; nid++) {
        uint32_t cfg, pincap, dev;
        struct hda_path *p = &sc->out[sc->nout];

        if (COP_AWCAP_TYPE(hda_caps(sc, nid)) != COP_AWTYPE_PIN_COMPLEX || sc->nout == HDA_MAX_DACS)
            continue;
        pincap = hda_param(sc, nid, COP_PINCAP);
        cfg = hda_command(sc, nid, CORB_GET_CONFIGURATION_DEFAULT, 0);
        dev = cfg >> 20 & 0xf;
        if (!(pincap & 0x10) || cfg >> 30 == 1 || dev > 2)
            continue;
        p->n = 0;
        if (!hda_find(sc, p, nid, COP_AWTYPE_AUDIO_OUTPUT, 0))
            continue;
        sc->out_dev[sc->nout] = (uint8_t)dev;
        sc->out_cap[sc->nout] = pincap;
        sc->out_ctl[sc->nout] = PIN_OUT | ((pincap & 0x8) && dev == DEV_HEADPHONE ? PIN_HP_AMP : 0);
        hda_enable_path(sc, p);
        hda_command(sc, nid, CORB_SET_PIN_WIDGET_CONTROL, sc->out_ctl[sc->nout]);
        sc->nout++;
        if (pincap & 0x10000)
            hda_command(sc, nid, CORB_SET_EAPD_BTL_ENABLE, 0x02);
    }

    for (prio = 0; prio < 3 && !sc->has_in; prio++) {
        static const uint32_t wanted[] = { 0xa, 0x8, 0xf };

        for (nid = first; nid < first + count && !sc->has_in; nid++) {
            unsigned i, n, pin;
            uint8_t list[HDA_MAX_CONN];

            if (COP_AWCAP_TYPE(hda_caps(sc, nid)) != COP_AWTYPE_AUDIO_INPUT)
                continue;
            n = hda_connections(sc, nid, list);
            for (i = 0; i < n && !sc->has_in; i++) {
                sc->in.nid[0] = (uint8_t)nid;
                sc->in.sel[0] = (uint8_t)i;
                sc->in.n = 1;
                if (COP_AWCAP_TYPE(hda_caps(sc, list[i])) == COP_AWTYPE_PIN_COMPLEX) {
                    sc->in.nid[1] = list[i];
                    sc->in.n = 2;
                } else if (!hda_find(sc, &sc->in, list[i], COP_AWTYPE_PIN_COMPLEX, 0x20)) {
                    continue;
                }
                pin = sc->in.nid[sc->in.n - 1];
                if (!(hda_param(sc, pin, COP_PINCAP) & 0x20) ||
                    (hda_command(sc, pin, CORB_GET_CONFIGURATION_DEFAULT, 0) >> 20 & 0xf) != wanted[prio])
                    continue;
                sc->has_in = true;
                hda_enable_path(sc, &sc->in);
                hda_command(sc, pin, CORB_SET_PIN_WIDGET_CONTROL,
                            PIN_IN | (hda_param(sc, pin, COP_PINCAP) & 0x1000 ? PIN_VREF80 : 0));
            }
        }
    }
    return sc->nout ? 0 : -1;
}

/* Codec 0 may be HDMI only, so take the first one with an analog output. */
static int hda_find_codec(struct hda_softc *sc)
{
    for (sc->codec = 0; sc->codec < 15; sc->codec++) {
        if (!(sc->present & (1u << sc->codec)))
            continue;
        sc->nout = 0;
        sc->has_in = false;
        if (!hda_codec_init(sc))
            return 0;
    }
    return -1;
}

void hda_init(void)
{
    struct hda_softc *sc = &hda_sc;
    struct pci_dev d;
    uint64_t bar;
    unsigned dir, i, iss;
    uint16_t gcap;
    int irq;

    if (!pci_find_class(0x040300, &d) || audio_present())
        return;
    bar = d.bar[0] & ~0xfu;
    if ((d.bar[0] & 0x6) == 0x4)
        bar |= (uint64_t)d.bar[1] << 32;
    if (!bar)
        return;
    pci_enable_mem_master(&d);
    pci_write32(d.bus, d.dev, d.fn, HDA_PCI_TCSEL,
                pci_read32(d.bus, d.dev, d.fn, HDA_PCI_TCSEL) & ~0x7u);
    if (d.vendor == 0x8086)
        pci_write32(d.bus, d.dev, d.fn, INTEL_DEVC,
                    pci_read32(d.bus, d.dev, d.fn, INTEL_DEVC) & ~INTEL_NOSNOOP);
    sc->regs = vmm_map_mmio(bar, HDA_MMIO_SIZE);
    sc->corb_pa = hda_dma(1);
    sc->rirb_pa = hda_dma(1);
    if (!sc->regs || !sc->corb_pa || !sc->rirb_pa)
        return;
    sc->corb = P2V(sc->corb_pa);
    sc->rirb = P2V(sc->rirb_pa);
    if (hda_controller_init(sc) < 0 || hda_find_codec(sc) < 0) {
        kprintf("hda: no usable codec\n");
        return;
    }
    gcap = rd2(sc, HDA_GCAP);
    iss = HDA_GCAP_ISS(gcap);
    if (!iss || !HDA_GCAP_OSS(gcap))
        return;
    for (dir = 0; dir < AUDIO_NDIRS; dir++) {
        struct hda_stream *s = &sc->st[dir];
        paddr_t buf_pa = hda_dma(AUDIO_NBLKS * AUDIO_BLKSZ / PAGE_SIZE);

        s->bdl_pa = hda_dma(1);
        if (!buf_pa || !s->bdl_pa)
            return;
        s->index = dir == AUDIO_PLAY ? iss : 0;
        s->reg = HDA_SD_BASE + s->index * HDA_SD_SIZE;
        s->tag = dir + 1;
        s->rate_bit = 6;
        s->buf = P2V(buf_pa);
        s->bdl = P2V(s->bdl_pa);
        for (i = 0; i < AUDIO_NBLKS; i++) {
            s->bdl[i].addr = buf_pa + i * AUDIO_BLKSZ;
            s->bdl[i].len = AUDIO_BLKSZ;
            s->bdl[i].flags = 1;
        }
    }
    if ((irq = pci_enable_intx(&d)) < 0) {
        kprintf("hda: no usable IRQ\n");
        return;
    }
    irq_register(irq, hda_intr);
    audio_attach(&hda_hw_if, sc);
    kprintf("[ok] audio: hda %04x:%04x irq %d, %u out, %s\n", d.vendor, d.device, irq, sc->nout,
            sc->has_in ? "record" : "no record");
}
