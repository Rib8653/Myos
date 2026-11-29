/* RibOS - what the program loader (kernel/proc.c) needs from each
 * architecture to run programs in user mode (arch/<arch>/user.c). */
#pragma once
#include "kernel.h"

#define USER_FRAME_MAX 1024         /* bytes for a program's saved registers */
#define USER_REGION_ALIGN (2u * 1024 * 1024)

/* why arch_user_run came back */
enum { USER_PREEMPTED, USER_BLOCKED, USER_EXITED, USER_FAULT };
/* what proc_syscall tells the architecture code */
enum { SYSCALL_DONE, SYSCALL_BLOCK, SYSCALL_EXIT };

bool  arch_user_supported(void);
/* an address space where [RIBOS_USER_BASE, +size) is the memory at phys */
void *arch_as_create(uintptr_t phys, size_t size);
void  arch_as_destroy(void *as);
void  arch_as_set_noexec(void *as, size_t offset, size_t size);  /* user code may not run there */
void  arch_frame_init(void *frame, uintptr_t entry, uintptr_t sp, uint64_t a0, uint64_t a1);
void  arch_frame_set_result(void *frame, uint64_t value);
void  arch_frame_set_reg(void *frame, int reg, uint64_t value);   /* x0-x30 on arm64 */
/* run the program until its time slice ends or it stops; returns USER_* */
int   arch_user_run(void *as, void *frame, uint32_t slice_ms);
void  arch_sync_icache(void *p, size_t n);
const char *arch_user_fault(void);
uint64_t arch_user_fault_pc(void);   /* where it happened */  /* what went wrong after USER_FAULT */

/* kernel/proc.c, called from the architecture's system call trap: args[0]
 * receives the result */
int proc_syscall(uint64_t nr, uint64_t *args);
/* user code jumped into memory it may not run: where to go instead (x64 programs) */
bool proc_exec_fault(uint64_t pc, uint64_t *to);
/* several processors: run a ready program for a slice (false: none ready),
 * wait for one, and whether the running one was ended meanwhile */
bool proc_run_one(void);
void proc_worker_wait(void);
bool proc_current_stopped(void);
