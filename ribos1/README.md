# RibOS 1.0: an operating system written from scratch

RibOS 1.0 is a small graphical operating system with its **own kernel,
drivers, network stack, file system and windowing system**. Nothing comes
from Linux or any other OS. It starts the way the first Windows did: a tiled
desktop, an "Executive" to launch programs, and a handful of built-in
applications.

It runs on **arm64** (QEMU's `virt` machine, the same virtual hardware that
UTM uses on Apple silicon Macs) and on **32-bit x86 PCs**.

![RibOS on arm64: the Executive and a Terminal pinging the gateway](docs/desktop-arm64.png)

| Programs (Calculator, Reversi, Network, System) | Paint |
|---|---|
| ![](docs/programs.png) | ![](docs/paint.png) |

This lives next to the Debian-based RibOS distribution in this repository
but shares no code with it.

## What's inside

* **Kernel**: boots from a Linux-style arm64 `Image` header (or Multiboot on
  x86), sets up exception vectors, an identity-mapped MMU with caches, the
  interrupt controller (GICv2 or GICv3) and the timer, then runs a heap
  allocator and an event loop.
* **Drivers (arm64)**: device tree parser, PL011 serial port, PL031 clock,
  PSCI power off/restart, QEMU ramfb display (via fw_cfg DMA), and virtio-mmio
  (legacy and 1.0) keyboard, mouse/tablet, network card and disk.
* **Drivers (x86)**: PCI, Bochs/QEMU VGA or the boot loader's VESA
  framebuffer, PS/2 keyboard and mouse, IDE disks, Intel e1000 and Realtek
  RTL8139 network cards, CMOS clock.
* **Network stack**: Ethernet, ARP, IPv4, ICMP (ping, and it answers
  pings), UDP, a DHCP client and a DNS resolver.
* **File system (RibFS)**: files live in memory and are saved to a RibFS
  formatted disk after every change. RibOS only writes to disks that already
  carry the RibFS signature, so it never touches a disk with another OS on it.
* **Window manager**: tiled windows in two columns, title bar buttons
  (minimize, zoom, close), menu bars, dialog boxes, an icon area for
  minimized programs, a mouse pointer and keyboard shortcuts.
* **Programs**: Executive (programs and files), Notepad, Paint (16 colours,
  saves `.PIC` files), Calculator, Clock (its icon keeps ticking while
  minimized), Terminal, Reversi, Network and System.

## Build and run (arm64)

On Debian or Ubuntu:

```bash
sudo apt install make gcc-aarch64-linux-gnu qemu-system-arm python3
cd ribos1
make            # builds build/arm64/ribos.img
make run        # starts it in QEMU with a display, network and an 8 MB disk
```

On a Mac with [Homebrew](https://brew.sh):

```bash
brew install qemu aarch64-elf-gcc
cd ribos1
make CROSS=aarch64-elf-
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

RibOS needs `-device ramfb` for its display and virtio-**mmio** devices
(the `-device virtio-*-device` names, not the `-pci` ones). The kernel log
goes to the serial port.

### UTM on an Apple silicon Mac

This has not been tested in UTM yet. UTM runs QEMU's `virt` machine, so
this set-up should work:

1. Create a new virtual machine: **Virtualize** (or **Emulate**), then
   **Linux**, and tick **Boot from kernel image**.
2. Choose `build/arm64/ribos.img` as the kernel. Leave the initial ramdisk
   empty.
3. Before starting it, open the VM's settings. Under **QEMU** → **Arguments**,
   add:
   `-device ramfb -device virtio-keyboard-device -device virtio-tablet-device -netdev user,id=n1 -device virtio-net-device,netdev=n1`
4. Turn off UTM's USB input under **Input**: RibOS has no USB driver yet.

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

* Double-click a program or file in the **Executive** (or select it with the
  arrow keys and press Enter).
* The three buttons on each title bar **minimize** a window to the icon area,
  **zoom** it to the whole screen, or **close** it. Double-click an icon at
  the bottom to bring its window back.
* Keyboard: **Alt+Tab** switches windows, **Alt+F4** closes one, **F10** or
  **Alt+letter** opens a menu, **Ctrl+Esc** brings back the Executive,
  **Ctrl+S** saves in Notepad and Paint.
* Closing the Executive ends the session and turns the machine off.

Terminal commands (type `HELP`): `DIR`, `TYPE`, `COPY`, `REN`, `DEL`,
`ECHO text > file`, `START program`, `MEM`, `DEVICES`, `DISKS`, `FORMAT`,
`IPCONFIG [/renew]`, `PING host [count]`, `NSLOOKUP host`, `ARP`, `TIME`,
`UPTIME`, `VER`, `REBOOT`, `SHUTDOWN`, `EXIT`.

The disk that `make run` creates (`build/<arch>/disk.img`) comes formatted
for RibFS, so anything you save is still there next time. To use another
disk, format it from the Executive (**Special** → **Format disk...**) or with
`FORMAT` in the Terminal. Formatting erases the disk.

## Testing

```bash
make test             # arm64: boot headless, open the Terminal, ping, screenshot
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
arch/arm64/      boot.S (Image header, EL2->EL1), vectors.S, mmu.c, gic.c,
                 timer.c, fdt.c (device tree), arch.c (arch_start)
arch/x86/        boot.asm (Multiboot), cpu.asm, gdt.c, interrupts.c, paging.c,
                 timer.c (PIT), arch.c, GRUB config
drivers/common/  keyboard translation and input queues, disk registry, calendar
drivers/virt/    arm64 virt machine: pl011, pl031, psci, ramfb, virtio*.c
drivers/pc/      x86 PC: pci, bga, ps2kbd, ps2mouse, ata, e1000, rtl8139, cmos
net/             Ethernet/ARP/IPv4/ICMP/UDP (net.c), dhcp.c, dns.c
fs/              RibFS
gui/             gfx.c (drawing, mouse pointer), wm.c (window manager), ui.c
                 (buttons, scrollbars), icons.c, splash.c, font8x16.c
apps/            the programs; registry.c lists them
tools/           qemu-test.py, mkdisk.py, psf2c.py (font converter)
```

Start-up on arm64: the loader jumps to `_start` in `arch/arm64/boot.S` with
the device tree address in `x0`. The boot code parks the other CPUs, drops
from EL2 to EL1 if needed, installs the exception vectors and clears `.bss`.
`arch_start()` then turns on the MMU, reads the device tree and starts the
interrupt controller. After that `kmain()` is the same for both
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
* arm64: no PCI yet, so only virtio-mmio devices and ramfb work. The kernel
  expects RAM at `0x40000000`, as on QEMU's virt machine.
* x86: 32-bit only, BIOS boot (no UEFI).
* RibFS keeps the whole file system in memory and rewrites it on every save
  (up to 2 MB).

## Credits

The 8x16 font comes from the `Lat15-Fixed16` console font, which is public
domain (`tools/psf2c.py` converts it). Everything else in `ribos1/` was
written for RibOS.
