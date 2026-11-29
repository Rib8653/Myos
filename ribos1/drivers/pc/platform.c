/* RibOS - the PC platform: glue between the shared kernel and the
 * x86 drivers (PCI, VGA/VBE, PS/2, IDE, Intel and Realtek network cards). */
#include "pc.h"
#include "net.h"

void platform_init(void)
{
    pci_init();
}

bool display_init(fb_info_t *fb, int want_w, int want_h)
{
    uint32_t lfb;
    if (x86_boot_fb.present && x86_boot_fb.bpp >= 15 && x86_boot_fb.width >= 640 && x86_boot_fb.height >= 480) {
        fb->addr = x86_boot_fb.addr;
        fb->width = MIN(x86_boot_fb.width, 1280);
        fb->height = MIN(x86_boot_fb.height, 1024);
        fb->pitch = x86_boot_fb.pitch;
        fb->bpp = x86_boot_fb.bpp;
        fb->driver = "VESA BIOS framebuffer (set by the boot loader)";
        return true;
    }
    if (bga_set_mode(want_w, want_h, &lfb)) {
        fb->addr = lfb;
        fb->width = want_w;
        fb->height = want_h;
        fb->pitch = want_w * 4;
        fb->bpp = 32;
        fb->driver = "Bochs/QEMU display adapter (BGA)";
        return true;
    }
    return false;
}

void display_flush(int x, int y, int w, int h) { /* the framebuffer is the screen */ }

bool display_set_mode(fb_info_t *fb, int w, int h)
{
    uint32_t lfb;
    if (x86_boot_fb.present || !bga_set_mode(w, h, &lfb))
        return false;                   /* a VESA mode the boot loader chose stays */
    fb->addr = lfb;
    fb->width = w;
    fb->height = h;
    fb->pitch = w * 4;
    fb->bpp = 32;
    fb->driver = "Bochs/QEMU display adapter (BGA)";
    return true;
}

const char *input_init(void)
{
    kbd_init();
    return mouse_init() ? "PS/2 keyboard and mouse" : "PS/2 keyboard (no mouse found)";
}

void input_poll(void) { /* PS/2 devices are interrupt driven */ }

void net_probe(void)
{
    if (!e1000_probe())
        rtl8139_probe();
}

void block_probe(void) { ata_init(); }

int hw_device_count(void) { return pci_count(); }

void hw_device_describe(int i, char *buf, size_t n)
{
    pci_dev_t *d = pci_get(i);
    if (d)
        ksnprintf(buf, n, "PCI %02x:%02x.%x  %04x:%04x  %s", d->bus, d->dev, d->func, d->vendor, d->device,
                  pci_device_name(d));
}
