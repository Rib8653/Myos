/* RibOS 1.0 - virtio, over memory-mapped I/O (legacy v1 and virtio 1.0 v2,
 * as on QEMU's virt machine) or over PCI (virtio 1.0, as in UTM). The device
 * drivers (input, net, blk, gpu) don't care which. Rings are polled; no
 * interrupts are used. */
#include "virt.h"

/* MMIO registers */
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

/* PCI "common configuration" structure */
#define PCI_DEV_FEAT_SEL   0x00
#define PCI_DEV_FEATURES   0x04
#define PCI_DRV_FEAT_SEL   0x08
#define PCI_DRV_FEATURES   0x0C
#define PCI_STATUS         0x14
#define PCI_QUEUE_SEL      0x16
#define PCI_QUEUE_SIZE     0x18
#define PCI_QUEUE_ENABLE   0x1C
#define PCI_QUEUE_NOTIFY   0x1E
#define PCI_QUEUE_DESC     0x20
#define PCI_QUEUE_DRIVER   0x28
#define PCI_QUEUE_DEVICE   0x30

#define ST_ACK         1
#define ST_DRIVER      2
#define ST_DRIVER_OK   4
#define ST_FEATURES_OK 8

#define F_VERSION_1    (1ULL << 32)

#define MAX_DEVS 40
static virtio_dev_t devs[MAX_DEVS];
static int ndevs;

static uint32_t rd(virtio_dev_t *d, uint32_t r) { return mmio_read32(d->base + r); }
static void wr(virtio_dev_t *d, uint32_t r, uint32_t v) { mmio_write32(d->base + r, v); }

static uint8_t get_status(virtio_dev_t *d)
{
    return d->transport == VIRTIO_PCI ? mmio_read8(d->common + PCI_STATUS) : rd(d, REG_STATUS);
}

static void set_status(virtio_dev_t *d, uint8_t s)
{
    if (d->transport == VIRTIO_PCI)
        mmio_write8(d->common + PCI_STATUS, s);
    else
        wr(d, REG_STATUS, s);
}

/* ---- discovery ----------------------------------------------------------------- */

static void scan_pci(void)
{
    for (int i = 0; i < pci_count() && ndevs < MAX_DEVS; i++) {
        pci_dev_t *p = pci_get(i);
        if (p->vendor != 0x1AF4 || !(pci_read16(p, 0x06) & (1 << 4)))
            continue;
        virtio_dev_t d = { .transport = VIRTIO_PCI, .pci = p, .version = 2 };
        d.id = p->device >= 0x1040 ? p->device - 0x1040u : p->subsystem;
        for (int cap = pci_read8(p, 0x34) & ~3, n = 0; cap && n < 48; cap = pci_read8(p, cap + 1) & ~3, n++) {
            if (pci_read8(p, cap) != 0x09)          /* vendor specific: virtio structure */
                continue;
            int type = pci_read8(p, cap + 3), bar = pci_read8(p, cap + 4);
            if (bar > 5 || !p->bar[bar])
                continue;
            uintptr_t addr = p->bar[bar] + pci_read32(p, cap + 8);
            if (type == 1 && !d.common) d.common = addr;
            if (type == 2 && !d.notify) {
                d.notify = addr;
                d.notify_mult = pci_read32(p, cap + 16);
            }
            if (type == 3 && !d.isr) d.isr = addr;
            if (type == 4 && !d.devcfg) d.devcfg = addr;
        }
        if (!d.common || !d.notify) {
            kprintf("virtio: %02x:%02x.%x has no usable virtio 1.0 interface\n", p->bus, p->dev, p->func);
            continue;
        }
        devs[ndevs++] = d;
        kprintf("virtio: %s on PCI %02x:%02x.%x\n", virtio_device_name(d.id), p->bus, p->dev, p->func);
    }
}

