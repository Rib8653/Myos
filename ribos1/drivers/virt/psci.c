/* RibOS 1.0 - power control through PSCI firmware calls. */
#include "virt.h"

#define PSCI_SYSTEM_OFF   0x84000008
#define PSCI_SYSTEM_RESET 0x84000009

static void psci_call(uint64_t fn)
{
    register uint64_t x0 __asm__("x0") = fn;
    if (plat.psci == 2)
        __asm__ volatile("smc #0" : "+r"(x0) :: "x1", "x2", "x3", "memory");
    else if (plat.psci == 1)
        __asm__ volatile("hvc #0" : "+r"(x0) :: "x1", "x2", "x3", "memory");
}

void power_off(void) { psci_call(PSCI_SYSTEM_OFF); }

void power_reboot(void)
{
    cli();
    psci_call(PSCI_SYSTEM_RESET);
    for (;;)
        hlt();
}
