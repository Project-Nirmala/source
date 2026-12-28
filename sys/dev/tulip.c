/*-
 * Copyright (c) 1994-1997 Matt Thomas (matt@3am-software.com)
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include <net.h>
#include <pci.h>
#include <io.h>
#include <mm.h>
#include <kern.h>

#define TULIP_VENDOR 0x1011
#define TULIP_21140  0x0009
#define TULIP_21143  0x0019

#define CSR_BUSCTL  0x00
#define CSR_TXSTART 0x08
#define CSR_RXSTART 0x10
#define CSR_RXADDR  0x18
#define CSR_TXADDR  0x20
#define CSR_ISR     0x28
#define CSR_NETCFG  0x30
#define CSR_IMR     0x38
#define CSR_SIO     0x48

/* Register bits and reset/SROM sequences follow OpenBSD de(4). */
#define BUSCTL_RESET        0x00000001u
#define BUSCTL_BURST32      0x00002000u
#define BUSCTL_CACHE_ALIGN8 0x00004000u
#define BUSCTL_READMULTIPLE 0x00200000u

#define PCI_CFDA       0x40
#define CFDA_SLEEP     0x80000000u
#define CFDA_SNOOZE    0x40000000u

#define NETCFG_RX_ON      0x00000002u
#define NETCFG_FULLDUPLEX 0x00000200u
#define NETCFG_TX_ON      0x00002000u
#define NETCFG_PORTSEL    0x00040000u
#define NETCFG_HEARTBEAT  0x00080000u
#define NETCFG_STORENFWD  0x00200000u
#define NETCFG_PCS        0x00800000u
#define NETCFG_SCRAMBLER  0x01000000u
#define NETCFG_MUSTBEONE  0x02000000u

#define SIO_EE_CS        0x0001u
#define SIO_EE_CLK       0x0002u
#define SIO_EE_DATAIN    0x0004u
#define SIO_EE_DATAOUT   0x0008u
#define SIO_EESEL        0x0800u
#define SIO_ROMCTL_READ  0x4000u

#define EE_ADDR_BITS 6
#define EE_WORDS     (1u << EE_ADDR_BITS)

#define STAT_OWN      0x80000000u
#define RXSTAT_ERR    0x00008000u
#define RXSTAT_FIRST  0x00000200u
#define RXSTAT_LAST   0x00000100u
#define CTL_LINK      0x01000000u
#define TXCTL_SETUP   0x08000000u
#define TXCTL_FIRST   0x20000000u
#define TXCTL_LAST    0x40000000u

#define RXN        32
#define TXN        8
#define BUFSZ      2048
#define RXLEN      1536
#define SETUP_LEN  192
#define POLL_LIMIT 2000000u

struct desc {
    uint32_t status;
    uint32_t ctl;
    uint32_t data;
    uint32_t next;
};

static uint16_t io;
static volatile struct desc *rxr, *txr;
static uint8_t *rx_buf[RXN], *tx_buf;
static paddr_t tx_pa;
static unsigned rx_cur, tx_cur;
static bool ready;

static uint32_t rd(unsigned reg)
{
    return inl((uint16_t)(io + reg));
}

static void wr(unsigned reg, uint32_t v)
{
    outl((uint16_t)(io + reg), v);
}

static void delay(unsigned n)
{
    while (n--)
        io_wait();
}

static void ee_out(uint32_t v)
{
    wr(CSR_SIO, SIO_EESEL | SIO_ROMCTL_READ | v);
    delay(4);
}

static void ee_bit(uint32_t bit)
{
    uint32_t v = SIO_EE_CS | (bit ? SIO_EE_DATAIN : 0);

    ee_out(v);
    ee_out(v | SIO_EE_CLK);
    ee_out(v);
}

static uint16_t ee_read(unsigned addr)
{
    uint16_t word = 0;
    int i;

    ee_out(0);
    ee_out(SIO_EE_CS);
    ee_bit(1);
    ee_bit(1);
    ee_bit(0);
    for (i = EE_ADDR_BITS - 1; i >= 0; i--)
        ee_bit((addr >> i) & 1);
    for (i = 15; i >= 0; i--) {
        ee_out(SIO_EE_CS | SIO_EE_CLK);
        if (rd(CSR_SIO) & SIO_EE_DATAOUT)
            word |= (uint16_t)(1u << i);
        ee_out(SIO_EE_CS);
    }
    ee_out(0);
    wr(CSR_SIO, 0);
    return word;
}

static int transmit(uint32_t ctl, size_t len)
{
    volatile struct desc *t = &txr[tx_cur];
    unsigned spins;

    t->data = (uint32_t)tx_pa;
    t->ctl = ctl | CTL_LINK | (uint32_t)len;
    cpu_mfence();
    t->status = STAT_OWN;
    cpu_mfence();
    tx_cur = (tx_cur + 1) % TXN;
    wr(CSR_TXSTART, 0xFFFFFFFFu);
    for (spins = 0; t->status & STAT_OWN; spins++) {
        if (spins > POLL_LIMIT)
            return -1;
        cpu_pause();
    }
    return 0;
}

