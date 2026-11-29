/* RibOS - the ARM generic timer.
 * Time is read straight from the virtual counter; the timer interrupt only
 * exists to wake the CPU from WFI so the desktop stays responsive. */
#include "arm64.h"

static uint64_t freq, interval;

uint64_t timer_freq(void) { return freq; }

void timer_init(uint32_t hz)
{
    freq = sysreg_read(cntfrq_el0);
    if (!freq)
        freq = 62500000;
    interval = freq / hz;
    sysreg_write(cntv_tval_el0, interval);
    sysreg_write(cntv_ctl_el0, 1);          /* enable, interrupt unmasked */
    gic_enable(TIMER_INTID);
}

/* another processor: the same tick, from its own timer */
void timer_cpu_init(void)
{
    sysreg_write(cntv_tval_el0, interval);
    sysreg_write(cntv_ctl_el0, 1);
    gic_enable(TIMER_INTID);
}

void timer_irq(void)
{
    sysreg_write(cntv_tval_el0, interval);
}

uint32_t timer_ms(void)
{
    __asm__ volatile("isb");
    uint64_t c = sysreg_read(cntvct_el0);
    return (uint32_t)((c / freq) * 1000 + (c % freq) * 1000 / freq);
}

uint64_t arch_cycles(void) { return sysreg_read(cntvct_el0); }
