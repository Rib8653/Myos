/* RibOS 1.0 - Intel PRO/1000 (8254x "e1000") network driver.
 * This is QEMU's default network card and also what VirtualBox and VMware
 * emulate. We use legacy descriptors and poll the rings from the main loop. */
#include "pc.h"
#include "net.h"

#define REG_CTRL   0x0000
#define REG_STATUS 0x0008
#define REG_EERD   0x0014
#define REG_ICR    0x00C0
#define REG_IMC    0x00D8
#define REG_RCTL   0x0100
#define REG_TCTL   0x0400
#define REG_TIPG   0x0410
#define REG_RDBAL  0x2800
#define REG_RDBAH  0x2804
#define REG_RDLEN  0x2808
#define REG_RDH    0x2810
#define REG_RDT    0x2818
#define REG_TDBAL  0x3800
#define REG_TDBAH  0x3804
#define REG_TDLEN  0x3808
#define REG_TDH    0x3810
#define REG_TDT    0x3818
#define REG_MTA    0x5200
#define REG_RAL    0x5400
#define REG_RAH    0x5404

#define NUM_RX 32
#define NUM_TX 16
#define BUF_SIZE 2048

typedef struct {
    uint64_t addr;
    uint16_t length, checksum;
    uint8_t  status, errors;
    uint16_t special;
} __attribute__((packed)) rx_desc_t;

typedef struct {
    uint64_t addr;
    uint16_t length;
    uint8_t  cso, cmd, status, css;
    uint16_t special;
} __attribute__((packed)) tx_desc_t;

typedef struct {
    volatile uint8_t *mmio;
    rx_desc_t *rx;
    tx_desc_t *tx;
    uint8_t *rx_buf[NUM_RX], *tx_buf[NUM_TX];
    int rx_cur, tx_cur;
} e1000_t;

static e1000_t card;
static netif_t nif;

static inline uint32_t rd(uint32_t reg) { return *(volatile uint32_t *)(card.mmio + reg); }
static inline void wr(uint32_t reg, uint32_t v) { *(volatile uint32_t *)(card.mmio + reg) = v; }

static uint16_t eeprom_read(uint8_t addr)
{
    wr(REG_EERD, ((uint32_t)addr << 8) | 1);
    for (int i = 0; i < 100000; i++) {
        uint32_t v = rd(REG_EERD);
        if (v & (1 << 4))
            return v >> 16;
    }
    return 0;
}

static int e1000_send(netif_t *n, const void *frame, uint16_t len)
{
    if (len > BUF_SIZE)
        return -1;
    int i = card.tx_cur;
    tx_desc_t *d = &card.tx[i];
    for (int t = 0; t < 1000000 && !(d->status & 1); t++)
        ;   /* wait for the descriptor to be free */
    memcpy(card.tx_buf[i], frame, len);
    if (len < 60) {
        memset(card.tx_buf[i] + len, 0, 60 - len);
        len = 60;
    }
    d->addr = (uint32_t)card.tx_buf[i];
    d->length = len;
    d->cmd = 0x01 | 0x02 | 0x08;    /* EOP, insert FCS, report status */
    d->status = 0;
    card.tx_cur = (i + 1) % NUM_TX;
    wr(REG_TDT, card.tx_cur);
    return 0;
}

static void e1000_poll(netif_t *n)
{
    for (int budget = 0; budget < NUM_RX; budget++) {
        rx_desc_t *d = &card.rx[card.rx_cur];
        if (!(d->status & 1))
            break;
        if ((d->status & 2) && !d->errors)          /* end of packet, no errors */
            net_rx(n, card.rx_buf[card.rx_cur], d->length);
        else
            n->rx_dropped++;
        d->status = 0;
        wr(REG_RDT, card.rx_cur);
        card.rx_cur = (card.rx_cur + 1) % NUM_RX;
    }
    rd(REG_ICR);    /* clear any pending causes */
}

static bool e1000_link(netif_t *n) { return rd(REG_STATUS) & 2; }

