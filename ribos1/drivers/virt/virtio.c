/* RibOS 1.0 - virtio over memory-mapped I/O (legacy v1 and virtio 1.0 v2),
 * the way QEMU's virt machine attaches keyboards, tablets, network cards and
 * disks. Rings are polled; no interrupts are used. */
#include "virt.h"

#define REG_MAGIC          0x000
#define REG_VERSION        0x004
#define REG_DEVICE_ID      0x008
#define REG_DEV_FEATURES   0x010
#define REG_DEV_FEAT_SEL   0x014
#define REG_DRV_FEATURES   0x020
#define REG_DRV_FEAT_SEL   0x024
#define REG_GUEST_PAGE     0x028
#define REG_QUEUE_SEL      0x030
#define REG_QUEUE_NUM_MAX  0x034
#define REG_QUEUE_NUM      0x038
#define REG_QUEUE_ALIGN    0x03C
#define REG_QUEUE_PFN      0x040
#define REG_QUEUE_READY    0x044
#define REG_QUEUE_NOTIFY   0x050
#define REG_INT_STATUS     0x060
#define REG_INT_ACK        0x064
#define REG_STATUS         0x070
#define REG_QUEUE_DESC     0x080
#define REG_QUEUE_DRIVER   0x090
#define REG_QUEUE_DEVICE   0x0A0
#define REG_CONFIG         0x100

#define ST_ACK         1
#define ST_DRIVER      2
#define ST_DRIVER_OK   4
#define ST_FEATURES_OK 8

#define F_VERSION_1    (1ULL << 32)

static virtio_dev_t devs[MAX_VIRTIO];
static int ndevs;

static uint32_t rd(virtio_dev_t *d, uint32_t r) { return mmio_read32(d->base + r); }
static void wr(virtio_dev_t *d, uint32_t r, uint32_t v) { mmio_write32(d->base + r, v); }

void virtio_scan(void)
{
    ndevs = 0;
    for (int i = 0; i < plat.nvirtio; i++) {
        virtio_dev_t d = { .base = plat.virtio[i] };
        if (rd(&d, REG_MAGIC) != 0x74726976)         /* "virt" */
            continue;
        d.version = rd(&d, REG_VERSION);
        d.id = rd(&d, REG_DEVICE_ID);
        if (!d.id)
            continue;                                /* empty slot */
        devs[ndevs++] = d;
        kprintf("virtio: %s at %p (v%u)\n", virtio_device_name(d.id), (void *)d.base, d.version);
    }
}

int virtio_device_count(void) { return ndevs; }
virtio_dev_t *virtio_device(int i) { return (i >= 0 && i < ndevs) ? &devs[i] : NULL; }

const char *virtio_device_name(uint32_t id)
{
    switch (id) {
    case 1:  return "virtio network card";
    case 2:  return "virtio disk";
    case 3:  return "virtio console";
    case 4:  return "virtio entropy source";
    case 16: return "virtio GPU";
    case 18: return "virtio input device";
    case 19: return "virtio socket";
    default: return "virtio device";
    }
}

bool virtio_start(virtio_dev_t *d, uint64_t wanted)
{
    wr(d, REG_STATUS, 0);                            /* reset */
    wr(d, REG_STATUS, ST_ACK);
    wr(d, REG_STATUS, ST_ACK | ST_DRIVER);
    wr(d, REG_DEV_FEAT_SEL, 0);
    uint64_t offered = rd(d, REG_DEV_FEATURES);
    if (d->version >= 2) {
        wr(d, REG_DEV_FEAT_SEL, 1);
        offered |= (uint64_t)rd(d, REG_DEV_FEATURES) << 32;
        wanted |= F_VERSION_1;
    }
    d->features = offered & wanted;
    wr(d, REG_DRV_FEAT_SEL, 0);
    wr(d, REG_DRV_FEATURES, (uint32_t)d->features);
    if (d->version >= 2) {
        wr(d, REG_DRV_FEAT_SEL, 1);
        wr(d, REG_DRV_FEATURES, (uint32_t)(d->features >> 32));
        wr(d, REG_STATUS, ST_ACK | ST_DRIVER | ST_FEATURES_OK);
        if (!(rd(d, REG_STATUS) & ST_FEATURES_OK))
            return false;
    } else {
        wr(d, REG_GUEST_PAGE, 4096);
    }
    return true;
}

