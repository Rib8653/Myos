/* RibOS - arm64 start-up: MMU, device tree, interrupt controller, then
 * the architecture independent kmain(). */
#include "arm64.h"
#include "drivers.h"

boot_info_t boot_info;
platform_info_t plat;
extern char kernel_start[], kernel_end[];
void serial_set_base(uintptr_t base);

static void virt_defaults(void)
{
    /* the memory map of QEMU's "virt" machine, used if there is no DTB */
    strlcpy(plat.model, "QEMU virt (assumed)", sizeof plat.model);
    plat.mem_base = 0x40000000;
    plat.mem_size = 128 * 1024 * 1024;
    plat.uart = 0x09000000;
    plat.rtc = 0x09010000;
    plat.fwcfg = 0x09020000;
    plat.gic_version = 2;
    plat.gic_dist = 0x08000000;
    plat.gic_cpu = 0x08010000;
    plat.gic_redist = 0x080A0000;
    plat.nvirtio = MAX_VIRTIO;
    for (int i = 0; i < MAX_VIRTIO; i++)
        plat.virtio[i] = 0x0A000000 + i * 0x200;
    plat.psci = 1;
}

void arch_start(uintptr_t dtb)
{
    mmu_init();
    virt_defaults();
    if (efi_boot.valid) {
        /* UEFI hands over either a device tree or ACPI tables */
        if (!(dtb && fdt_parse((const void *)dtb)) && efi_boot.rsdp)
            acpi_parse(efi_boot.rsdp);
    } else if (!fdt_parse((const void *)dtb)) {
        fdt_parse((const void *)0x40000000);      /* where QEMU puts it for ELF kernels */
    }
    serial_set_base(plat.uart);
    serial_init();
    kprintf("\nRibOS %s (arm64) starting via %s, hardware described by %s\n", RIBOS_VERSION,
            efi_boot.valid ? "UEFI" : "a Linux-style loader",
            plat.from_dtb ? "a device tree" : plat.from_acpi ? "ACPI" : "nothing (assuming QEMU virt)");

    if (!strcmp(plat.model, "linux,dummy-virt"))
        strlcpy(plat.model, "QEMU virt machine", sizeof plat.model);
    strlcpy(boot_info.machine, plat.model, sizeof boot_info.machine);
    strlcpy(boot_info.cmdline, plat.bootargs, sizeof boot_info.cmdline);
    boot_info.safe_mode = strstr(boot_info.cmdline, "safe") != NULL;
    if (efi_boot.valid) {
        /* use the largest free region in the firmware's memory map, so the
         * firmware's own tables (ACPI, device tree) stay intact */
        ksnprintf(boot_info.loader, sizeof boot_info.loader, "UEFI (%s)",
                  efi_boot.vendor[0] ? efi_boot.vendor : "firmware");
        boot_info.mem_kb = efi_boot.mem_bytes / 1024;
        boot_info.boot_media = efi_boot.boot_media;
        boot_info.heap_start = ALIGN_UP(efi_boot.heap_start, 4096);
        boot_info.heap_end = efi_boot.heap_end;
    } else {
        strlcpy(boot_info.loader, "arm64 boot image", sizeof boot_info.loader);
        boot_info.mem_kb = plat.mem_size / 1024;
        boot_info.heap_start = ALIGN_UP((uintptr_t)kernel_end, 4096);
        boot_info.heap_end = plat.mem_base + plat.mem_size;
    }
    if (boot_info.heap_end > (256ULL << 30))
        boot_info.heap_end = 256ULL << 30;        /* what the MMU maps as RAM */

    gic_init();
    kmain();
}

const char *arch_name(void) { return "arm64"; }

void arch_cpu_describe(char *buf, size_t n)
{
    uint64_t midr = sysreg_read(midr_el1);
    uint32_t impl = (midr >> 24) & 0xFF, part = (midr >> 4) & 0xFFF;
    uint32_t var = (midr >> 20) & 0xF, rev = midr & 0xF;
    static const struct { uint16_t part; const char *name; } arm_parts[] = {
        { 0xD03, "Cortex-A53" }, { 0xD04, "Cortex-A35" }, { 0xD05, "Cortex-A55" }, { 0xD07, "Cortex-A57" },
        { 0xD08, "Cortex-A72" }, { 0xD09, "Cortex-A73" }, { 0xD0A, "Cortex-A75" }, { 0xD0B, "Cortex-A76" },
        { 0xD0C, "Neoverse N1" }, { 0xD0D, "Cortex-A77" }, { 0xD40, "Neoverse V1" }, { 0xD41, "Cortex-A78" },
        { 0xD44, "Cortex-X1" }, { 0xD46, "Cortex-A510" }, { 0xD47, "Cortex-A710" }, { 0xD48, "Cortex-X2" },
        { 0xD49, "Neoverse N2" }, { 0xD4F, "Neoverse V2" },
    };
    const char *name = NULL;
    if (impl == 0x41)
        for (size_t i = 0; i < ARRAY_SIZE(arm_parts); i++)
            if (arm_parts[i].part == part)
                name = arm_parts[i].name;
    if (name)
        ksnprintf(buf, n, "Arm %s r%up%u", name, var, rev);
    else if (impl == 0x61)
        ksnprintf(buf, n, "Apple silicon (part %03x)", part);
    else if (impl == 0x41)
        ksnprintf(buf, n, "Arm processor (part %03x)", part);
    else if (impl == 0)
        ksnprintf(buf, n, "QEMU \"max\" processor");
    else
        ksnprintf(buf, n, "arm64 processor (vendor %02x, part %03x)", impl, part);
}