static int set_filter(const uint8_t mac[6])
{
    uint32_t *f = (uint32_t *)tx_buf;
    unsigned i, j;

    for (i = 0; i < 16; i++)
        for (j = 0; j < 3; j++)
            f[i * 3 + j] = i == 1 ? 0xFFFFu
                : (uint32_t)mac[2 * j] | ((uint32_t)mac[2 * j + 1] << 8);
    return transmit(TXCTL_SETUP, SETUP_LEN);
}

/* ISV format SROMs keep the address at byte 20, older ones at byte 0. */
static void read_mac(uint8_t mac[6])
{
    uint8_t rom[EE_WORDS * 2];
    unsigned i, off = 20;

    for (i = 0; i < EE_WORDS; i++) {
        uint16_t w = ee_read(i);

        rom[2 * i] = (uint8_t)w;
        rom[2 * i + 1] = (uint8_t)(w >> 8);
    }
    for (i = 8; i < 32 && rom[i] == 0xFF; i++)
        ;
    if (i == 32 || !memcmp(rom, rom + 16, 8))
        off = 0;
    memcpy(mac, rom + off, 6);
}

bool tulip_probe(uint8_t mac[6])
{
    struct pci_dev d;
    paddr_t page, pa;
    uint32_t mode, cfda;
    bool is21140;
    unsigned i;

    is21140 = pci_find(TULIP_VENDOR, TULIP_21140, &d);
    if (!is21140 && !pci_find(TULIP_VENDOR, TULIP_21143, &d))
        return false;
    if (!(d.bar[0] & 1))
        return false;
    pci_enable_io_master(&d);
    io = (uint16_t)(d.bar[0] & ~3u);

    if (!is21140) {
        cfda = pci_read32(d.bus, d.dev, d.fn, PCI_CFDA);
        pci_write32(d.bus, d.dev, d.fn, PCI_CFDA, cfda & ~(CFDA_SLEEP | CFDA_SNOOZE));
        delay(11000);
    }

    /* de(4): the port mode must be set in CSR6 before the software reset. */
    mode = NETCFG_MUSTBEONE | NETCFG_STORENFWD | NETCFG_HEARTBEAT;
    if (is21140)
        mode |= NETCFG_PORTSEL | NETCFG_PCS | NETCFG_SCRAMBLER;
    wr(CSR_NETCFG, mode);
    wr(CSR_BUSCTL, BUSCTL_RESET);
    delay(1000);
    wr(CSR_BUSCTL, BUSCTL_BURST32 | BUSCTL_CACHE_ALIGN8 | BUSCTL_READMULTIPLE);
    delay(1000);
    wr(CSR_IMR, 0);

    read_mac(mac);
    if ((mac[0] & 1) || !(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]))
        return false;

    page = pmm_alloc_zero();
    tx_pa = pmm_alloc_zero();
    if (!page || !tx_pa || (page >> 32) || (tx_pa >> 32))
        return false;
    rxr = P2V(page);
    txr = rxr + RXN;
    tx_buf = P2V(tx_pa);

    for (i = 0; i < RXN; i++) {
        pa = pmm_alloc_zero();
        if (!pa || (pa >> 32))
            return false;
        rx_buf[i] = P2V(pa);
        rxr[i].data = (uint32_t)pa;
        rxr[i].next = (uint32_t)(page + ((i + 1) % RXN) * sizeof(struct desc));
        rxr[i].ctl = CTL_LINK | RXLEN;
        rxr[i].status = STAT_OWN;
    }
    for (i = 0; i < TXN; i++)
        txr[i].next = (uint32_t)(page + (RXN + (i + 1) % TXN) * sizeof(struct desc));

    rx_cur = tx_cur = 0;
    wr(CSR_RXADDR, (uint32_t)page);
    wr(CSR_TXADDR, (uint32_t)(page + RXN * sizeof(struct desc)));
    wr(CSR_ISR, 0xFFFFFFFFu);

    mode |= NETCFG_FULLDUPLEX | NETCFG_TX_ON;
    wr(CSR_NETCFG, mode);
    if (set_filter(mac) < 0)
        return false;
    wr(CSR_NETCFG, mode | NETCFG_RX_ON);
    wr(CSR_RXSTART, 0xFFFFFFFFu);

    ready = true;
    return true;
}

int tulip_send(const void *frame, size_t len)
{
    if (!ready || len > RXLEN || (txr[tx_cur].status & STAT_OWN))
        return -1;
    memcpy(tx_buf, frame, len);
    return transmit(TXCTL_FIRST | TXCTL_LAST, len);
}

void tulip_poll(void (*rx)(const uint8_t *, size_t))
{
    unsigned budget = RXN;

    if (!ready)
        return;
    while (budget-- && !(rxr[rx_cur].status & STAT_OWN)) {
        uint32_t st = rxr[rx_cur].status;
        unsigned len = (st >> 16) & 0x3FFFu;

        cpu_mfence();
        if (!(st & RXSTAT_ERR) && (st & (RXSTAT_FIRST | RXSTAT_LAST)) == (RXSTAT_FIRST | RXSTAT_LAST) &&
            len > 4 && len <= RXLEN)
            rx(rx_buf[rx_cur], len - 4);
        cpu_mfence();
        rxr[rx_cur].status = STAT_OWN;
        rx_cur = (rx_cur + 1) % RXN;
        wr(CSR_RXSTART, 0xFFFFFFFFu);
    }
}
