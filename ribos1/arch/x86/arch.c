/* RibOS 1.0 - x86 start-up: read the Multiboot information, set up the
 * CPU tables and hand over to the architecture independent kmain(). */
#include "x86.h"
#include "drivers.h"

boot_info_t boot_info;
x86_boot_fb_t x86_boot_fb;
extern char kernel_start[], kernel_end[];

typedef struct {
    uint32_t flags, mem_lower, mem_upper, boot_device, cmdline, mods_count, mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length, mmap_addr, drives_length, drives_addr, config_table;
    uint32_t boot_loader_name, apm_table;
    uint32_t vbe_control_info, vbe_mode_info;
    uint16_t vbe_mode, vbe_interface_seg, vbe_interface_off, vbe_interface_len;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch, framebuffer_width, framebuffer_height;
    uint8_t  framebuffer_bpp, framebuffer_type;
} __attribute__((packed)) multiboot_info_t;

typedef struct {
    uint32_t size;
    uint64_t addr, len;
    uint32_t type;
} __attribute__((packed)) mmap_entry_t;

static void parse_multiboot(uint32_t magic, multiboot_info_t *mbi)
{
    if (magic != 0x2BADB002)
        panic("RibOS must be started by a Multiboot boot loader (magic %08x)", magic);

    if (mbi->flags & (1 << 2))
        strlcpy(boot_info.cmdline, (const char *)mbi->cmdline, sizeof boot_info.cmdline);
    if (mbi->flags & (1 << 9))
        strlcpy(boot_info.loader, (const char *)mbi->boot_loader_name, sizeof boot_info.loader);
    else
        strlcpy(boot_info.loader, "unknown", sizeof boot_info.loader);
    strlcpy(boot_info.machine, "IBM PC compatible", sizeof boot_info.machine);
    boot_info.safe_mode = strstr(boot_info.cmdline, "safe") != NULL;

    uint32_t kend = ALIGN_UP((uint32_t)kernel_end, 4096);
    uint32_t heap_start = 0, heap_end = 0;
    if (mbi->flags & (1 << 6)) {
        uint32_t p = mbi->mmap_addr, end = mbi->mmap_addr + mbi->mmap_length;
        while (p < end) {
            mmap_entry_t *e = (mmap_entry_t *)p;
            if (e->type == 1 && e->addr < 0x100000000ULL) {
                uint32_t base = (uint32_t)e->addr;
                uint64_t top64 = e->addr + e->len;
                uint32_t top = top64 > 0xFFFFF000ULL ? 0xFFFFF000u : (uint32_t)top64;
                if (base >= 0x100000)
                    boot_info.mem_kb += (top - base) / 1024;
                if (base <= kend && top > kend && top - kend > heap_end - heap_start) {
                    heap_start = kend;
                    heap_end = top;
                }
            }
            p += e->size + 4;
        }
    }
    if (!heap_end && (mbi->flags & 1)) {
        heap_start = kend;
        heap_end = 0x100000 + mbi->mem_upper * 1024;
        boot_info.mem_kb = mbi->mem_upper;
    }
    boot_info.mem_kb += 640;
    boot_info.heap_start = heap_start;
    boot_info.heap_end = heap_end;

    if ((mbi->flags & (1 << 12)) && mbi->framebuffer_type == 1 && mbi->framebuffer_addr < 0x100000000ULL) {
        x86_boot_fb.present = true;
        x86_boot_fb.addr = (uint32_t)mbi->framebuffer_addr;
        x86_boot_fb.pitch = mbi->framebuffer_pitch;
        x86_boot_fb.width = mbi->framebuffer_width;
        x86_boot_fb.height = mbi->framebuffer_height;
        x86_boot_fb.bpp = mbi->framebuffer_bpp;
    }
}

void arch_start(uint32_t magic, multiboot_info_t *mbi)
{
    serial_init();
    kprintf("\nRibOS %s (x86) starting\n", RIBOS_VERSION);
    parse_multiboot(magic, mbi);
    gdt_init();
    idt_init();
    paging_init();
    fpu_init();
    kmain();
}

uint64_t arch_cycles(void)
{
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

const char *arch_name(void) { return "x86 (32-bit)"; }

void arch_cpu_describe(char *buf, size_t n)
{
    uint32_t a, b, c, d, regs[12];
    cpuid(0x80000000, &a, &b, &c, &d);
    if (a >= 0x80000004) {
        for (int i = 0; i < 3; i++)
            cpuid(0x80000002 + i, &regs[i * 4], &regs[i * 4 + 1], &regs[i * 4 + 2], &regs[i * 4 + 3]);
        char brand[49];
        memcpy(brand, regs, 48);
        brand[48] = 0;
        const char *p = brand;
        while (*p == ' ')
            p++;
        strlcpy(buf, p, n);
    } else {
        uint32_t v[3];
        cpuid(0, &a, &v[0], &v[2], &v[1]);
        char vendor[13];
        memcpy(vendor, v, 12);
        vendor[12] = 0;
        ksnprintf(buf, n, "%s processor", vendor);
    }
}
