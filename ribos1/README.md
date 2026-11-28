# RibOS XP: an operating system written from scratch

RibOS is a small graphical operating system with its **own kernel, drivers,
network stack, file system and windowing system**. Nothing comes from Linux
or any other OS. It follows the path the early versions of Windows took:
version 1.0 had tiled windows and an "Executive"; version 3.1 had
overlapping windows and Program Manager; RibOS 95 added the taskbar, the
Start menu, Explorer and folders. **RibOS XP** has a new look (with the 95
look kept as "Classic"), a log-on screen with user accounts, **a graphical
Setup that installs RibOS on the hard disk**, and **a program loader**:
programs compiled for RibOS run from the disk in user mode, side by side
(see [programs/README.md](programs/README.md)).

It runs on **arm64**, including as a bootable ISO for **UTM on Apple silicon
Macs**, and on **32-bit x86 PCs**.

![RibOS XP: the Start menu](docs/desktop.png)

![Setup, installing RibOS from the CD](docs/setup.png)

![Programs loaded from disk, and Task Manager](docs/programs.png)

This lives next to the Debian-based RibOS distribution in this repository
but shares no code with it.

## What's inside

* **Kernel**: on arm64 one file is both a UEFI application and a Linux-style
  `Image`. It relocates itself to wherever it was loaded and sets up exception
  vectors, an identity-mapped MMU with caches, the interrupt controller
  (GICv2 or GICv3) and the timer. Then it runs a heap allocator and an event
  loop. On x86 it boots through Multiboot.
* **Drivers (arm64)**: UEFI hand-over (framebuffer, memory map), ACPI and
  device tree parsers, PCI Express, a USB 3 (xHCI) controller with USB
  keyboards, mice and tablets, virtio over PCI and MMIO (GPU display,
  keyboard, tablet, network card, disk), QEMU ramfb, PL011 serial port, PL031
  clock, and PSCI power off/restart.
* **Drivers (x86)**: PCI, Bochs/QEMU VGA or the boot loader's VESA
  framebuffer, PS/2 keyboard and mouse, IDE disks, Intel e1000 and Realtek
  RTL8139 network cards, CMOS clock.
* **Network stack**: Ethernet, ARP, IPv4, ICMP (ping, and it answers
  pings), UDP, a DHCP client and a DNS resolver.
* **File system (RibFS)**: files and folders with long names live in memory
  and are saved to a RibFS formatted disk after every change; deleted files
  wait in the Trash. RibOS only writes to disks that already
  carry the RibFS signature, so it never touches a disk with another OS on it.
* **Window manager**: a taskbar with the Start menu (cascading submenus), a
  button per window and a clock; overlapping windows with minimize, maximize
  and close buttons, moved and sized as an outline; right-click menus;
  desktop icons you can drag (onto the Trash, too); Alt+Tab; message boxes,
  Run, Shut Down and an Open/Save file browser; colour schemes, patterns,
  wallpapers and screen savers. Interface text uses a proportional font
  made from DejaVu Sans by `tools/ttf2c.py`.
* **Programs**: Explorer (Computer, folders, Control Panel, Trash; icons,
  list and details views; cut, copy, paste, rename), Control Panel (Display,
  Mouse, Date/Time with time zones, Taskbar, saved in `RIBOS.INI`), Find,
  Help, Notepad, Paint (16 colours, saves `.pic` files), Calculator, Clock,
  Command Prompt (with folders: DIR, CD, MD, RD), Network, System
  Information, a Welcome screen, and three games: Patience (Klondike rules),
  Mines and Reversi.

## Installing on a UTM virtual machine

When RibOS starts from its CD it opens Setup. Choose **Try RibOS** to use it
from the CD, or **Install RibOS** to put it on the VM's hard disk:

1. Give the VM a disk first (Settings > Drives > New Drive, VirtIO, 1 GB is
   plenty).
2. In Setup, accept the license, choose the disk, then type your name (and
   a password, if you want one) and pick your time zone.
3. Setup partitions the disk: a small EFI boot partition and a RibOS
   partition for your files. It then copies RibOS onto it.