void virtio_scan(void)
{
    ndevs = 0;
    for (int i = 0; i < plat.nvirtio && ndevs < MAX_DEVS; i++) {
        virtio_dev_t d = { .transport = VIRTIO_MMIO, .base = plat.virtio[i] };
        if (rd(&d, REG_MAGIC) != 0x74726976)         /* "virt" */
            continue;
        d.version = rd(&d, REG_VERSION);
        d.id = rd(&d, REG_DEVICE_ID);
        if (!d.id)
            continue;                                /* empty slot */
        devs[ndevs++] = d;
        kprintf("virtio: %s at %p (v%u)\n", virtio_device_name(d.id), (void *)d.base, d.version);
    }
    scan_pci();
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

void describe_virtio(virtio_dev_t *d, char *buf, size_t n)
{
    if (d->transport == VIRTIO_PCI)
        ksnprintf(buf, n, "PCI %02x:%02x.%x  %s", d->pci->bus, d->pci->dev, d->pci->func, virtio_device_name(d->id));
    else
        ksnprintf(buf, n, "0x%08lx  %s (virtio-mmio v%u)", (unsigned long)d->base, virtio_device_name(d->id), d->version);
}

/* ---- set-up ---------------------------------------------------------------------- */

bool virtio_start(virtio_dev_t *d, uint64_t wanted)
{
    set_status(d, 0);                                /* reset */
    for (int i = 0; i < 100000 && get_status(d); i++)
        ;
    set_status(d, ST_ACK);
    set_status(d, ST_ACK | ST_DRIVER);
    uint64_t offered;
    if (d->transport == VIRTIO_PCI) {
        mmio_write32(d->common + PCI_DEV_FEAT_SEL, 0);
        offered = mmio_read32(d->common + PCI_DEV_FEATURES);
        mmio_write32(d->common + PCI_DEV_FEAT_SEL, 1);
        offered |= (uint64_t)mmio_read32(d->common + PCI_DEV_FEATURES) << 32;
    } else {
        wr(d, REG_DEV_FEAT_SEL, 0);
        offered = rd(d, REG_DEV_FEATURES);
        if (d->version >= 2) {
            wr(d, REG_DEV_FEAT_SEL, 1);
            offered |= (uint64_t)rd(d, REG_DEV_FEATURES) << 32;
        }
    }
    if (d->version >= 2)
        wanted |= F_VERSION_1;
    d->features = offered & wanted;
    if (d->transport == VIRTIO_PCI) {
        mmio_write32(d->common + PCI_DRV_FEAT_SEL, 0);
        mmio_write32(d->common + PCI_DRV_FEATURES, (uint32_t)d->features);
        mmio_write32(d->common + PCI_DRV_FEAT_SEL, 1);
        mmio_write32(d->common + PCI_DRV_FEATURES, (uint32_t)(d->features >> 32));
    } else {
        wr(d, REG_DRV_FEAT_SEL, 0);
        wr(d, REG_DRV_FEATURES, (uint32_t)d->features);
        if (d->version >= 2) {
            wr(d, REG_DRV_FEAT_SEL, 1);
            wr(d, REG_DRV_FEATURES, (uint32_t)(d->features >> 32));
        } else {
            wr(d, REG_GUEST_PAGE, 4096);
        }
    }
    if (d->version >= 2) {
        set_status(d, ST_ACK | ST_DRIVER | ST_FEATURES_OK);
        if (!(get_status(d) & ST_FEATURES_OK))
            return false;
    }
    return true;
}

static void write64(uintptr_t a, uint64_t v)
{
    mmio_write32(a, (uint32_t)v);
    mmio_write32(a + 4, (uint32_t)(v >> 32));
}

bool virtq_init(virtio_dev_t *d, virtq_t *q, uint16_t index, uint16_t num)
{
    uint32_t max;
    if (d->transport == VIRTIO_PCI) {
        mmio_write16(d->common + PCI_QUEUE_SEL, index);
        max = mmio_read16(d->common + PCI_QUEUE_SIZE);
    } else {
        wr(d, REG_QUEUE_SEL, index);
        max = rd(d, REG_QUEUE_NUM_MAX);
    }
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

    if (d->transport == VIRTIO_PCI) {
        mmio_write16(d->common + PCI_QUEUE_SIZE, num);
        write64(d->common + PCI_QUEUE_DESC, (uintptr_t)q->desc);
        write64(d->common + PCI_QUEUE_DRIVER, (uintptr_t)q->avail);
        write64(d->common + PCI_QUEUE_DEVICE, (uintptr_t)q->used);
        q->notify_addr = d->notify + (uintptr_t)mmio_read16(d->common + PCI_QUEUE_NOTIFY) * d->notify_mult;
        mmio_write16(d->common + PCI_QUEUE_ENABLE, 1);
    } else if (d->version >= 2) {
        wr(d, REG_QUEUE_NUM, num);
        write64(d->base + REG_QUEUE_DESC, (uintptr_t)q->desc);
        write64(d->base + REG_QUEUE_DRIVER, (uintptr_t)q->avail);
        write64(d->base + REG_QUEUE_DEVICE, (uintptr_t)q->used);
        wr(d, REG_QUEUE_READY, 1);
    } else {
        wr(d, REG_QUEUE_NUM, num);
        wr(d, REG_QUEUE_ALIGN, 4096);
        wr(d, REG_QUEUE_PFN, (uint32_t)((uintptr_t)mem >> 12));
    }
    return true;
}

void virtio_ready(virtio_dev_t *d)
{
    set_status(d, get_status(d) | ST_DRIVER_OK);
}

/* ---- rings ------------------------------------------------------------------------- */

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
    if (d->transport == VIRTIO_PCI) {
        mmio_write16(q->notify_addr, q->index);
        if (d->isr)
            mmio_read8(d->isr);             /* reading acknowledges */
    } else {
        wr(d, REG_QUEUE_NOTIFY, q->index);
        uint32_t st = rd(d, REG_INT_STATUS);
        if (st)
            wr(d, REG_INT_ACK, st);
    }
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

uint8_t virtio_cfg_read8(virtio_dev_t *d, uint32_t off)
{
    return d->transport == VIRTIO_PCI ? mmio_read8(d->devcfg + off) : mmio_read8(d->base + REG_CONFIG + off);
}

void virtio_cfg_write8(virtio_dev_t *d, uint32_t off, uint8_t v)
{
    if (d->transport == VIRTIO_PCI)
        mmio_write8(d->devcfg + off, v);
    else
        mmio_write8(d->base + REG_CONFIG + off, v);
}

uint32_t virtio_cfg_read32(virtio_dev_t *d, uint32_t off)
{
    uint32_t v = 0;
    for (int i = 3; i >= 0; i--)
        v = (v << 8) | virtio_cfg_read8(d, off + i);
    return v;
}
