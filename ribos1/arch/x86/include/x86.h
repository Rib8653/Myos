/* RibOS 1.0 - definitions private to the x86 port. */
#pragma once
#include "kernel.h"

typedef struct regs {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags;
} regs_t;

typedef void (*irq_handler_t)(regs_t *r);

void gdt_init(void);
void idt_init(void);
void irq_install(int irq, irq_handler_t handler);
void paging_init(void);
void fpu_init(void);

/* framebuffer set up by the boot loader (GRUB's VBE support), if any */
typedef struct {
    bool     present;
    uint32_t addr, pitch, width, height, bpp;
} x86_boot_fb_t;
extern x86_boot_fb_t x86_boot_fb;
