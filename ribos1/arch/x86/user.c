/* RibOS - programs on x86: not yet. The loader reports this to the user. */
#include "user.h"

bool  arch_user_supported(void) { return false; }
void *arch_as_create(uintptr_t phys, size_t size) { (void)phys; (void)size; return NULL; }
void  arch_as_destroy(void *as) { (void)as; }
void  arch_frame_init(void *frame, uintptr_t entry, uintptr_t sp, uint64_t a0, uint64_t a1)
{
    (void)frame, (void)entry, (void)sp, (void)a0, (void)a1;
}
void  arch_frame_set_result(void *frame, uint64_t value) { (void)frame, (void)value; }
void  arch_frame_set_reg(void *frame, int reg, uint64_t value) { (void)frame, (void)reg, (void)value; }
int   arch_user_run(void *as, void *frame, uint32_t slice_ms) { (void)as, (void)frame, (void)slice_ms; return USER_EXITED; }
void  arch_sync_icache(void *p, size_t n) { (void)p, (void)n; }
const char *arch_user_fault(void) { return ""; }
uint64_t arch_user_fault_pc(void) { return 0; }
void  arch_as_set_noexec(void *as, size_t offset, size_t size) { (void)as, (void)offset, (void)size; }
