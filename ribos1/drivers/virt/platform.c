/* RibOS - the arm64 "virt" platform: glue between the shared kernel and
 * the drivers for QEMU/UTM virtual machines. */
#include "virt.h"
#include "net.h"

static char input_desc[128];
static bool gpu_active, ramfb_active;

void platform_init(void)
{
    pci_init();
    virtio_scan();
    hda_init();
}

bool display_init(fb_info_t *fb, int want_w, int want_h)
{
    /* a virtio GPU is what UTM shows, so drive it directly if there is one */
    for (int i = 0; i < virtio_device_count(); i++) {
        virtio_dev_t *d = virtio_device(i);
        if (d->id == VIRTIO_ID_GPU && virtio_gpu_init(d, fb, want_w, want_h)) {
            gpu_active = true;
            return true;
        }
    }
    if (efi_boot.gop) {                 /* the framebuffer UEFI set up */
        fb->addr = efi_boot.fb;
        fb->width = MIN(efi_boot.fb_width, 1280);
        fb->height = MIN(efi_boot.fb_height, 1024);
        fb->pitch = efi_boot.fb_pitch;
        fb->bpp = 32;
        fb->swap_rb = efi_boot.fb_rgb;
        fb->driver = "UEFI framebuffer (GOP)";
        return true;
    }
    ramfb_active = ramfb_init(fb, want_w, want_h);
    return ramfb_active;
}

/* a new screen size; the UEFI framebuffer can't change */
bool display_set_mode(fb_info_t *fb, int w, int h)
{
    if (gpu_active)
        return virtio_gpu_mode(fb, w, h);
    if (ramfb_active)
        return ramfb_init(fb, w, h);
    return false;
}

void display_flush(int x, int y, int w, int h)
{
    if (gpu_active)
        virtio_gpu_flush(x, y, w, h);
}

static void add_desc(const char *what)
{
    if (input_desc[0])
        strlcpy(input_desc + strlen(input_desc), ", ", sizeof input_desc - strlen(input_desc));
    strlcpy(input_desc + strlen(input_desc), what, sizeof input_desc - strlen(input_desc));
}

const char *input_init(void)
{
    input_desc[0] = 0;
    if (xhci_init())
        add_desc(xhci_describe());
    for (int i = 0; i < virtio_device_count(); i++) {
        virtio_dev_t *d = virtio_device(i);
        char name[48];
        if (d->id == VIRTIO_ID_INPUT && virtio_input_init(d, name, sizeof name))
            add_desc(strncmp(name, "QEMU ", 5) ? name : name + 5);
    }
    return input_desc[0] ? input_desc : "none found (needs a USB or virtio keyboard and mouse)";
}

void input_poll(void)
{
    virtio_input_poll();
    xhci_poll();
}

/* the virtio network card's driver is virtio_net.sys, loaded with the other
 * .sys drivers before the network starts (kernel/ntos.c) */
void net_probe(void)
{
}

void block_probe(void)
{
    for (int i = 0; i < virtio_device_count(); i++)
        if (virtio_device(i)->id == VIRTIO_ID_BLOCK)
            virtio_blk_init(virtio_device(i));
}

/* fixed devices first, then PCI devices, then virtio-mmio devices */
#define FIXED 5
static int mmio_virtio_count(void)
{
    int n = 0;
    for (int i = 0; i < virtio_device_count(); i++)
        n += virtio_device(i)->transport == VIRTIO_MMIO;
    return n;
}

int hw_device_count(void) { return FIXED + pci_count() + mmio_virtio_count(); }

void hw_device_describe(int i, char *buf, size_t n)
{
    switch (i) {
    case 0:
        ksnprintf(buf, n, "0x%08lx  GICv%d interrupt controller", (unsigned long)plat.gic_dist, plat.gic_version);
        return;
    case 1:
        ksnprintf(buf, n, "(cpu)       ARM generic timer, %u kHz", (unsigned)(timer_freq() / 1000));
        return;
    case 2:
        ksnprintf(buf, n, "0x%08lx  PL011 serial port (kernel log)", (unsigned long)plat.uart);
        return;
    case 3:
        ksnprintf(buf, n, "0x%08lx  PL031 real-time clock", (unsigned long)plat.rtc);
        return;
    case 4:
        ksnprintf(buf, n, "0x%08lx  QEMU fw_cfg", (unsigned long)plat.fwcfg);
        return;
    }
    i -= FIXED;
    if (i < pci_count()) {
        pci_dev_t *d = pci_get(i);
        ksnprintf(buf, n, "PCI %02x:%02x.%x  %s", d->bus, d->dev, d->func, pci_name(d));
        return;
    }
    i -= pci_count();
    for (int k = 0; k < virtio_device_count(); k++) {
        virtio_dev_t *d = virtio_device(k);
        if (d->transport == VIRTIO_MMIO && i-- == 0) {
            describe_virtio(d, buf, n);
            return;
        }
    }
}
