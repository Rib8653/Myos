/* RibOS - the architecture independent part of start-up.
 * arch_start() (arch/<arch>/arch.c) has already set up the CPU, the MMU and
 * boot_info; from here on everything is shared between x86 and arm64. */
#include "kernel.h"
#include "ntos.h"
#include "drivers.h"
#include "gui.h"
#include "net.h"
#include "fs.h"
#include "apps.h"
#include "proc.h"

extern char kernel_start[], kernel_end[];

void panic(const char *fmt, ...)
{
    cli();
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    kprintf("\n*** PANIC: %s\n", buf);
    if (gfx_ready())
        gfx_panic_screen(buf);
    for (;;)
        hlt();
}

void timer_sleep(uint32_t ms)
{
    uint32_t start = timer_ms();
    while (timer_ms() - start < ms)
        hlt();
}

void kmain(void)
{
    kprintf("loader: %s, machine: %s, cmdline '%s', memory %u KiB\n", boot_info.loader, boot_info.machine,
            boot_info.cmdline, (unsigned)boot_info.mem_kb);
    if (boot_info.heap_end <= boot_info.heap_start + 8 * 1024 * 1024)
        panic("Not enough memory: RibOS needs at least 16 MB of RAM.");
    kernel_lock();                              /* this processor is in the kernel */
    mm_init(boot_info.heap_start, boot_info.heap_end);
    timer_init(1000);
    sti();

    platform_init();
    if (!gfx_init())
        panic("RibOS needs a display: a VBE/Bochs VGA adapter on PCs, or QEMU's ramfb on arm64.");
    splash_show();
    srand32((uint32_t)arch_cycles());

    char cpu[64];
    arch_cpu_describe(cpu, sizeof cpu);
    boot_log("RibOS %s for %s on %s", RIBOS_VERSION, arch_name(), boot_info.machine);
    boot_log("CPU: %s", cpu);
    boot_log("Memory: %u KB, kernel at %p-%p", (unsigned)boot_info.mem_kb, (void *)kernel_start, (void *)kernel_end);
    boot_log("Devices: %d found", hw_device_count());
    boot_log("Display: %dx%d, %s", scr_w, scr_h, gfx_driver_name());
    boot_log("Input: %s", input_init());
    block_probe();
    block_scan_partitions();
    fs_init();
    proc_install_samples();
    settings_load();
    boot_log("Disk: %s", fs_disk_status());
    if (sound_present())
        boot_log("Sound: %s", sound_name());
    ntos_load_drivers();
    net_init();
    if (net_if) {
        char mac[18];
        mac_to_str(net_if->mac, mac);
        boot_log("Network: %s, %s", net_if->name, mac);
    } else {
        boot_log("Network: no supported adapter");
    }
    smp_start();
    boot_log("Processors: %d running", cpu_count());
    boot_log("Starting the RibOS desktop...");
    splash_done();

    wm_init();
    bool from_cd = boot_info.boot_media == BOOT_CD && !strstr(boot_info.cmdline, "nosetup");
    if (from_cd || strstr(boot_info.cmdline, "setup"))
        setup_start();                  /* install, or try RibOS from the CD */
    else if (oobe_pending())
        oobe_start();                   /* the first start after Setup: who will use this PC? */
    else if (users_installed())
        logon_start();                  /* the Welcome screen */
    else
        logon_auto();                   /* straight to the desktop */
    if (show_welcome)
        app_run("WELCOME.EXE", NULL);
    wm_run();
}
