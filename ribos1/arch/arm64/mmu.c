/* RibOS - arm64 MMU set-up.
 *
 * Like the x86 port, RibOS identity maps memory (virtual == physical), here
 * with 1 GiB blocks covering the first TiB (4 KiB granule, 48-bit
 * addresses: one level-0 table and two level-1 tables). Programs live from
 * 1 TiB up, in level-0 entries of their own (see user.c); the kernel's
 * mappings are out of their reach. On QEMU's virt
 * machine the first GiB holds the devices and is mapped as Device memory, RAM
 * starts at 1 GiB and is normal cacheable memory, and from 256 GiB up lie the
 * PCI Express configuration space and memory windows (Device memory again).
 * The MMU has to be on before C code does unaligned accesses: with it off,
 * every access is a Device access and unaligned ones fault. */
#include "arm64.h"

static uint64_t l0_table[512] __attribute__((aligned(4096)));
static uint64_t l1_tables[2][512] __attribute__((aligned(4096)));

#define ATTR_DEVICE 0               /* MAIR index 0: Device-nGnRnE */
#define ATTR_NORMAL 1               /* MAIR index 1: Normal, write-back cacheable */
#define BLOCK       0x1
#define TABLE       0x3
#define AF          (1ULL << 10)
#define SH_INNER    (3ULL << 8)
#define PXN         (1ULL << 53)
#define UXN         (1ULL << 54)

uint64_t *mmu_kernel_tables(void) { return l0_table; }

void mmu_init(void)
{
    for (uint64_t i = 0; i < 1024; i++) {
        uint64_t addr = i << 30;
        bool ram = i >= 1 && i < 256;
        l1_tables[i / 512][i % 512] = addr | BLOCK | AF | UXN |
            (ram ? (ATTR_NORMAL << 2) | SH_INNER : (ATTR_DEVICE << 2) | PXN);
    }
    l0_table[0] = (uint64_t)l1_tables[0] | TABLE;
    l0_table[1] = (uint64_t)l1_tables[1] | TABLE;

    uint64_t mair = (0x00ULL << (8 * ATTR_DEVICE)) | (0xFFULL << (8 * ATTR_NORMAL));
    uint64_t parange = sysreg_read(id_aa64mmfr0_el1) & 0xF;
    if (parange > 5)
        parange = 5;
    uint64_t tcr = 16                   /* T0SZ: 48-bit addresses */
                 | (1ULL << 8)          /* IRGN0: write-back */
                 | (1ULL << 10)         /* ORGN0: write-back */
                 | (3ULL << 12)         /* SH0: inner shareable */
                 | (0ULL << 14)         /* TG0: 4 KiB */
                 | (1ULL << 23)         /* EPD1: no TTBR1 walks */
                 | (parange << 32);     /* IPS */

    sysreg_write(mair_el1, mair);
    sysreg_write(tcr_el1, tcr);
    sysreg_write(ttbr0_el1, (uint64_t)l0_table);
    __asm__ volatile("dsb ish; tlbi vmalle1; dsb ish; isb" ::: "memory");

    uint64_t sctlr = sysreg_read(sctlr_el1);
    sctlr |= (1 << 0) | (1 << 2) | (1 << 12);   /* M, C, I */
    sctlr &= ~(1ULL << 1);                      /* no alignment faults */
    sysreg_write(sctlr_el1, sctlr);
    __asm__ volatile("isb" ::: "memory");
}
