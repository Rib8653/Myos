/* RibOS 1.0 - Bochs Graphics Adapter driver.
 * The "DISPI" interface is implemented by QEMU's standard VGA, Bochs and
 * VirtualBox's VBoxVGA, and gives us a linear 32-bit framebuffer. */
#include "pc.h"

#define DISPI_INDEX 0x01CE
#define DISPI_DATA  0x01CF
enum { DISPI_ID, DISPI_XRES, DISPI_YRES, DISPI_BPP, DISPI_ENABLE };

static void dispi_write(uint16_t index, uint16_t value)
{
    outw(DISPI_INDEX, index);
    outw(DISPI_DATA, value);
}

static uint16_t dispi_read(uint16_t index)
{
    outw(DISPI_INDEX, index);
    return inw(DISPI_DATA);
}

bool bga_set_mode(int width, int height, uint32_t *lfb_out)
{
    uint16_t id = dispi_read(DISPI_ID);
    if (id < 0xB0C0 || id > 0xB0C5)
        return false;

    uint32_t lfb = 0xE0000000;      /* the classic Bochs default */
    pci_dev_t *d = pci_find(0x1234, 0x1111);
    if (!d)
        d = pci_find(0x80EE, 0xBEEF);
    if (d)
        lfb = d->bar[0] & 0xFFFFFFF0;

    dispi_write(DISPI_ENABLE, 0);
    dispi_write(DISPI_XRES, width);
    dispi_write(DISPI_YRES, height);
    dispi_write(DISPI_BPP, 32);
    dispi_write(DISPI_ENABLE, 0x01 | 0x40);    /* enabled, linear framebuffer */
    if (dispi_read(DISPI_XRES) != width || dispi_read(DISPI_YRES) != height)
        return false;
    *lfb_out = lfb;
    kprintf("bga: %dx%dx32 at %p (id %04x)\n", width, height, (void *)lfb, id);
    return true;
}
