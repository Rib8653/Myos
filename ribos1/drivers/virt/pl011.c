/* RibOS 1.0 - ARM PL011 UART, used as the kernel log. */
#include "virt.h"

static uintptr_t uart = 0x09000000;

void serial_set_base(uintptr_t base) { if (base) uart = base; }
void serial_init(void) { /* QEMU's PL011 needs no set-up; firmware already did it on real boards */ }

void serial_putc(char c)
{
    for (int i = 0; i < 100000 && (mmio_read32(uart + 0x18) & (1 << 5)); i++)   /* TX FIFO full */
        ;
    mmio_write32(uart, (uint8_t)c);
}

void serial_write(const char *s)
{
    for (; *s; s++) {
        if (*s == '\n')
            serial_putc('\r');
        serial_putc(*s);
    }
}
