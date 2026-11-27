/* RibOS 1.0 - virtio disk. Requests are issued one at a time and polled. */
#include "virt.h"

#define F_RO (1ULL << 5)
#define T_IN  0
#define T_OUT 1

typedef struct {
    uint32_t type, reserved;
    uint64_t sector;
} __attribute__((packed)) req_hdr_t;

typedef struct {
    virtio_dev_t *dev;
    virtq_t q;
    req_hdr_t *hdr;
    volatile uint8_t *status;
    blockdev_t blk;
} vblk_t;

#define MAX_DISKS 4
static vblk_t disks[MAX_DISKS];
static int ndisks;

static bool request(vblk_t *v, uint32_t type, uint32_t lba, uint32_t count, void *buf)
{
    v->hdr->type = type;
    v->hdr->reserved = 0;
    v->hdr->sector = lba;
    *v->status = 0xFF;
    vq_desc_t *d = v->q.desc;
    d[0].addr = (uintptr_t)v->hdr;
    d[0].len = sizeof(req_hdr_t);
    d[0].flags = VQ_DESC_NEXT;
    d[0].next = 1;
    d[1].addr = (uintptr_t)buf;
    d[1].len = count * 512;
    d[1].flags = VQ_DESC_NEXT | (type == T_IN ? VQ_DESC_WRITE : 0);
    d[1].next = 2;
    d[2].addr = (uintptr_t)v->status;
    d[2].len = 1;
    d[2].flags = VQ_DESC_WRITE;
    virtq_push(&v->q, 0);
    virtq_notify(v->dev, &v->q);

    uint32_t start = timer_ms(), id, len;
    while (!virtq_pop(&v->q, &id, &len)) {
        if (timer_ms() - start > 5000) {
            kprintf("virtio-blk: request timed out\n");
            return false;
        }
    }
    dmb();
    return *v->status == 0;
}

static bool blk_read(blockdev_t *b, uint32_t lba, uint32_t count, void *buf)
{
    return request(b->priv, T_IN, lba, count, buf);
}

static bool blk_write(blockdev_t *b, uint32_t lba, uint32_t count, const void *buf)
{
    vblk_t *v = b->priv;
    if (v->dev->features & F_RO)
        return false;
    return request(v, T_OUT, lba, count, (void *)buf);
}

bool virtio_blk_init(virtio_dev_t *d)
{
    if (ndisks >= MAX_DISKS || !virtio_start(d, F_RO))
        return false;
    vblk_t *v = &disks[ndisks];
    v->dev = d;
    if (!virtq_init(d, &v->q, 0, 8))
        return false;
    v->hdr = kmalloc_aligned(sizeof(req_hdr_t), 16);
    v->status = kmalloc_aligned(16, 16);
    uint64_t sectors = virtio_cfg_read32(d, 0) | ((uint64_t)virtio_cfg_read32(d, 4) << 32);
    virtio_ready(d);
    ksnprintf(v->blk.name, sizeof v->blk.name, "virtio disk %d%s", ndisks, (d->features & F_RO) ? " (read-only)" : "");
    v->blk.sectors = sectors > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)sectors;
    v->blk.readonly = (d->features & F_RO) != 0;
    v->blk.read = blk_read;
    v->blk.write = blk_write;
    v->blk.priv = v;
    ndisks++;
    block_register(&v->blk);
    return true;
}
