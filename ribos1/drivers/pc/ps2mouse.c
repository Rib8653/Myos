/* RibOS 1.0 - PS/2 mouse driver (standard 3-byte packets on IRQ 12). */
#include "pc.h"

static uint8_t packet[3];
static int cycle;

static void wait_write(void)
{
    for (int i = 0; i < 100000; i++)
        if (!(inb(0x64) & 2))
            return;
}

static void wait_read(void)
{
    for (int i = 0; i < 100000; i++)
        if (inb(0x64) & 1)
            return;
}

static void mouse_write(uint8_t v)
{
    wait_write();
    outb(0x64, 0xD4);
    wait_write();
    outb(0x60, v);
}

static uint8_t mouse_read(void)
{
    wait_read();
    return inb(0x60);
}

static void mouse_irq(regs_t *r)
{
    uint8_t status = inb(0x64);
    if (!(status & 1))
        return;
    uint8_t b = inb(0x60);
    if (cycle == 0 && !(b & 0x08))
        return;     /* out of sync: bit 3 of the first byte is always set */
    packet[cycle++] = b;
    if (cycle < 3)
        return;
    cycle = 0;
    if (packet[0] & 0xC0)
        return;     /* overflow: discard */
    int dx = (int)packet[1] - ((packet[0] << 4) & 0x100);
    int dy = (int)packet[2] - ((packet[0] << 3) & 0x100);
    mouse_packet_t p = { .dx = dx, .dy = -dy, .buttons = packet[0] & 7 };   /* PS/2 y points up */
    mouse_push(&p);
}

bool mouse_init(void)
{
    wait_write();
    outb(0x64, 0xA8);           /* enable the auxiliary device */
    wait_write();
    outb(0x64, 0x20);           /* read controller configuration */
    uint8_t config = mouse_read();
    config |= 0x02;             /* IRQ 12 */
    config &= ~0x20;            /* mouse clock on */
    wait_write();
    outb(0x64, 0x60);
    wait_write();
    outb(0x60, config);

    mouse_write(0xF6);          /* defaults */
    uint8_t ack1 = mouse_read();
    mouse_write(0xF4);          /* enable data reporting */
    uint8_t ack2 = mouse_read();
    irq_install(12, mouse_irq);
    return ack1 == 0xFA || ack2 == 0xFA;
}

