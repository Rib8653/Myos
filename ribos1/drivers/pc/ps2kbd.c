/* RibOS 1.0 - PS/2 keyboard (scan code set 1, IRQ 1). */
#include "pc.h"

static bool extended;

static void kbd_irq(regs_t *r)
{
    uint8_t sc = inb(0x60);
    if (sc == 0xE0) {
        extended = true;
        return;
    }
    input_scancode(sc & 0x7F, sc & 0x80, extended);
    extended = false;
}

void kbd_init(void)
{
    while (inb(0x64) & 1)       /* flush anything the BIOS left behind */
        inb(0x60);
    irq_install(1, kbd_irq);
}
