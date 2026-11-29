/* RibOS - definitions private to the arm64 port. */
#pragma once
#include "kernel.h"

/* register frame saved by vectors.S */
typedef struct frame {
    uint64_t x[31];
    uint64_t sp_el0;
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
    bool      from_dtb, from_acpi;
    uintptr_t ecam;                 /* PCI Express configuration space */
    uint64_t  ecam_size;
    int       pci_bus_start, pci_bus_end;
    uint64_t  pci_mmio, pci_mmio_size;   /* 32-bit memory window for BARs */
    int       ncpus;                /* processors the firmware describes */
    uint64_t  cpu_mpidr[8];         /* their MPIDR affinity values */
} platform_info_t;
extern platform_info_t plat;

/* what UEFI told us before ExitBootServices (efi.c); kept in .data */
typedef struct efi_boot {
    bool      valid;
    uintptr_t dtb, rsdp;
    uint64_t  mem_bytes;
    uintptr_t heap_start, heap_end;     /* largest free RAM region */
    bool      gop;                      /* linear framebuffer from the firmware */
    uintptr_t fb;
    uint32_t  fb_width, fb_height, fb_pitch;
    bool      fb_rgb;                   /* red in the low byte (else blue) */
    char      vendor[40];
    int       boot_media;               /* 1 a CD, 2 a hard disk */
} efi_boot_t;
extern efi_boot_t efi_boot;

bool fdt_parse(const void *dtb);
bool acpi_parse(uintptr_t rsdp);
void mmu_init(void);
uint64_t *mmu_kernel_tables(void);       /* the level-0 table */
void user_exception(frame_t *f);         /* exceptions from programs (user.c) */
void gic_init(void);
void gic_enable(int intid);
void gic_handle_irq(void);
void gic_cpu_init(void);                 /* this processor's part of the GIC */
void timer_irq(void);
uint64_t timer_freq(void);
void timer_cpu_init(void);               /* this processor's timer */
void psci_cpu_on_call(uint64_t mpidr, uintptr_t entry, uint64_t ctx, int64_t *result);
#define MPIDR_AFF_MASK 0xFF00FFFFFFULL

#define TIMER_INTID 27              /* EL1 virtual timer (PPI 11) */
