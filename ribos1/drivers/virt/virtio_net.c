/* RibOS 1.0 - virtio network card. */
#include "virt.h"
#include "net.h"

#define F_MAC    (1ULL << 5)
#define F_STATUS (1ULL << 16)
#define NRX 32
#define NTX 16
#define BUF 2048

typedef struct {
    virtio_dev_t *dev;
    virtq_t rx, tx;
    uint8_t *rx_buf[NRX], *tx_buf[NTX];
    bool tx_busy[NTX];
    int hdr_len;
} vnet_t;

static vnet_t vnet;
static netif_t nif;

static void reclaim_tx(void)
{
    uint32_t id, len;
    while (virtq_pop(&vnet.tx, &id, &len))
        if (id < NTX)
            vnet.tx_busy[id] = false;
}

static int vnet_send(netif_t *n, const void *frame, uint16_t len)
{
    if (len + vnet.hdr_len > BUF)
        return -1;
    reclaim_tx();
    int slot = -1;
    for (int i = 0; i < vnet.tx.num && i < NTX; i++)
        if (!vnet.tx_busy[i]) {
            slot = i;
            break;
        }
    if (slot < 0)
        return -1;
    memset(vnet.tx_buf[slot], 0, vnet.hdr_len);
    memcpy(vnet.tx_buf[slot] + vnet.hdr_len, frame, len);
    vnet.tx.desc[slot].addr = (uintptr_t)vnet.tx_buf[slot];
    vnet.tx.desc[slot].len = vnet.hdr_len + len;
    vnet.tx.desc[slot].flags = 0;
    vnet.tx_busy[slot] = true;
    virtq_push(&vnet.tx, slot);
    virtq_notify(vnet.dev, &vnet.tx);
    return 0;
}

static void vnet_poll(netif_t *n)
{
    uint32_t id, len;
    bool any = false;
    while (virtq_pop(&vnet.rx, &id, &len)) {
        if (id < NRX && len > (uint32_t)vnet.hdr_len)
            net_rx(n, vnet.rx_buf[id] + vnet.hdr_len, len - vnet.hdr_len);
        virtq_push(&vnet.rx, id);
        any = true;
    }
    if (any)
        virtq_notify(vnet.dev, &vnet.rx);
    reclaim_tx();
}

static bool vnet_link(netif_t *n)
{
    if (!(vnet.dev->features & F_STATUS))
        return true;
    return virtio_cfg_read8(vnet.dev, 6) & 1;
}

bool virtio_net_init(virtio_dev_t *d)
{
    if (!virtio_start(d, F_MAC | F_STATUS))
        return false;
    vnet.dev = d;
    vnet.hdr_len = d->version >= 2 ? 12 : 10;
    if (!virtq_init(d, &vnet.rx, 0, NRX) || !virtq_init(d, &vnet.tx, 1, NTX))
        return false;
    for (int i = 0; i < vnet.rx.num; i++) {
        vnet.rx_buf[i] = kmalloc_aligned(BUF, 64);
        vnet.rx.desc[i].addr = (uintptr_t)vnet.rx_buf[i];
        vnet.rx.desc[i].len = BUF;
        vnet.rx.desc[i].flags = VQ_DESC_WRITE;
        virtq_push(&vnet.rx, i);
    }
    for (int i = 0; i < vnet.tx.num; i++)
        vnet.tx_buf[i] = kmalloc_aligned(BUF, 64);

    if (d->features & F_MAC) {
        for (int i = 0; i < 6; i++)
            nif.mac[i] = virtio_cfg_read8(d, i);
    } else {
        uint32_t r = rand32();
        uint8_t mac[6] = { 0x02, 0x52, 0x69, r >> 16, r >> 8, r };   /* locally administered */
        memcpy(nif.mac, mac, 6);
    }
    virtio_ready(d);
    virtq_notify(d, &vnet.rx);

    strlcpy(nif.name, "virtio network card", sizeof nif.name);
    nif.send = vnet_send;
    nif.poll = vnet_poll;
    nif.link_up = vnet_link;
    nif.priv = &vnet;
    net_register(&nif);
    return true;
}
