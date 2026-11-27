/* RibOS 1.0 - definitions private to the arm64 port. */
#pragma once
#include "kernel.h"

/* register frame saved by vectors.S */
typedef struct frame {
    uint64_t x[31];
    uint64_t pad0;
    uint64_t elr, spsr, esr, far, type, pad1;
    __uint128_t q[32];
    uint64_t fpcr, fpsr;
} frame_t;
_Static_assert(sizeof(frame_t) == 832, "frame layout must match vectors.S");

/* what the device tree (or the QEMU virt defaults) told us about the machine */
#define MAX_VIRTIO 32
typedef struct platform_info {
    char      model[64];
    char      bootargs[128];
    uint64_t  mem_base, mem_size;
    uintptr_t uart, rtc, fwcfg;
    int       gic_version;
    uintptr_t gic_dist, gic_cpu, gic_redist;
    uintptr_t virtio[MAX_VIRTIO];
    int       nvirtio;
    int       psci;                 /* 0 none, 1 HVC, 2 SMC */
    bool      from_dtb;
} platform_info_t;
extern platform_info_t plat;

bool fdt_parse(const void *dtb);
void mmu_init(void);
void gic_init(void);
void gic_enable(int intid);
void gic_handle_irq(void);
void timer_irq(void);
uint64_t timer_freq(void);

#define TIMER_INTID 27              /* EL1 virtual timer (PPI 11) */
