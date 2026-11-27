/* RibOS 1.0 - PCI bus enumeration (configuration mechanism #1). */
#include "pc.h"

#define MAX_DEVICES 64
static pci_dev_t devices[MAX_DEVICES];
static int ndevices;

static uint32_t cfg_read(uint8_t bus, uint8_t dev, uint8_t func, uint8_t off)
{
    outl(0xCF8, 0x80000000u | (bus << 16) | (dev << 11) | (func << 8) | (off & 0xFC));
    return inl(0xCFC);
}

static void cfg_write(uint8_t bus, uint8_t dev, uint8_t func, uint8_t off, uint32_t v)
{
    outl(0xCF8, 0x80000000u | (bus << 16) | (dev << 11) | (func << 8) | (off & 0xFC));
    outl(0xCFC, v);
}

uint32_t pci_read32(pci_dev_t *d, uint8_t off) { return cfg_read(d->bus, d->dev, d->func, off); }
void pci_write32(pci_dev_t *d, uint8_t off, uint32_t v) { cfg_write(d->bus, d->dev, d->func, off, v); }

uint16_t pci_read16(pci_dev_t *d, uint8_t off)
{
    return (cfg_read(d->bus, d->dev, d->func, off) >> ((off & 2) * 8)) & 0xFFFF;
}

void pci_write16(pci_dev_t *d, uint8_t off, uint16_t v)
{
    uint32_t old = cfg_read(d->bus, d->dev, d->func, off);
    int shift = (off & 2) * 8;
    old = (old & ~(0xFFFFu << shift)) | ((uint32_t)v << shift);
    cfg_write(d->bus, d->dev, d->func, off, old);
}

void pci_enable_bus_master(pci_dev_t *d)
{
    pci_write16(d, 0x04, pci_read16(d, 0x04) | 0x07);   /* I/O, memory, bus master */
}

static void add_device(uint8_t bus, uint8_t dev, uint8_t func)
{
    if (ndevices >= MAX_DEVICES)
        return;
    uint32_t id = cfg_read(bus, dev, func, 0);
    pci_dev_t *d = &devices[ndevices++];
    d->bus = bus;
    d->dev = dev;
    d->func = func;
    d->vendor = id & 0xFFFF;
    d->device = id >> 16;
    uint32_t cls = cfg_read(bus, dev, func, 0x08);
    d->class_code = cls >> 24;
    d->subclass = (cls >> 16) & 0xFF;
    d->prog_if = (cls >> 8) & 0xFF;
    d->irq = cfg_read(bus, dev, func, 0x3C) & 0xFF;
    for (int i = 0; i < 6; i++)
        d->bar[i] = cfg_read(bus, dev, func, 0x10 + i * 4);
}

void pci_init(void)
{
    ndevices = 0;
    for (int bus = 0; bus < 256; bus++) {
        for (int dev = 0; dev < 32; dev++) {
            uint32_t id = cfg_read(bus, dev, 0, 0);
            if ((id & 0xFFFF) == 0xFFFF)
                continue;
            uint8_t header = (cfg_read(bus, dev, 0, 0x0C) >> 16) & 0xFF;
            int funcs = (header & 0x80) ? 8 : 1;
            for (int func = 0; func < funcs; func++) {
                if ((cfg_read(bus, dev, func, 0) & 0xFFFF) != 0xFFFF)
                    add_device(bus, dev, func);
            }
        }
    }
    for (int i = 0; i < ndevices; i++) {
        pci_dev_t *d = &devices[i];
        kprintf("pci %02x:%02x.%x %04x:%04x %s\n", d->bus, d->dev, d->func,
                d->vendor, d->device, pci_device_name(d));
    }
}

int pci_count(void) { return ndevices; }
pci_dev_t *pci_get(int i) { return (i >= 0 && i < ndevices) ? &devices[i] : NULL; }

pci_dev_t *pci_find(uint16_t vendor, uint16_t device)
{
    for (int i = 0; i < ndevices; i++)
        if (devices[i].vendor == vendor && devices[i].device == device)
            return &devices[i];
    return NULL;
}

const char *pci_class_name(pci_dev_t *d)
{
    switch (d->class_code) {
    case 0x00: return "Unclassified";
    case 0x01:
        if (d->subclass == 0x01) return "IDE controller";
        if (d->subclass == 0x06) return "SATA controller";
        return "Storage controller";
    case 0x02: return "Network controller";
    case 0x03: return "Display controller";
    case 0x04: return "Multimedia device";
    case 0x05: return "Memory controller";
    case 0x06:
        if (d->subclass == 0x00) return "Host bridge";
        if (d->subclass == 0x01) return "ISA bridge";
        if (d->subclass == 0x04) return "PCI bridge";
        return "Bridge";
    case 0x07: return "Communication controller";
    case 0x08: return "System peripheral";
    case 0x09: return "Input controller";
    case 0x0C:
        if (d->subclass == 0x03) return "USB controller";
        return "Serial bus controller";
    default:   return "Device";
    }
}

static const struct { uint16_t vendor, device; const char *name; } known[] = {
    { 0x8086, 0x1237, "Intel 440FX host bridge" },
    { 0x8086, 0x7000, "Intel PIIX3 ISA bridge" },
    { 0x8086, 0x7010, "Intel PIIX3 IDE controller" },
    { 0x8086, 0x7020, "Intel PIIX3 USB controller" },
    { 0x8086, 0x7113, "Intel PIIX4 power management" },
    { 0x8086, 0x7111, "Intel PIIX4 IDE controller" },
    { 0x8086, 0x29C0, "Intel Q35 host bridge" },
    { 0x8086, 0x2918, "Intel ICH9 LPC bridge" },
    { 0x8086, 0x2922, "Intel ICH9 SATA controller" },
    { 0x8086, 0x2930, "Intel ICH9 SMBus controller" },
    { 0x8086, 0x100E, "Intel PRO/1000 (82540EM) network" },
    { 0x8086, 0x100F, "Intel PRO/1000 (82545EM) network" },
    { 0x8086, 0x10D3, "Intel 82574L network" },
    { 0x10EC, 0x8139, "Realtek RTL8139 network" },
    { 0x1234, 0x1111, "Bochs/QEMU standard VGA" },
    { 0x80EE, 0xBEEF, "VirtualBox graphics adapter" },
    { 0x80EE, 0xCAFE, "VirtualBox guest device" },
    { 0x15AD, 0x0405, "VMware SVGA II" },
    { 0x1AF4, 0x1000, "Virtio network" },
    { 0x1B36, 0x0100, "QXL display" },
};

const char *pci_device_name(pci_dev_t *d)
{
    for (size_t i = 0; i < ARRAY_SIZE(known); i++)
        if (known[i].vendor == d->vendor && known[i].device == d->device)
            return known[i].name;
    return pci_class_name(d);
}
