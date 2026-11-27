/* RibOS 1.0 - 8253/8254 programmable interval timer. */
#include "x86.h"

static volatile uint32_t ticks_ms;
static uint32_t ms_per_tick = 1;

static void timer_irq(regs_t *r)
{
    ticks_ms += ms_per_tick;
}

void timer_init(uint32_t hz)
{
    uint32_t divisor = 1193182 / hz;
    ms_per_tick = 1000 / hz;
    outb(0x43, 0x36);
    outb(0x40, divisor & 0xFF);
    outb(0x40, divisor >> 8);
    irq_install(0, timer_irq);
}

uint32_t timer_ms(void) { return ticks_ms; }
