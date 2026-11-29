/* RibOS - programs on arm64: they run at EL0 with their own level-0 page
 * table, which shares the kernel's identity map (inaccessible from EL0) and
 * maps the program's memory at RIBOS_USER_BASE in 2 MiB blocks. */
#include "arm64.h"
#include "user.h"
#include "abi.h"

typedef struct { uint64_t r[21]; } kctx_t;
int  user_resume(void *frame, kctx_t *k);
void user_exit(kctx_t *k, int reason) __attribute__((noreturn));

/* what each processor is running */
static struct {
    kctx_t kctx;
    frame_t *saved;
    uint32_t slice_start, slice_len;
    bool running;
    char fault[160];
    uint64_t fault_pc;
} cpus[MAX_CPUS];
#define ME (&cpus[cpu_id()])

#define BLOCK       0x1
#define TABLE       0x3
#define AF          (1ULL << 10)
#define SH_INNER    (3ULL << 8)
#define AP_EL0_RW   (1ULL << 6)
#define PXN         (1ULL << 53)
#define UXN         (1ULL << 54)
#define ATTR_NORMAL 1

typedef struct { uint64_t *l0, *l1, *l2; void *raw; } as_t;

bool arch_user_supported(void) { return true; }

void *arch_as_create(uintptr_t phys, size_t size)
{
    if ((phys & (USER_REGION_ALIGN - 1)) || size > 512 * (size_t)USER_REGION_ALIGN)
        return NULL;
    as_t *as = kzalloc(sizeof *as);
    void *raw = kzalloc(4 * 4096);
    if (!as || !raw) {
        kfree(as);
        kfree(raw);
        return NULL;
    }
    uintptr_t t = ALIGN_UP((uintptr_t)raw, 4096);
    as->raw = raw;
    as->l0 = (uint64_t *)t;
    as->l1 = (uint64_t *)(t + 4096);
    as->l2 = (uint64_t *)(t + 8192);
    uint64_t *k = mmu_kernel_tables();
    as->l0[0] = k[0];
    as->l0[1] = k[1];
    as->l0[(RIBOS_USER_BASE >> 39) & 511] = (uint64_t)as->l1 | TABLE;
    as->l1[(RIBOS_USER_BASE >> 30) & 511] = (uint64_t)as->l2 | TABLE;
    for (size_t i = 0; i < size / USER_REGION_ALIGN; i++)
        as->l2[i] = (phys + i * USER_REGION_ALIGN) | BLOCK | AF | SH_INNER | (ATTR_NORMAL << 2) | AP_EL0_RW | PXN;
    dsb();
    return as;
}

void arch_as_set_noexec(void *p, size_t offset, size_t size)
{
    as_t *as = p;
    for (size_t i = offset / USER_REGION_ALIGN; i < (offset + size + USER_REGION_ALIGN - 1) / USER_REGION_ALIGN && i < 512; i++)
        as->l2[i] |= UXN;
    dsb();
}

void arch_as_destroy(void *p)
{
    as_t *as = p;
    if (!as)
        return;
    kfree(as->raw);
    kfree(as);
}

void arch_frame_init(void *frame, uintptr_t entry, uintptr_t sp, uint64_t a0, uint64_t a1)
{
    frame_t *f = frame;
    memset(f, 0, sizeof *f);
    f->x[0] = a0;
    f->x[1] = a1;
    f->sp_el0 = sp;
    f->elr = entry;
    f->spsr = 0;                    /* EL0t, interrupts on */
}

void arch_frame_set_result(void *frame, uint64_t value) { ((frame_t *)frame)->x[0] = value; }
void arch_frame_set_reg(void *frame, int reg, uint64_t value) { if (reg >= 0 && reg <= 30) ((frame_t *)frame)->x[reg] = value; }

static void flush_tlb(void) { __asm__ volatile("dsb ish; tlbi vmalle1; dsb ish; isb" ::: "memory"); }

/* Runs a program until it stops (see user.S). The caller holds the kernel
 * lock; it is let go while the program runs and taken back by whatever
 * brings the processor back into the kernel (user_exception). */
int arch_user_run(void *p, void *frame, uint32_t slice_ms)
{
    as_t *as = p;
    uint32_t daif = irq_save();
    ME->saved = frame;
    ME->slice_start = timer_ms();
    ME->slice_len = slice_ms;
    sysreg_write(ttbr0_el1, (uint64_t)as->l0);
    flush_tlb();
    ME->running = true;
    kernel_unlock();
    int reason = user_resume(frame, &ME->kctx);
    ME->running = false;
    sysreg_write(ttbr0_el1, (uint64_t)mmu_kernel_tables());
    flush_tlb();
    irq_restore(daif);
    return reason;
}

void arch_sync_icache(void *p, size_t n)
{
    uint64_t ctr = sysreg_read(ctr_el0);
    uintptr_t line = 4u << ((ctr >> 16) & 0xF);
    for (uintptr_t a = (uintptr_t)p & ~(line - 1); a < (uintptr_t)p + n; a += line)
        __asm__ volatile("dc cvau, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb ish; ic iallu; dsb ish; isb" ::: "memory");
}

const char *arch_user_fault(void) { return ME->fault; }
uint64_t arch_user_fault_pc(void) { return ME->fault_pc; }

/* stop the program: back to arch_user_run, still holding the kernel lock */
static void leave(frame_t *f, int reason)
{
    memcpy(ME->saved, f, sizeof *f);
    user_exit(&ME->kctx, reason);
}

static const char *what(uint32_t ec)
{
    switch (ec) {
    case 0x00: return "an unknown instruction";
    case 0x20: return "a jump to an address it may not use";
    case 0x22: return "a misaligned jump";
    case 0x24: return "an access to memory it may not use";
    case 0x26: return "a misaligned stack";
    case 0x3C: return "a breakpoint";
    default:   return "an error";
    }
}

static void back_to_program(void) { kernel_unlock(); }

void user_exception(frame_t *f)
{
    kernel_lock();
    if (!ME->running)
        panic("exception from EL0 with no program running");
    if (f->type == 9) {                         /* an interrupt */
        gic_handle_irq();
        if (timer_ms() - ME->slice_start >= ME->slice_len || proc_current_stopped())
            leave(f, USER_PREEMPTED);
        back_to_program();
        return;
    }
    uint32_t ec = (f->esr >> 26) & 0x3F;
    if (ec == 0x15) {                           /* SVC: a system call */
        sti();
        int r = proc_syscall(f->x[8], f->x);
        cli();
        if (r == SYSCALL_BLOCK)
            leave(f, USER_BLOCKED);
        if (r == SYSCALL_EXIT)
            leave(f, USER_EXITED);
        if (timer_ms() - ME->slice_start >= ME->slice_len || proc_current_stopped())
            leave(f, USER_PREEMPTED);
        back_to_program();
        return;
    }
    uint64_t to;
    if (ec == 0x20 && proc_exec_fault(f->elr, &to)) {
        f->x[16] = f->elr;                  /* the x64 code it wanted to run */
        f->elr = to;
        back_to_program();
        return;
    }
    uint64_t pc = f->elr - RIBOS_USER_BASE, addr = f->far;
    ME->fault_pc = f->elr;
    ksnprintf(ME->fault, sizeof ME->fault, "The program stopped at %s (offset %lx, address %lx, code %x).", what(ec),
              (unsigned long)pc, (unsigned long)addr, (unsigned)ec);
    leave(f, USER_FAULT);
}
