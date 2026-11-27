/* RibOS 1.0 - AArch64 (arm64) specifics. */
#pragma once
#include <stdint.h>

#define ARCH_ARM64 1

#define sysreg_read(r) ({ uint64_t _v; __asm__ volatile("mrs %0, " #r : "=r"(_v)); _v; })
#define sysreg_write(r, v) __asm__ volatile("msr " #r ", %0" :: "r"((uint64_t)(v)) : "memory")

static inline void cli(void) { __asm__ volatile("msr daifset, #2" ::: "memory"); }
static inline void sti(void) { __asm__ volatile("msr daifclr, #2" ::: "memory"); }
static inline void hlt(void) { __asm__ volatile("wfi" ::: "memory"); }
static inline uint32_t irq_save(void)
{
    uint64_t daif;
    __asm__ volatile("mrs %0, daif; msr daifset, #2" : "=r"(daif) :: "memory");
    return (uint32_t)daif;
}
static inline void irq_restore(uint32_t daif) { if (!(daif & (1 << 7))) sti(); }
/* WFI wakes up for a pending interrupt even while it is masked, so waiting
 * with interrupts masked and unmasking afterwards cannot miss a wake-up. */
static inline void arch_idle(void) { __asm__ volatile("wfi; msr daifclr, #2" ::: "memory"); }

static inline void dsb(void) { __asm__ volatile("dsb sy" ::: "memory"); }
static inline void dmb(void) { __asm__ volatile("dmb sy" ::: "memory"); }

/* Device registers are accessed with single, plain load/store instructions
 * (no pairs, no write-back) so that hypervisors can emulate them. */
static inline uint8_t mmio_read8(uintptr_t a)
{ uint32_t v; __asm__ volatile("ldrb %w0, [%1]" : "=r"(v) : "r"(a) : "memory"); return v; }
static inline uint16_t mmio_read16(uintptr_t a)
{ uint32_t v; __asm__ volatile("ldrh %w0, [%1]" : "=r"(v) : "r"(a) : "memory"); return v; }
static inline uint32_t mmio_read32(uintptr_t a)
{ uint32_t v; __asm__ volatile("ldr %w0, [%1]" : "=r"(v) : "r"(a) : "memory"); return v; }
static inline void mmio_write8(uintptr_t a, uint8_t v)
{ __asm__ volatile("strb %w0, [%1]" :: "r"((uint32_t)v), "r"(a) : "memory"); }
static inline void mmio_write16(uintptr_t a, uint16_t v)
{ __asm__ volatile("strh %w0, [%1]" :: "r"((uint32_t)v), "r"(a) : "memory"); }
static inline void mmio_write32(uintptr_t a, uint32_t v)
{ __asm__ volatile("str %w0, [%1]" :: "r"(v), "r"(a) : "memory"); }
