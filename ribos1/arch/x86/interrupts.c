/* RibOS 1.0 - IDT, CPU exceptions and the 8259 PIC. */
#include "x86.h"

struct idt_entry {
    uint16_t base_lo, sel;
    uint8_t  zero, flags;
    uint16_t base_hi;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr ip;
static irq_handler_t irq_handlers[16];
extern uint32_t isr_stub_table[48];
extern void idt_flush(struct idt_ptr *p);

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1

static const char *const exception_names[32] = {
    "Divide error", "Debug", "Non-maskable interrupt", "Breakpoint",
    "Overflow", "Bound range exceeded", "Invalid opcode", "Device not available",
    "Double fault", "Coprocessor segment overrun", "Invalid TSS", "Segment not present",
    "Stack-segment fault", "General protection fault", "Page fault", "Reserved",
    "x87 floating-point error", "Alignment check", "Machine check", "SIMD floating-point error",
    "Virtualization error", "Control protection error", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor injection", "VMM communication", "Security exception", "Reserved",
};

static void set_gate(int n, uint32_t base)
{
    idt[n].base_lo = base & 0xFFFF;
    idt[n].base_hi = base >> 16;
    idt[n].sel = 0x08;
    idt[n].zero = 0;
    idt[n].flags = 0x8E;    /* present, ring 0, 32-bit interrupt gate */
}

static void pic_remap(void)
{
    outb(PIC1_CMD, 0x11); io_wait();
    outb(PIC2_CMD, 0x11); io_wait();
    outb(PIC1_DATA, 0x20); io_wait();   /* IRQ 0-7  -> vectors 32-39 */
    outb(PIC2_DATA, 0x28); io_wait();   /* IRQ 8-15 -> vectors 40-47 */
    outb(PIC1_DATA, 4); io_wait();
    outb(PIC2_DATA, 2); io_wait();
    outb(PIC1_DATA, 1); io_wait();
    outb(PIC2_DATA, 1); io_wait();
    outb(PIC1_DATA, 0xFB);              /* everything masked except the cascade */
    outb(PIC2_DATA, 0xFF);
}

static void irq_unmask(int irq)
{
    uint16_t port = irq < 8 ? PIC1_DATA : PIC2_DATA;
    outb(port, inb(port) & ~(1 << (irq & 7)));
}

void irq_install(int irq, irq_handler_t handler)
{
    irq_handlers[irq] = handler;
    irq_unmask(irq);
}

void idt_init(void)
{
    pic_remap();
    for (int i = 0; i < 48; i++)
        set_gate(i, isr_stub_table[i]);
    ip.limit = sizeof(idt) - 1;
    ip.base = (uint32_t)&idt;
    idt_flush(&ip);
}

static uint8_t pic_isr(uint16_t cmd_port)
{
    outb(cmd_port, 0x0B);
    return inb(cmd_port);
}

void isr_dispatch(regs_t *r)
{
    if (r->int_no < 32) {
        uint32_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        panic("%s (exception %u)\n"
              "EIP=%08x  CS=%04x  EFLAGS=%08x  ERR=%08x  CR2=%08x\n"
              "EAX=%08x  EBX=%08x  ECX=%08x  EDX=%08x\n"
              "ESI=%08x  EDI=%08x  EBP=%08x",
              exception_names[r->int_no], r->int_no, r->eip, r->cs, r->eflags,
              r->err_code, cr2, r->eax, r->ebx, r->ecx, r->edx, r->esi, r->edi, r->ebp);
    }

    int irq = r->int_no - 32;
    if (irq == 7 && !(pic_isr(PIC1_CMD) & 0x80))
        return;                           /* spurious, no EOI */
    if (irq == 15 && !(pic_isr(PIC2_CMD) & 0x80)) {
        outb(PIC1_CMD, 0x20);             /* spurious on the slave: EOI the master only */
        return;
    }
    if (irq_handlers[irq])
        irq_handlers[irq](r);
    if (irq >= 8)
        outb(PIC2_CMD, 0x20);
    outb(PIC1_CMD, 0x20);
}