bool virtq_init(virtio_dev_t *d, virtq_t *q, uint16_t index, uint16_t num)
{
    wr(d, REG_QUEUE_SEL, index);
    uint32_t max = rd(d, REG_QUEUE_NUM_MAX);
    if (!max)
        return false;
    if (num > max)
        num = max;
    size_t avail_off = 16 * num;
    size_t used_off = ALIGN_UP(avail_off + 6 + 2 * num, 4096);
    size_t total = used_off + ALIGN_UP(6 + 8 * num, 4096);
    uint8_t *mem = kmalloc_aligned(total, 4096);
    if (!mem)
        return false;
    memset(mem, 0, total);
    q->num = num;
    q->index = index;
    q->desc = (vq_desc_t *)mem;
    q->avail = (volatile uint16_t *)(mem + avail_off);
    q->used = mem + used_off;
    q->avail_idx = q->last_used = 0;

    wr(d, REG_QUEUE_NUM, num);
    if (d->version >= 2) {
        uint64_t a = (uintptr_t)q->desc, b = (uintptr_t)q->avail, c = (uintptr_t)q->used;
        wr(d, REG_QUEUE_DESC, (uint32_t)a);
        wr(d, REG_QUEUE_DESC + 4, (uint32_t)(a >> 32));
        wr(d, REG_QUEUE_DRIVER, (uint32_t)b);
        wr(d, REG_QUEUE_DRIVER + 4, (uint32_t)(b >> 32));
        wr(d, REG_QUEUE_DEVICE, (uint32_t)c);
        wr(d, REG_QUEUE_DEVICE + 4, (uint32_t)(c >> 32));
        wr(d, REG_QUEUE_READY, 1);
    } else {
        wr(d, REG_QUEUE_ALIGN, 4096);
        wr(d, REG_QUEUE_PFN, (uint32_t)((uintptr_t)mem >> 12));
    }
    return true;
}

void virtio_ready(virtio_dev_t *d)
{
    wr(d, REG_STATUS, rd(d, REG_STATUS) | ST_DRIVER_OK);
}

void virtq_push(virtq_t *q, uint16_t head)
{
    q->avail[2 + q->avail_idx % q->num] = head;
    dmb();
    q->avail_idx++;
    q->avail[1] = q->avail_idx;
}

void virtq_notify(virtio_dev_t *d, virtq_t *q)
{
    dsb();
    wr(d, REG_QUEUE_NOTIFY, q->index);
    uint32_t st = rd(d, REG_INT_STATUS);   /* we poll, so just acknowledge */
    if (st)
        wr(d, REG_INT_ACK, st);
}

bool virtq_pop(virtq_t *q, uint32_t *id, uint32_t *len)
{
    uint16_t used_idx = *(volatile uint16_t *)(q->used + 2);
    if (used_idx == q->last_used)
        return false;
    dmb();
    volatile uint32_t *elem = (volatile uint32_t *)(q->used + 4 + 8 * (q->last_used % q->num));
    *id = elem[0];
    *len = elem[1];
    q->last_used++;
    return true;
}

uint8_t virtio_cfg_read8(virtio_dev_t *d, uint32_t off) { return mmio_read8(d->base + REG_CONFIG + off); }
void virtio_cfg_write8(virtio_dev_t *d, uint32_t off, uint8_t v) { mmio_write8(d->base + REG_CONFIG + off, v); }

uint32_t virtio_cfg_read32(virtio_dev_t *d, uint32_t off)
{
    uint32_t v = 0;
    for (int i = 3; i >= 0; i--)
        v = (v << 8) | virtio_cfg_read8(d, off + i);
    return v;
}
