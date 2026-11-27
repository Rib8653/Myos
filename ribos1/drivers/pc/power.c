/* RibOS 1.0 - reboot and power off. */
#include "pc.h"

void power_reboot(void)
{
    cli();
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++)
        ;
    outb(0x64, 0xFE);               /* pulse the CPU reset line via the 8042 */
    outb(0xCF9, 0x06);              /* PCI reset control register */
    /* last resort: triple fault */
    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) null_idt = { 0, 0 };
    __asm__ volatile("lidt %0; int3" :: "m"(null_idt));
    for (;;)
        hlt();
}

void power_off(void)
{
    /* Without a full ACPI interpreter we use the well-known emulator ports. */
    outw(0x604, 0x2000);            /* QEMU (PIIX4 / Q35) */
    outw(0xB004, 0x2000);           /* Bochs, older QEMU */
    outw(0x4004, 0x3400);           /* VirtualBox */
}