bool e1000_probe(void)
{
    static const uint16_t ids[] = { 0x100E, 0x100F, 0x1004, 0x10D3, 0x10F5, 0x153A };
    pci_dev_t *pci = NULL;
    for (size_t i = 0; i < ARRAY_SIZE(ids) && !pci; i++)
        pci = pci_find(0x8086, ids[i]);
    if (!pci)
        return false;

    pci_enable_bus_master(pci);
    card.mmio = (volatile uint8_t *)(pci->bar[0] & 0xFFFFFFF0);

    wr(REG_IMC, 0xFFFFFFFF);
    wr(REG_CTRL, rd(REG_CTRL) | (1u << 26));        /* device reset */
    for (int i = 0; i < 100000 && (rd(REG_CTRL) & (1u << 26)); i++)
        ;
    timer_sleep(10);
    wr(REG_IMC, 0xFFFFFFFF);                        /* polled: no interrupts */
    rd(REG_ICR);
    uint32_t ctrl = rd(REG_CTRL);
    ctrl |= (1 << 6) | (1 << 5);                    /* set link up, auto speed */
    ctrl &= ~((1u << 3) | (1u << 31) | (1u << 7));  /* no link reset, PHY reset, ILOS */
    wr(REG_CTRL, ctrl);

    uint32_t ral = rd(REG_RAL), rah = rd(REG_RAH);
    if (rah & (1u << 31)) {
        for (int i = 0; i < 4; i++)
            nif.mac[i] = ral >> (i * 8);
        nif.mac[4] = rah;
        nif.mac[5] = rah >> 8;
    } else {
        for (int i = 0; i < 3; i++) {
            uint16_t w = eeprom_read(i);
            nif.mac[i * 2] = w & 0xFF;
            nif.mac[i * 2 + 1] = w >> 8;
        }
        wr(REG_RAL, nif.mac[0] | nif.mac[1] << 8 | nif.mac[2] << 16 | (uint32_t)nif.mac[3] << 24);
        wr(REG_RAH, nif.mac[4] | nif.mac[5] << 8 | (1u << 31));
    }
    for (int i = 0; i < 128; i++)
        wr(REG_MTA + i * 4, 0);

    card.rx = kmalloc_aligned(sizeof(rx_desc_t) * NUM_RX, 128);
    card.tx = kmalloc_aligned(sizeof(tx_desc_t) * NUM_TX, 128);
    memset(card.rx, 0, sizeof(rx_desc_t) * NUM_RX);
    memset(card.tx, 0, sizeof(tx_desc_t) * NUM_TX);
    for (int i = 0; i < NUM_RX; i++) {
        card.rx_buf[i] = kmalloc_aligned(BUF_SIZE, 16);
        card.rx[i].addr = (uint32_t)card.rx_buf[i];
    }
    for (int i = 0; i < NUM_TX; i++) {
        card.tx_buf[i] = kmalloc_aligned(BUF_SIZE, 16);
        card.tx[i].status = 1;      /* descriptor done = free */
    }

    wr(REG_RDBAL, (uint32_t)card.rx);
    wr(REG_RDBAH, 0);
    wr(REG_RDLEN, sizeof(rx_desc_t) * NUM_RX);
    wr(REG_RDH, 0);
    wr(REG_RDT, NUM_RX - 1);
    card.rx_cur = 0;
    /* enable, broadcast accept, 2 KiB buffers, strip CRC */
    wr(REG_RCTL, (1 << 1) | (1 << 15) | (1 << 26));

    wr(REG_TDBAL, (uint32_t)card.tx);
    wr(REG_TDBAH, 0);
    wr(REG_TDLEN, sizeof(tx_desc_t) * NUM_TX);
    wr(REG_TDH, 0);
    wr(REG_TDT, 0);
    card.tx_cur = 0;
    /* enable, pad short packets, collision threshold/distance */
    wr(REG_TCTL, (1 << 1) | (1 << 3) | (0x0F << 4) | (0x40 << 12));
    wr(REG_TIPG, 10 | (8 << 10) | (6 << 20));

    ksnprintf(nif.name, sizeof nif.name, "%s", pci_device_name(pci));
    nif.send = e1000_send;
    nif.poll = e1000_poll;
    nif.link_up = e1000_link;
    nif.priv = &card;
    net_register(&nif);
    return true;
}