4. Eject the CD (the CD/DVD button in UTM's toolbar) and click Restart. The
   VM now starts RibOS from its disk, shows the log-on screen, and keeps
   your files between sessions.

## The arm64 ISO (UTM on a Mac)

`ribos-arm64.iso` is a UEFI bootable CD image. Get it in one of two ways:

* **Download it**: on GitHub, open **Actions** → **Build RibOS** → the
  latest run, download the **ribos1-arm64** artifact and unzip it.
* **Build it**: `make iso` (see below). It ends up in
  `build/arm64/ribos-arm64.iso`.

Then in [UTM](https://mac.getutm.app):

1. **Create a New Virtual Machine** → **Virtualize** → **Other**.
2. Under **Boot ISO Image**, choose `ribos-arm64.iso`.
3. Accept the defaults for memory, CPU cores (RibOS uses one) and storage
   (any size; RibOS uses 2 MB of it), and save the VM.
4. Start it. RibOS boots to its desktop in a few seconds.
5. To keep your files between restarts, format the VM's disk once: in File
   Manager choose **Disk** → **Format Disk...** (or type `FORMAT` in the
   Terminal).

I tested the ISO in QEMU with the hardware UTM gives a VM by default: UEFI
firmware, a USB keyboard and tablet on an xHCI controller, a virtio-gpu
display, virtio network and disk on PCI, GICv3 and 4 GB of RAM. I haven't run
it in UTM itself yet. If the screen stays black, set the VM's display to
**virtio-gpu-pci** or **virtio-ramfb** in its settings. Keep USB support
turned on, because the keyboard and mouse are USB devices.

## Build and run (arm64)

On Debian or Ubuntu:

```bash
sudo apt install make gcc-aarch64-linux-gnu qemu-system-arm qemu-efi-aarch64 xorriso mtools python3
cd ribos1
make            # builds build/arm64/ribos.img (the kernel)
make run        # starts the kernel directly in QEMU with a display, network and an 8 MB disk
make iso        # builds build/arm64/ribos-arm64.iso
make run-iso    # boots the ISO through UEFI with UTM-like hardware
```

On a Mac with [Homebrew](https://brew.sh):

```bash
brew install qemu aarch64-elf-gcc xorriso mtools
cd ribos1
make CROSS=aarch64-elf- iso      # then open build/arm64/ribos-arm64.iso in UTM
make CROSS=aarch64-elf- run
# optional, not tested yet: run at hardware speed with Apple's hypervisor
make CROSS=aarch64-elf- run QEMU_EXTRA="-accel hvf -cpu host"
```

`make run` uses this QEMU command line, which you can copy into other tools:

```bash
qemu-system-aarch64 -M virt -cpu cortex-a72 -m 256 -kernel build/arm64/ribos.img \
  -device ramfb -device virtio-keyboard-device -device virtio-tablet-device \
  -netdev user,id=net0 -device virtio-net-device,netdev=net0 \
  -drive file=build/arm64/disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0 \
  -rtc base=localtime -serial stdio
```

RibOS also works with the PCI versions of these devices
(`virtio-gpu-pci`, `virtio-keyboard-pci`, ...) and with USB input
(`-device qemu-xhci -device usb-kbd -device usb-tablet`). The kernel log goes
to the serial port.

## Build and run (x86 PCs)

```bash
sudo apt install make gcc nasm qemu-system-x86 grub-pc-bin grub-common xorriso mtools python3
cd ribos1
make ARCH=x86          # build/x86/kernel.elf (Multiboot)
make ARCH=x86 run      # QEMU with an Intel e1000 card and an IDE disk
make ARCH=x86 iso      # build/x86/ribos1.iso, bootable with GRUB (BIOS)
```

The ISO should also boot in VirtualBox, but this hasn't been tested. Use
"Other/Unknown", BIOS firmware and an Intel PRO/1000 network card.

## Using RibOS

* **Program Manager** keeps programs in groups: Main, Accessories and Games.
  Double-click an icon to start a program, or a group icon to open the
  group. Groups can be moved, minimized and maximized inside Program Manager.
* Drag a window by its **title bar** to move it, or by its **border** to
  resize it. The arrows on the right of the title bar **minimize** it to an
  icon on the desktop or **maximize** it to fill the screen. Double-click a
  desktop icon to bring the window back.
* The **control-menu box** on the left of a title bar opens a menu with
  Restore, Minimize, Maximize, Close and Switch To. Double-click it to close
  the window.
* **Ctrl+Esc**, or a double-click on the desktop, opens the **Task List**:
  switch to a program, end it, or cascade or tile the windows.
* **Control Panel** sets the colour scheme, the desktop pattern, the
  double-click speed and the mouse buttons. The settings are kept in
  `RIBOS.INI`.
* Keyboard: **Alt+Tab** switches windows, **Alt+F4** closes one,
  **Alt+Space** opens the control menu, **F10** or **Alt+letter** opens a
  menu, **Ctrl+S** saves in Notepad and Paint, **F2** starts a new game.
* Closing Program Manager ends the session and turns the machine off.

Terminal commands (type `HELP`): `DIR`, `TYPE`, `COPY`, `REN`, `DEL`,
`ECHO text > file`, `START program`, `MEM`, `DEVICES`, `DISKS`, `FORMAT`,
`IPCONFIG [/renew]`, `PING host [count]`, `NSLOOKUP host`, `ARP`, `TIME`,
`UPTIME`, `VER`, `REBOOT`, `SHUTDOWN`, `EXIT`.

The disk that `make run` creates (`build/<arch>/disk.img`) comes formatted
for RibFS, so anything you save is still there next time. To use another
disk, format it in File Manager (**Disk** → **Format Disk...**) or with
`FORMAT` in the Terminal. Formatting erases the disk.

## Testing

```bash
make test             # arm64: boot headless, open the Terminal, ping, screenshot
make test-iso         # arm64: the same, booting the ISO through UEFI with UTM-like hardware
make ARCH=x86 test
```

`tools/qemu-test.py` drives QEMU through its monitor and QMP: it types,
moves and clicks the mouse, and saves screenshots to `build/<arch>/test/`. It
fails if RibOS doesn't reach the desktop or panics. Pass `--script` to run
your own steps (see the top of the file).

## How it is organised

```
include/         shared headers: kernel.h, drivers.h, gui.h, net.h, fs.h, apps.h
kernel/          kmain.c (shared start-up), mm.c (heap)
lib/             string functions, printf, maths
arch/arm64/      boot.S (Image + PE/COFF header, relocation, EL2->EL1), efi.c
                 (UEFI hand-over), vectors.S, mmu.c, gic.c, timer.c, fdt.c
                 (device tree), acpi.c, arch.c (arch_start)
arch/x86/        boot.asm (Multiboot), cpu.asm, gdt.c, interrupts.c, paging.c,
                 timer.c (PIT), arch.c, GRUB config
drivers/common/  keyboard translation and input queues, disk registry, calendar
drivers/virt/    arm64 virt machine: pci, xhci (USB keyboard/mouse/tablet),
                 virtio*.c (core, input, net, blk, gpu), ramfb, pl011, pl031, psci
drivers/pc/      x86 PC: pci, bga, ps2kbd, ps2mouse, ata, e1000, rtl8139, cmos
net/             Ethernet/ARP/IPv4/ICMP/UDP (net.c), dhcp.c, dns.c
fs/              RibFS
gui/             gfx.c (drawing, mouse pointer, drag outline), wm.c (window
                 manager, menus, dialogs, Task List), ui.c (3D buttons, scroll
                 bars, lists, check boxes), theme.c (colour schemes, patterns,
                 RIBOS.INI), icons.c, splash.c, font8x16.c
apps/            the programs (progman, filemgr, control, notepad, paint, calc,
                 clock, terminal, netapp, sysinfo, patience, mines, reversi);
                 registry.c lists them
tools/           qemu-test.py, mkdisk.py, psf2c.py (font converter)
```

Start-up on arm64: UEFI firmware calls `efi_entry` (from the ISO's
`\EFI\BOOT\BOOTAA64.EFI`). It relocates the kernel, records the framebuffer,
memory map, ACPI tables and device tree in `efi.c`, and leaves the firmware
(ExitBootServices). Then it writes the kernel back to memory, turns the MMU
off and jumps to `entry`. That is where a Linux-style loader such as
`qemu -kernel` starts too, with the device tree address in `x0`. The boot code
parks the other CPUs, drops from EL2 to EL1 if needed, installs the exception
vectors and clears `.bss`. `arch_start()` then turns on the MMU, reads the
device tree or ACPI tables and starts the interrupt controller. After that `kmain()` is the same for both
architectures: heap, timer, devices, display, splash screen, file system,
network, desktop.

Everything above `include/drivers.h` is shared. Porting RibOS to another
machine means writing an `arch/` directory and a `drivers/` platform that
implements that header.

## Current limits

These are good next steps:

* Programs run inside the kernel as event handlers. There are no processes,
  user mode or system calls yet.
* One CPU core. Devices other than the timer are polled from the event loop.
* No TCP yet, so no web browsing. UDP, DNS, DHCP and ping work.
* arm64 targets QEMU's virt machine (and UTM, which uses it). USB hubs and
  USB storage aren't supported, and UTM's "Apple Virtualization" mode hasn't
  been tried.
* x86: 32-bit only, BIOS boot (no UEFI).
* RibFS keeps the whole file system in memory and rewrites it on every save
  (up to 2 MB).

## Credits

The 8x16 font comes from the `Lat15-Fixed16` console font, which is public
domain (`tools/psf2c.py` converts it). Everything else in `ribos1/` was
written for RibOS.
