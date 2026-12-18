#include <net.h>
#include <pci.h>
#include <io.h>
#include <mm.h>
#include <kern.h>

#define PCNET_VENDOR 0x1022
#define PCNET_DEVICE 0x2000

#define IO_APROM 0x00
#define IO_RDP   0x10
#define IO_RAP   0x12
#define IO_RESET 0x14
#define IO_BDP   0x16

#define CSR0_INIT  0x0001u
#define CSR0_STRT  0x0002u
#define CSR0_STOP  0x0004u
#define CSR0_TDMD  0x0008u
#define CSR0_IDON  0x0100u
#define CSR0_CLEAR 0x7F00u

#define RXN        16
#define TXN        8
#define RX_LOG     4
#define TX_LOG     3
#define BUFSZ      2048
#define POLL_LIMIT 2000000u

#define DESC_OWN 0x8000u
#define DESC_ERR 0x4000u
#define DESC_STP 0x0200u
#define DESC_ENP 0x0100u

#define RX_OFF   0x100
#define TX_OFF   0x200

struct init_block {
    uint16_t mode;
    uint16_t tlen_rlen;
    uint8_t  padr[6];
    uint16_t reserved;
    uint8_t  ladrf[8];
    uint32_t rdra;
    uint32_t tdra;
};

struct rxd {
    uint32_t base;
    uint16_t buf_len;
    uint16_t status;
    uint32_t msg_len;
    uint32_t reserved;
};

struct txd {
    uint32_t base;
    uint16_t len;
    uint16_t status;
    uint32_t misc;
    uint32_t reserved;
};

static uint16_t io;
static volatile struct rxd *rxr;
static volatile struct txd *txr;
static uint8_t *rx_buf[RXN], *tx_buf;
static paddr_t tx_pa;
static unsigned rx_cur, tx_cur;
static bool ready;

static uint32_t csr_rd(unsigned n)
{
    outw(io + IO_RAP, (uint16_t)n);
    return inw(io + IO_RDP);
}

static void csr_wr(unsigned n, uint32_t v)
{
    outw(io + IO_RAP, (uint16_t)n);
    outw(io + IO_RDP, (uint16_t)v);
}

static uint32_t bcr_rd(unsigned n)
{
    outw(io + IO_RAP, (uint16_t)n);
    return inw(io + IO_BDP);
}

static void bcr_wr(unsigned n, uint32_t v)
{
    outw(io + IO_RAP, (uint16_t)n);
    outw(io + IO_BDP, (uint16_t)v);
}

bool pcnet_probe(uint8_t mac[6])
{
    struct pci_dev d;
    struct init_block *ib;
    paddr_t page, pa;
    unsigned i;

    if (!pci_find(PCNET_VENDOR, PCNET_DEVICE, &d) || !(d.bar[0] & 1))
        return false;
    pci_enable_io_master(&d);
    io = (uint16_t)(d.bar[0] & ~3u);

    (void)inw(io + IO_RESET);
    for (i = 0; i < 1000; i++)
        io_wait();
    outw(io + IO_RESET, 0);
    if ((csr_rd(0) & CSR0_STOP) == 0)
        return false;

    for (i = 0; i < 6; i++)
        mac[i] = inb(io + IO_APROM + i);

    bcr_wr(20, 2);
    bcr_wr(2, bcr_rd(2) | 2);

    page = pmm_alloc_zero();
    tx_pa = pmm_alloc_zero();
    if (!page || !tx_pa || (page >> 32) || (tx_pa >> 32))
        return false;
    ib = P2V(page);
    rxr = (volatile struct rxd *)((uint8_t *)P2V(page) + RX_OFF);
    txr = (volatile struct txd *)((uint8_t *)P2V(page) + TX_OFF);
    tx_buf = P2V(tx_pa);

    for (i = 0; i < RXN; i++) {
        pa = pmm_alloc_zero();
        if (!pa || (pa >> 32))
            return false;
        rx_buf[i] = P2V(pa);
        rxr[i].base = (uint32_t)pa;
        rxr[i].buf_len = (uint16_t)(-(int)BUFSZ);
        rxr[i].status = DESC_OWN;
    }
    for (i = 0; i < TXN; i++) {
        txr[i].base = (uint32_t)tx_pa;
        txr[i].status = 0;
    }

    ib->mode = 0;
    ib->tlen_rlen = (uint16_t)((TX_LOG << 12) | (RX_LOG << 4));
    memcpy(ib->padr, mac, 6);
    memset(ib->ladrf, 0, sizeof(ib->ladrf));
    ib->rdra = (uint32_t)(page + RX_OFF);
    ib->tdra = (uint32_t)(page + TX_OFF);

    csr_wr(1, (uint32_t)page & 0xFFFFu);
    csr_wr(2, (uint32_t)page >> 16);
    csr_wr(4, 0x0915);
    csr_wr(0, CSR0_INIT);
    for (i = 0; i < POLL_LIMIT && !(csr_rd(0) & CSR0_IDON); i++)
        cpu_pause();
    if (i == POLL_LIMIT)
        return false;
    csr_wr(0, CSR0_IDON);
    csr_wr(0, CSR0_STRT);

    rx_cur = tx_cur = 0;
    ready = true;
    return true;
}

int pcnet_send(const void *frame, size_t len)
{
    volatile struct txd *t;
    unsigned spins;

    if (!ready || len > BUFSZ)
        return -1;
    t = &txr[tx_cur];
    for (spins = 0; t->status & DESC_OWN; spins++) {
        if (spins > POLL_LIMIT)
            return -1;
        cpu_pause();
    }
    memcpy(tx_buf, frame, len);
    t->len = (uint16_t)(-(int)len);
    t->misc = 0;
    cpu_mfence();
    t->status = DESC_OWN | DESC_STP | DESC_ENP;
    cpu_mfence();
    tx_cur = (tx_cur + 1) % TXN;
    csr_wr(0, CSR0_TDMD);
    for (spins = 0; t->status & DESC_OWN; spins++) {
        if (spins > POLL_LIMIT)
            return -1;
        cpu_pause();
    }
    return 0;
}

void pcnet_poll(void (*rx)(const uint8_t *, size_t))
{
    uint32_t csr0;

    if (!ready)
        return;
    csr0 = csr_rd(0);
    if (csr0 & CSR0_CLEAR)
        csr_wr(0, csr0 & CSR0_CLEAR);
    while (!(rxr[rx_cur].status & DESC_OWN)) {
        uint16_t st = rxr[rx_cur].status;
        unsigned len = rxr[rx_cur].msg_len & 0xFFFu;

        cpu_mfence();
        if (!(st & DESC_ERR) && (st & (DESC_STP | DESC_ENP)) == (DESC_STP | DESC_ENP) &&
            len > 4 && len - 4 <= BUFSZ)
            rx(rx_buf[rx_cur], len - 4);
        rxr[rx_cur].msg_len = 0;
        cpu_mfence();
        rxr[rx_cur].status = DESC_OWN;
        rx_cur = (rx_cur + 1) % RXN;
    }
}
