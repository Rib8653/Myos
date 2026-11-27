/* RibOS 1.0 - the arm64 "virt" platform: glue between the shared kernel and
 * the drivers for QEMU/UTM virtual machines. */
#include "virt.h"
#include "net.h"

static char input_desc[96];

void platform_init(void)
{
    virtio_scan();
}

bool display_init(fb_info_t *fb, int want_w, int want_h)
{
    return ramfb_init(fb, want_w, want_h);
}

const char *input_init(void)
{
    input_desc[0] = 0;
    for (int i = 0; i < virtio_device_count(); i++) {
        virtio_dev_t *d = virtio_device(i);
        char name[48];
        if (d->id == VIRTIO_ID_INPUT && virtio_input_init(d, name, sizeof name)) {
            if (input_desc[0])
                strlcpy(input_desc + strlen(input_desc), ", ", sizeof input_desc - strlen(input_desc));
            const char *short_name = strncmp(name, "QEMU ", 5) ? name : name + 5;
            strlcpy(input_desc + strlen(input_desc), short_name, sizeof input_desc - strlen(input_desc));
        }
    }
    return input_desc[0] ? input_desc : "none found (add virtio-keyboard-device and virtio-tablet-device)";
}

void input_poll(void) { virtio_input_poll(); }

void net_probe(void)
{
    for (int i = 0; i < virtio_device_count(); i++)
        if (virtio_device(i)->id == VIRTIO_ID_NET && virtio_net_init(virtio_device(i)))
            return;
}

void block_probe(void)
{
    for (int i = 0; i < virtio_device_count(); i++)
        if (virtio_device(i)->id == VIRTIO_ID_BLOCK)
            virtio_blk_init(virtio_device(i));
}

/* fixed devices first, then whatever sits on the virtio-mmio slots */
#define FIXED 5
int hw_device_count(void) { return FIXED + virtio_device_count(); }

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
        ksnprintf(buf, n, "0x%08lx  QEMU fw_cfg (ramfb display)", (unsigned long)plat.fwcfg);
        return;
    }
    virtio_dev_t *d = virtio_device(i - FIXED);
    if (d)
        ksnprintf(buf, n, "0x%08lx  %s (virtio-mmio v%u)", (unsigned long)d->base, virtio_device_name(d->id), d->version);
}
