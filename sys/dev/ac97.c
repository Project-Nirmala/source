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

/*
 * Minimal AC'97 playback for Intel ICH, derived from OpenBSD
 * sys/dev/pci/auich.c (rev 1.120). Fixed 48 kHz, 16-bit stereo, polled.
 */

#include <kern.h>
#include <io.h>
#include <mm.h>
#include <pci.h>
#include <proc.h>
#include <vfs.h>
#include <sys/errno.h>

/* mixer registers (NAMBAR) */
#define AC97_RESET      0x00
#define AC97_MASTER     0x02
#define AC97_PCM_OUT    0x18

/* bus master registers (NABMBAR), PCM out channel */
#define PO_BDBAR        0x10
#define PO_CIV          0x14
#define PO_LVI          0x15
#define PO_CTRL         0x1b
#define   CTRL_RPBM     0x01
#define   CTRL_RR       0x02
#define GCTRL           0x2c
#define   GCTRL_CRESET  0x02
#define GSTS            0x30
#define   GSTS_PCR      0x100

#define NBUF            32
#define BUFSZ           4096

struct bd {
    uint32_t addr;
    uint32_t ctl;       /* length in 16-bit samples */
};

static uint16_t nam, nabm;
static struct bd *ring;
static uint8_t *bufs;
static unsigned tail;

static long ac97_write(struct vnode *vn, uint64_t off, const void *src, size_t n)
{
    const uint8_t *p = src;
    size_t done = 0;

    (void)vn;
    (void)off;
    if (n & 3)
        return -EINVAL;     /* whole stereo frames only */
    while (done < n) {
        size_t len = n - done < BUFSZ ? n - done : BUFSZ;

        /* keep one slot free so full and empty differ */
        while (((tail - inb(nabm + PO_CIV)) & (NBUF - 1)) >= NBUF - 1) {
            if (sig_ready(curproc))
                return done ? (long)done : -EINTR;
            proc_sleep_ticks(1);
        }
        memcpy(bufs + tail * BUFSZ, p + done, len);
        ring[tail].ctl = (uint32_t)(len / 2);
        outb(nabm + PO_LVI, (uint8_t)tail);
        outb(nabm + PO_CTRL, CTRL_RPBM);
        tail = (tail + 1) & (NBUF - 1);
        done += len;
    }
    return (long)done;
}

static const struct vnops ac97_ops = { .write = ac97_write };
static struct vnode ac97_vnode = { .type = VCHR, .ops = &ac97_ops, .name = "audio", .mode = 020660 };

void ac97_init(void)
{
    struct pci_dev d;
    paddr_t ring_pa, buf_pa;
    int i;

    if (!pci_find(0x8086, 0x2415, &d))      /* 82801AA, what QEMU emulates */
        return;
    pci_enable_io_master(&d);
    nam = d.bar[0] & ~3u;
    nabm = d.bar[1] & ~3u;
    if (!nam || !nabm)
        return;

    outl(nabm + GCTRL, GCTRL_CRESET);
    for (i = 0; !(inl(nabm + GSTS) & GSTS_PCR); i++) {
        if (i == 500000) {
            kprintf("ac97: codec not ready\n");
            return;
        }
        io_wait();
    }

    ring_pa = pmm_alloc_contig(1);
    buf_pa = pmm_alloc_contig(NBUF * BUFSZ / PAGE_SIZE);
    if (!ring_pa || !buf_pa || buf_pa + NBUF * BUFSZ > 0xffffffffUL || ring_pa > 0xffffffffUL) {
        kprintf("ac97: no DMA memory below 4 GiB\n");
        return;
    }
    ring = P2V(ring_pa);
    bufs = P2V(buf_pa);
    for (i = 0; i < NBUF; i++) {
        ring[i].addr = (uint32_t)(buf_pa + i * BUFSZ);
        ring[i].ctl = 0;
    }

    outw(nam + AC97_RESET, 0);
    outw(nam + AC97_MASTER, 0x0000);        /* 0 dB, unmuted */
    outw(nam + AC97_PCM_OUT, 0x0808);

    outb(nabm + PO_CTRL, CTRL_RR);
    for (i = 0; (inb(nabm + PO_CTRL) & CTRL_RR) && i < 100000; i++)
        io_wait();
    outl(nabm + PO_BDBAR, (uint32_t)ring_pa);

    devfs_add_chr(&ac97_vnode);
    kprintf("[ok] audio: ac97\n");
}
