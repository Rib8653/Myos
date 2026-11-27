/* RibOS 1.0 - Global Descriptor Table: a flat 4 GiB memory model. */
#include "x86.h"

struct gdt_entry {
    uint16_t limit_lo, base_lo;
    uint8_t  base_mid, access, gran, base_hi;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct gdt_entry gdt[5];
static struct gdt_ptr gp;
extern void gdt_flush(struct gdt_ptr *p);

static void set_entry(int i, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran)
{
    gdt[i].base_lo  = base & 0xFFFF;
    gdt[i].base_mid = (base >> 16) & 0xFF;
    gdt[i].base_hi  = (base >> 24) & 0xFF;
    gdt[i].limit_lo = limit & 0xFFFF;
    gdt[i].gran     = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[i].access   = access;
}

void gdt_init(void)
{
    set_entry(0, 0, 0, 0, 0);                  /* null */
    set_entry(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);   /* 0x08 kernel code */
    set_entry(2, 0, 0xFFFFFFFF, 0x92, 0xCF);   /* 0x10 kernel data */
    set_entry(3, 0, 0xFFFFFFFF, 0xFA, 0xCF);   /* 0x1B user code (reserved for later) */
    set_entry(4, 0, 0xFFFFFFFF, 0xF2, 0xCF);   /* 0x23 user data (reserved for later) */
    gp.limit = sizeof(gdt) - 1;
    gp.base = (uint32_t)&gdt;
    gdt_flush(&gp);
}
