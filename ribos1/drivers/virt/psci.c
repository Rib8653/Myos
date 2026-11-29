/* RibOS - power control through PSCI firmware calls. */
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

/* CPU_ON: start another processor at entry (a physical address), with ctx in x0 */
void psci_cpu_on_call(uint64_t mpidr, uintptr_t entry, uint64_t ctx, int64_t *result)
{
    register uint64_t x0 __asm__("x0") = 0xC4000003;
    register uint64_t x1 __asm__("x1") = mpidr;
    register uint64_t x2 __asm__("x2") = entry;
    register uint64_t x3 __asm__("x3") = ctx;
    if (plat.psci == 2)
        __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "memory");
    else if (plat.psci == 1)
        __asm__ volatile("hvc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) :: "memory");
    else
        x0 = (uint64_t)-1;
    *result = (int64_t)x0;
}

void power_off(void) { psci_call(PSCI_SYSTEM_OFF); }

void power_reboot(void)
{
    cli();
    psci_call(PSCI_SYSTEM_RESET);
    for (;;)
        hlt();
}
