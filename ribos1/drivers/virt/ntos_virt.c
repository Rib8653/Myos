/* RibOS - what arm64 "virt" machines add to the kernel's exports for .sys
 * drivers (see kernel/ntos.c and win32/ddk/ntddk.h): virtio devices that no
 * built-in driver handles, and RibOS's network stack. */
#include "virt.h"
#include "net.h"
#include "ntos.h"

#define MAX_CLAIMED 8
static virtio_dev_t *claimed[MAX_CLAIMED];
static int nclaimed;

static bool is_claimed(virtio_dev_t *d)
{
    for (int i = 0; i < nclaimed; i++)
        if (claimed[i] == d)
            return true;
    return false;
}

/* only kinds of device the kernel has no built-in driver for */
static virtio_dev_t *RibVirtioFindDevice(uint32_t id, uint32_t index)
{
    if (id == VIRTIO_ID_BLOCK || id == VIRTIO_ID_GPU || id == VIRTIO_ID_INPUT)
        return NULL;
    for (int i = 0; i < virtio_device_count(); i++) {
        virtio_dev_t *d = virtio_device(i);
        if (d->id == id && !is_claimed(d) && index-- == 0)
            return d;
    }
    return NULL;
}

static bool RibVirtioStart(virtio_dev_t *d, uint64_t features)
{
    if (is_claimed(d) || nclaimed == MAX_CLAIMED)
        return false;
    claimed[nclaimed++] = d;
    return virtio_start(d, features);
}

static uint64_t RibVirtioFeatures(virtio_dev_t *d) { return d->features; }
static uint32_t RibVirtioVersion(virtio_dev_t *d) { return d->version; }
static uint8_t RibVirtioReadConfig8(virtio_dev_t *d, uint32_t off) { return virtio_cfg_read8(d, off); }
static void RibVirtioReady(virtio_dev_t *d) { virtio_ready(d); }

static virtq_t *RibVirtqCreate(virtio_dev_t *d, uint16_t index, uint16_t num)
{
    virtq_t *q = kzalloc(sizeof *q);
    if (q && !virtq_init(d, q, index, num)) {
        kfree(q);
        return NULL;
    }
    return q;
}

static uint16_t RibVirtqSize(virtq_t *q) { return q->num; }

static void RibVirtqSetBuffer(virtq_t *q, uint16_t slot, void *buf, uint32_t len, bool device_writes)
{
    if (slot >= q->num)
        return;
    q->desc[slot].addr = (uintptr_t)buf;
    q->desc[slot].len = len;
    q->desc[slot].flags = device_writes ? VQ_DESC_WRITE : 0;
}

static void RibVirtqPush(virtq_t *q, uint16_t slot) { virtq_push(q, slot); }
static bool RibVirtqPop(virtq_t *q, uint32_t *slot, uint32_t *len) { return virtq_pop(q, slot, len); }
static void RibVirtqNotify(virtio_dev_t *d, virtq_t *q) { virtq_notify(d, q); }

/* ---- network cards: a netif_t that calls the driver ---------------------------- */
typedef struct {
    char    name[40];
    uint8_t mac[6];
    void   *context;
    int32_t (*send)(void *ctx, const void *frame, uint32_t len);
    void    (*poll)(void *ctx);
    bool    (*link_up)(void *ctx);
} net_card_t;

static int card_send(netif_t *n, const void *frame, uint16_t len)
{
    net_card_t *c = n->priv;
    return c->send(c->context, frame, len);
}

static void card_poll(netif_t *n)
{
    net_card_t *c = n->priv;
    c->poll(c->context);
}

static bool card_link(netif_t *n)
{
    net_card_t *c = n->priv;
    return c->link_up ? c->link_up(c->context) : true;
}

static netif_t *RibNetRegister(net_card_t *c)
{
    netif_t *n = kzalloc(sizeof *n);
    if (!n)
        return NULL;
    strlcpy(n->name, c->name, sizeof n->name);
    memcpy(n->mac, c->mac, 6);
    n->send = card_send;
    n->poll = card_poll;
    n->link_up = card_link;
    n->priv = c;
    net_register(n);
    return n;
}

static void RibNetReceive(netif_t *n, const void *frame, uint32_t len)
{
    if (n && len <= 0xFFFF)
        net_rx(n, frame, len);
}

#define E(n) { #n, (void *)n }
const ntos_export_t ntos_arch_exports[] = {
    E(RibVirtioFindDevice), E(RibVirtioStart), E(RibVirtioFeatures), E(RibVirtioVersion), E(RibVirtioReadConfig8),
    E(RibVirtioReady), E(RibVirtqCreate), E(RibVirtqSize), E(RibVirtqSetBuffer), E(RibVirtqPush), E(RibVirtqPop),
    E(RibVirtqNotify), E(RibNetRegister), E(RibNetReceive),
};
const int ntos_arch_export_count = ARRAY_SIZE(ntos_arch_exports);
