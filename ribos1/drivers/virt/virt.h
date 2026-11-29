/* RibOS - drivers for arm64 "virt" machines (QEMU, UTM). */
#pragma once
#include "arm64.h"
#include "drivers.h"

/* ---- PCI Express (pci.c) ------------------------------------------------- */
typedef struct pci_dev {
    uint8_t   bus, dev, func;
    uint16_t  vendor, device, subsystem;
    uint8_t   class_code, subclass, prog_if;
    uint64_t  bar[6], bar_size[6];
    uintptr_t cfg;
} pci_dev_t;
void        pci_init(void);
int         pci_count(void);
pci_dev_t  *pci_get(int i);
uint8_t     pci_read8(pci_dev_t *d, int off);
uint16_t    pci_read16(pci_dev_t *d, int off);
uint32_t    pci_read32(pci_dev_t *d, int off);
void        pci_write16(pci_dev_t *d, int off, uint16_t v);
void        pci_write32(pci_dev_t *d, int off, uint32_t v);
const char *pci_name(pci_dev_t *d);

/* ---- virtio over MMIO or PCI (virtio.c) ----------------------------------- */
enum { VIRTIO_ID_NET = 1, VIRTIO_ID_BLOCK = 2, VIRTIO_ID_GPU = 16, VIRTIO_ID_INPUT = 18 };
enum { VIRTIO_MMIO, VIRTIO_PCI };

typedef struct virtio_dev {
    int       transport;
    uintptr_t base;             /* MMIO registers */
    uintptr_t common, notify, isr, devcfg;   /* PCI capability regions */
    uint32_t  notify_mult;
    pci_dev_t *pci;
    uint32_t  version;          /* 1 = legacy, 2 = virtio 1.0 */
    uint32_t  id;
    uint64_t  features;         /* negotiated */
} virtio_dev_t;

typedef struct {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} __attribute__((packed)) vq_desc_t;
#define VQ_DESC_NEXT  1
#define VQ_DESC_WRITE 2

typedef struct virtq {
    uint16_t   num, index;
    vq_desc_t *desc;
    volatile uint16_t *avail;   /* flags, idx, ring[num] */
    volatile uint8_t  *used;    /* flags, idx, ring[num] of {u32 id, u32 len} */
    uint16_t   avail_idx, last_used;
    uintptr_t  notify_addr;     /* PCI */
} virtq_t;

int         virtio_device_count(void);
virtio_dev_t *virtio_device(int i);
const char *virtio_device_name(uint32_t id);
void        virtio_scan(void);
bool        virtio_start(virtio_dev_t *d, uint64_t wanted_features);
bool        virtq_init(virtio_dev_t *d, virtq_t *q, uint16_t index, uint16_t num);
void        virtio_ready(virtio_dev_t *d);
void        virtq_push(virtq_t *q, uint16_t head);
void        virtq_notify(virtio_dev_t *d, virtq_t *q);
bool        virtq_pop(virtq_t *q, uint32_t *id, uint32_t *len);
uint8_t     virtio_cfg_read8(virtio_dev_t *d, uint32_t off);
void        virtio_cfg_write8(virtio_dev_t *d, uint32_t off, uint8_t v);
uint32_t    virtio_cfg_read32(virtio_dev_t *d, uint32_t off);

bool virtio_input_init(virtio_dev_t *d, char *name, size_t n);
void virtio_input_poll(void);
bool virtio_blk_init(virtio_dev_t *d);
bool virtio_gpu_init(virtio_dev_t *d, fb_info_t *fb, int width, int height);
void virtio_gpu_flush(int x, int y, int w, int h);
bool virtio_gpu_mode(fb_info_t *fb, int width, int height);
bool ramfb_init(fb_info_t *fb, int width, int height);
bool hda_init(void);
void describe_virtio(virtio_dev_t *d, char *buf, size_t n);

/* ---- USB (xhci.c, usb_hid.c) ---------------------------------------------- */
int         xhci_init(void);            /* returns the number of HID devices found */
void        xhci_poll(void);
const char *xhci_describe(void);
