/* RibOS - the 32-bit PC port runs on one processor: the kernel lock is not
 * needed and the others are left switched off. */
#include "kernel.h"
#include "user.h"

int  cpu_id(void) { return 0; }
int  cpu_count(void) { return 1; }
void smp_start(void) {}
void kernel_lock(void) {}
void kernel_unlock(void) {}
void kernel_yield(void) {}
void smp_kick(void) {}
void cpu_idle(void) { arch_idle(); }
void proc_worker_wait(void) {}
