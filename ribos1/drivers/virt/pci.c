/* RibOS 1.0 - PCI Express on arm64 (ECAM configuration space).
 * After UEFI the firmware has already given every device its addresses
 * (BARs). When started directly by QEMU nobody has, so we hand out addresses
 * from the 32-bit memory window listed in the device tree. */
#include "virt.h"

#define MAX_PCI 32
static pci_dev_t devs[MAX_PCI];
static int ndevs;
static uint64_t window_next, window_end;

uint32_t pci_read32(pci_dev_t *d, int off) { return mmio_read32(d->cfg + (off & ~3)); }
uint16_t pci_read16(pci_dev_t *d, int off) { return pci_read32(d, off) >> ((off & 2) * 8); }
uint8_t pci_read8(pci_dev_t *d, int off) { return pci_read32(d, off) >> ((off & 3) * 8); }
void pci_write32(pci_dev_t *d, int off, uint32_t v) { mmio_write32(d->cfg + (off & ~3), v); }

void pci_write16(pci_dev_t *d, int off, uint16_t v)
{
    uint32_t old = pci_read32(d, off);
    int shift = (off & 2) * 8;
    pci_write32(d, off, (old & ~(0xFFFFu << shift)) | ((uint32_t)v << shift));
}

static void setup_bars(pci_dev_t *d)
{
    uint16_t cmd = pci_read16(d, 0x04);
    pci_write16(d, 0x04, cmd & ~3);             /* no decoding while sizing */
    int nbars = (pci_read8(d, 0x0E) & 0x7F) == 0 ? 6 : 2;
    for (int i = 0; i < nbars; i++) {
        int off = 0x10 + 4 * i;
        uint32_t lo = pci_read32(d, off);
        if (lo & 1)
            continue;                           /* I/O space: not used on arm64 */
        bool is64 = ((lo >> 1) & 3) == 2;
        uint32_t hi = is64 ? pci_read32(d, off + 4) : 0;
        pci_write32(d, off, 0xFFFFFFFF);
        uint32_t mlo = pci_read32(d, off);
        pci_write32(d, off, lo);
        uint32_t mhi = 0xFFFFFFFF;
        if (is64) {
            pci_write32(d, off + 4, 0xFFFFFFFF);
            mhi = pci_read32(d, off + 4);
            pci_write32(d, off + 4, hi);
        }
        uint64_t mask = ((uint64_t)mhi << 32) | (mlo & ~0xFu);
        uint64_t size = ~mask + 1;
        if ((mlo & ~0xFu) && size) {
            uint64_t addr = ((uint64_t)hi << 32) | (lo & ~0xFu);
            if (!addr && window_next) {
                uint64_t a = ALIGN_UP(window_next, size);
                if (a + size <= window_end) {
                    addr = a;
                    window_next = a + size;
                    pci_write32(d, off, (uint32_t)addr | (lo & 0xF));
                    if (is64)
                        pci_write32(d, off + 4, (uint32_t)(addr >> 32));
                }
            }
            d->bar[i] = addr;
            d->bar_size[i] = size;
        }
        if (is64)
            i++;
    }
    pci_write16(d, 0x04, cmd | 0x6);           /* memory space + bus master */
}

void pci_init(void)
{
    if (!plat.ecam)
        return;
    window_next = plat.pci_mmio;
    window_end = plat.pci_mmio + plat.pci_mmio_size;
    int last_bus = MIN(plat.pci_bus_end, plat.pci_bus_start + 15);
    for (int bus = plat.pci_bus_start; bus <= last_bus; bus++) {
        for (int dev = 0; dev < 32; dev++) {
            for (int func = 0; func < 8 && ndevs < MAX_PCI; func++) {
                uintptr_t cfg = plat.ecam + ((uintptr_t)(bus - plat.pci_bus_start) << 20) + (dev << 15) + (func << 12);
                uint32_t id = mmio_read32(cfg);
                if ((id & 0xFFFF) == 0xFFFF || (id & 0xFFFF) == 0) {
                    if (func == 0)
                        break;
                    continue;
                }
                pci_dev_t *d = &devs[ndevs++];
                memset(d, 0, sizeof *d);
                d->bus = bus;
                d->dev = dev;
                d->func = func;
                d->cfg = cfg;
                d->vendor = id & 0xFFFF;
                d->device = id >> 16;
                uint32_t cls = pci_read32(d, 0x08);
                d->class_code = cls >> 24;
                d->subclass = (cls >> 16) & 0xFF;
                d->prog_if = (cls >> 8) & 0xFF;
                d->subsystem = pci_read16(d, 0x2E);
                if (d->class_code != 0x06)      /* leave bridges alone */
                    setup_bars(d);
                kprintf("pci %02x:%02x.%x %04x:%04x %s\n", bus, dev, func, d->vendor, d->device, pci_name(d));
                if (func == 0 && !(pci_read8(d, 0x0E) & 0x80))
                    break;                      /* single-function device */
            }
        }
    }
}

int pci_count(void) { return ndevs; }
pci_dev_t *pci_get(int i) { return (i >= 0 && i < ndevs) ? &devs[i] : NULL; }

const char *pci_name(pci_dev_t *d)
{
    if (d->vendor == 0x1AF4) {
        uint32_t type = d->device >= 0x1040 ? d->device - 0x1040u : d->subsystem;
        switch (type) {
        case 1:  return "virtio network card";
        case 2:  return "virtio disk";
        case 4:  return "virtio entropy source";
        case 16: return "virtio GPU";
        case 18: return "virtio input device";
        default: return "virtio device";
        }
    }
    if (d->vendor == 0x1B36 && d->device == 0x0008) return "PCI Express host bridge";
    if (d->vendor == 0x1B36 && d->device == 0x000D) return "USB 3 controller (QEMU xHCI)";
    if (d->vendor == 0x1234 && d->device == 0x1111) return "Bochs display";
    if (d->class_code == 0x0C && d->subclass == 0x03)
        return d->prog_if == 0x30 ? "USB 3 controller (xHCI)" : "USB controller";
    switch (d->class_code) {
    case 0x01: return "storage controller";
    case 0x02: return "network controller";
    case 0x03: return "display controller";
    case 0x06: return "bridge";
    default:   return "device";
    }
}
