/* RibOS 1.0 - Realtek RTL8139 network driver (polled). */
#include "pc.h"
#include "net.h"

#define RX_BUF_LEN 8192
#define REG_IDR0    0x00
#define REG_TSD0    0x10
#define REG_TSAD0   0x20
#define REG_RBSTART 0x30
#define REG_CR      0x37
#define REG_CAPR    0x38
#define REG_IMR     0x3C
#define REG_ISR     0x3E
#define REG_TCR     0x40
#define REG_RCR     0x44
#define REG_CONFIG1 0x52
#define REG_MSR     0x58

typedef struct {
    uint16_t io;
    uint8_t *rx_buf;
    uint8_t *tx_buf[4];
    int tx_cur;
    bool tx_used[4];
    uint32_t rx_off;
} rtl_t;

static rtl_t card;
static netif_t nif;

static int rtl_send(netif_t *n, const void *frame, uint16_t len)
{
    if (len > 1792)
        return -1;
    int i = card.tx_cur;
    uint16_t tsd = card.io + REG_TSD0 + i * 4;
    /* wait until the previous use of this slot is owned by us again */
    for (int t = 0; card.tx_used[i] && t < 1000000 && !(inl(tsd) & (1 << 13)); t++)
        ;
    card.tx_used[i] = true;
    memcpy(card.tx_buf[i], frame, len);
    if (len < 60) {
        memset(card.tx_buf[i] + len, 0, 60 - len);
        len = 60;
    }
    outl(card.io + REG_TSAD0 + i * 4, (uint32_t)card.tx_buf[i]);
    outl(tsd, len);                 /* clears OWN: transmission starts */
    card.tx_cur = (i + 1) % 4;
    return 0;
}

static void rtl_poll(netif_t *n)
{
    for (int budget = 0; budget < 64; budget++) {
        if (inb(card.io + REG_CR) & 0x01)    /* buffer empty */
            break;
        uint8_t *p = card.rx_buf + card.rx_off;
        uint16_t status = p[0] | (p[1] << 8);
        uint16_t len = p[2] | (p[3] << 8);
        if (!(status & 1) || len < 4 || len > 1792) {
            /* corrupted ring: reset the receiver */
            n->rx_dropped++;
            outb(card.io + REG_CR, 0x04);
            card.rx_off = 0;
            outl(card.io + REG_RBSTART, (uint32_t)card.rx_buf);
            outb(card.io + REG_CR, 0x0C);
            break;
        }
        net_rx(n, p + 4, len - 4);   /* strip CRC */
        card.rx_off = (card.rx_off + len + 4 + 3) & ~3u;
        card.rx_off %= RX_BUF_LEN;
        outw(card.io + REG_CAPR, (uint16_t)(card.rx_off - 16));
    }
    outw(card.io + REG_ISR, 0xFFFF);
}

static bool rtl_link(netif_t *n) { return !(inb(card.io + REG_MSR) & 0x04); }

bool rtl8139_probe(void)
{
    pci_dev_t *pci = pci_find(0x10EC, 0x8139);
    if (!pci)
        return false;
    pci_enable_bus_master(pci);
    card.io = pci->bar[0] & 0xFFFC;

    outb(card.io + REG_CONFIG1, 0x00);         /* power on */
    outb(card.io + REG_CR, 0x10);              /* software reset */
    for (int i = 0; i < 100000 && (inb(card.io + REG_CR) & 0x10); i++)
        ;

    card.rx_buf = kmalloc_aligned(RX_BUF_LEN + 16 + 1536, 16);
    memset(card.rx_buf, 0, RX_BUF_LEN + 16 + 1536);
    for (int i = 0; i < 4; i++)
        card.tx_buf[i] = kmalloc_aligned(1792, 16);
    outl(card.io + REG_RBSTART, (uint32_t)card.rx_buf);
    outw(card.io + REG_IMR, 0x0000);           /* polled */
    /* accept broadcast + multicast + our MAC, WRAP mode, 8K ring */
    outl(card.io + REG_RCR, 0x0E | (1 << 7));
    outl(card.io + REG_TCR, 0x03000700);
    outb(card.io + REG_CR, 0x0C);              /* RX + TX enable */
    card.rx_off = 0;
    card.tx_cur = 0;

    for (int i = 0; i < 6; i++)
        nif.mac[i] = inb(card.io + REG_IDR0 + i);

    strlcpy(nif.name, "Realtek RTL8139", sizeof nif.name);
    nif.send = rtl_send;
    nif.poll = rtl_poll;
    nif.link_up = rtl_link;
    nif.priv = &card;
    net_register(&nif);
    return true;
}
