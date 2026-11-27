/* RibOS 1.0 - paging and FPU setup.
 *
 * Every address is identity mapped (virtual == physical) so drivers can hand
 * buffer addresses straight to DMA hardware. The first 4 MiB use 4 KiB pages
 * so that page 0 can be left unmapped: a NULL pointer dereference then raises
 * a page fault instead of silently reading the real-mode interrupt table.
 * Everything above uses 4 MiB pages (PSE), covering RAM, the framebuffer and
 * PCI MMIO windows. */
#include "x86.h"

static uint32_t page_dir[1024] __attribute__((aligned(4096)));
static uint32_t low_table[1024] __attribute__((aligned(4096)));

void paging_init(void)
{
    for (int i = 0; i < 1024; i++)
        low_table[i] = (i * 4096) | 0x3;          /* present, writable */
    low_table[0] = 0;                              /* NULL guard page */

    page_dir[0] = (uint32_t)low_table | 0x3;
    for (int i = 1; i < 1024; i++)
        page_dir[i] = ((uint32_t)i << 22) | 0x83;  /* present, writable, 4 MiB */

    uint32_t cr0, cr4;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= 0x10;                                   /* PSE */
    __asm__ volatile("mov %0, %%cr4" :: "r"(cr4));
    __asm__ volatile("mov %0, %%cr3" :: "r"(page_dir));
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;                             /* PG */
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0));
}

void fpu_init(void)
{
    uint32_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 &= ~(1u << 2);        /* EM: no emulation */
    cr0 |= (1u << 1);         /* MP */
    cr0 |= (1u << 5);         /* NE: native FPU errors */
    cr0 &= ~(1u << 3);        /* TS */
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0));
    __asm__ volatile("fninit");
}
