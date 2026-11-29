/* RibOS - several processors on arm64.
 *
 * The first processor starts the others with PSCI CPU_ON once the kernel is
 * set up (secondary_entry in boot.S gives each its own stack and turns its
 * MMU on). They then run programs: each takes a program that is ready and
 * not running anywhere else and runs it at EL0, so programs (and threads of
 * one program) run at the same time on different processors.
 *
 * The kernel itself (the desktop, files, drivers, system calls) was written
 * for one processor, so it runs on one processor at a time: whoever is in it
 * holds the kernel lock, a ticket lock (first come, first served). A
 * processor lets go of it only when it goes back to a program or waits for
 * an interrupt. The first processor runs the desktop and, while others are
 * running, leaves the programs to them. */
#include "arm64.h"
#include "proc.h"
#include "user.h"

uint8_t cpu_stacks[MAX_CPUS][65536] __attribute__((aligned(16)));   /* used from boot.S */
void secondary_entry(void);

static volatile int online[MAX_CPUS];
static int ncpus = 1;

int cpu_id(void) { return (int)sysreg_read(tpidr_el1); }
int cpu_count(void) { return ncpus; }

/* ---- the kernel lock ------------------------------------------------------------------- */

static struct {
    uint32_t next, serving;
    int owner;
} klock = { 0, 0, -1 };

void kernel_lock(void)
{
    uint32_t me = __atomic_fetch_add(&klock.next, 1, __ATOMIC_RELAXED);
    while (__atomic_load_n(&klock.serving, __ATOMIC_ACQUIRE) != me)
        __asm__ volatile("yield");
    klock.owner = cpu_id();
}

void kernel_unlock(void)
{
    if (klock.owner != cpu_id())
        panic("kernel_unlock on processor %d, but processor %d has the lock", cpu_id(), klock.owner);
    klock.owner = -1;
    __atomic_store_n(&klock.serving, klock.serving + 1, __ATOMIC_RELEASE);
}

void kernel_yield(void)
{
    if (__atomic_load_n(&klock.next, __ATOMIC_RELAXED) != klock.serving + 1) {   /* someone is waiting */
        kernel_unlock();
        kernel_lock();
    }
}

/* interrupts are masked: wait for one without the lock, then take it back */
void cpu_idle(void)
{
    kernel_unlock();
    __asm__ volatile("wfi" ::: "memory");
    kernel_lock();
    sti();
}

void smp_kick(void)
{
    if (ncpus > 1)
        __asm__ volatile("dsb ish; sev" ::: "memory");
}

/* ---- the other processors -------------------------------------------------------------- */

void secondary_main(int n) __attribute__((noreturn));
void secondary_main(int n)
{
    gic_cpu_init();
    timer_cpu_init();
    __atomic_store_n(&online[n], 1, __ATOMIC_RELEASE);
    kernel_lock();
    for (;;) {
        if (!proc_run_one())
            proc_worker_wait();
    }
}

/* wait for work without the lock: the timer (1000 times a second) or a
 * kick from smp_kick() wakes the processor */
void proc_worker_wait(void)
{
    kernel_unlock();
    sti();                                      /* its timer interrupt only touches its own timer */
    __asm__ volatile("wfe" ::: "memory");
    cli();
    kernel_lock();
}

void smp_start(void)
{
    if (strstr(boot_info.cmdline, "nosmp") || plat.ncpus < 2 || !plat.psci)
        return;
    uint64_t me = sysreg_read(mpidr_el1) & MPIDR_AFF_MASK;
    int n = 1;
    for (int i = 0; i < plat.ncpus && n < MAX_CPUS; i++) {
        if (plat.cpu_mpidr[i] == me)
            continue;
        int64_t r;
        psci_cpu_on_call(plat.cpu_mpidr[i], (uintptr_t)secondary_entry, n, &r);
        if (r != 0) {
            kprintf("smp: processor %lx did not start (PSCI says %ld)\n", (unsigned long)plat.cpu_mpidr[i], (long)r);
            continue;
        }
        /* it needs the kernel lock for the last step, which this processor holds */
        uint32_t t0 = timer_ms();
        while (!__atomic_load_n(&online[n], __ATOMIC_ACQUIRE) && timer_ms() - t0 < 1000)
            ;
        if (!online[n]) {
            kprintf("smp: processor %lx started but did not report in\n", (unsigned long)plat.cpu_mpidr[i]);
            continue;
        }
        n++;
        __atomic_store_n(&ncpus, n, __ATOMIC_RELEASE);
    }
    kprintf("smp: %d processors running\n", ncpus);
}
