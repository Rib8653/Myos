# RibOS 7: an operating system written from scratch

RibOS is a small graphical operating system with its **own kernel, drivers,
network stack, file system and windowing system**. Nothing comes from Linux
or any other OS. It follows the path Windows took: 1.0 had tiled windows,
3.1 overlapping ones, 95 the taskbar and Explorer, XP user accounts and a
graphical Setup. **RibOS 7** adds:

* **Aero**: window frames, the taskbar and the Start menu are frosted
  glass (what is behind them, blurred and tinted), with soft shadows and
  glowing titles. **Snap** (drag a window to the top edge to fill the
  screen, or to a side for half of it), **Peek** (rest the pointer on the
  far right of the taskbar to see through every window) and **window
  pictures** above the taskbar buttons.
* A **taskbar** with the round Start button and a big button for each
  pinned or running program, and a **Start menu** with a search box that
  finds programs as you type.
* **Windows programs**: RibOS loads real Windows `.exe` files made for
  **ARM64**, with its own `kernel32.dll`, `user32.dll`, `gdi32.dll` and
  `msvcrt.dll` (see [win32/README.md](win32/README.md)).
* **Internet Explorer**, on RibOS's new **TCP**: HTTP pages with links,
  forms, lists and tables, redirects, and downloads.
* New accessories: **Sticky Notes**, the **Snipping Tool**, **WordPad**
  (bold, underline, sizes, colours, alignment, Rich Text files), **Desktop
  Gadgets** (clock, CPU meter, calendar) and a **Photo Viewer**.

The XP look and the 95 ("Classic") look are still in Control Panel >
Display.

It runs on **arm64**, including as a bootable ISO for **UTM on Apple silicon
Macs**, and on **32-bit x86 PCs**.

![RibOS 7: Aero, the Start menu and its search](docs/desktop.png)

![Internet Explorer, WordPad, Sticky Notes and Gadgets](docs/apps.png)

![Windows programs: a Win32 GUI demo and Snake, both ARM64 .exe files](docs/windows.png)

This lives next to the Debian-based RibOS distribution in this repository
but shares no code with it.

## What's inside

* **Kernel**: on arm64 one file is both a UEFI application and a Linux-style
  `Image`. It relocates itself, sets up exception vectors, the MMU, the
  interrupt controller (GICv2 or GICv3) and the timer. Programs run in user
  mode (EL0), each in its own address space, with preemptive time slices.
  On x86 it boots through Multiboot (no user-mode programs there yet).
* **Program loader** (`kernel/proc.c`): RibOS programs (static ELF, see
  [programs/README.md](programs/README.md)) and Windows programs (PE, ARM64,
  see `kernel/pe.c`) loaded from the disk.
* **Drivers (arm64)**: UEFI hand-over, ACPI and device tree, PCI Express,
  USB 3 (xHCI) with keyboards, mice, tablets and USB storage, virtio (GPU,
  keyboard, tablet, network, disk), ramfb, PL011, PL031, PSCI.
* **Drivers (x86)**: PCI, Bochs VGA or VESA, PS/2 keyboard and mouse, IDE,
  Intel e1000, Realtek RTL8139, CMOS clock.
* **Network stack**: Ethernet, ARP, IPv4, ICMP, UDP, **TCP**, DHCP and DNS.
* **File system (RibFS)**: files and folders with long names, kept in memory
  and saved to the disk after every change; deleted files wait in the Trash.
  Setup puts it on its own GPT partition.
* **Window manager**: Aero, XP and Classic looks; taskbar, Start menu,
  overlapping windows, right-click menus, desktop icons, Alt+Tab, dialogs,
  wallpapers and screen savers; user accounts and a log-on screen.
* **Programs**: Internet Explorer, Explorer, Control Panel, Find, Help,
  Notepad, WordPad, Paint, Calculator, Clock, Sticky Notes, Snipping Tool,
  Photo Viewer, Desktop Gadgets, Command Prompt, Task Manager, Network,
  System Information, and the games Patience, Mines and Reversi.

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

To browse the web, keep UTM's network on its default ("Shared Network").
Internet Explorer opens `http://` pages. It can't open secure `https://`
pages yet, but its home page links to sites made for old browsers, such as
FrogFind, which can also show https pages through its reader.

## The arm64 ISO (UTM on a Mac)

`ribos-arm64.iso` is a UEFI bootable CD image. Get it in one of two ways:

* **Download it**: on GitHub, open **Actions** → **Build RibOS** → the
  latest run, download the **ribos1-arm64** artifact and unzip it.
* **Build it**: `make iso` (see below). It ends up in
  `build/arm64/ribos-arm64.iso`.

Then in [UTM](https://mac.getutm.app): **Create a New Virtual Machine** →
**Virtualize** → **Other**, choose `ribos-arm64.iso` as the boot ISO, accept
the defaults, add a disk if you want to install, and start it.

I tested the ISO in QEMU with the hardware UTM gives a VM by default: UEFI
firmware, a USB keyboard and tablet on an xHCI controller, a virtio-gpu
display, virtio network and disk on PCI. I haven't run it in UTM itself. If
the screen stays black, set the VM's display to **virtio-gpu-pci** or
**virtio-ramfb**. Keep USB support turned on: the keyboard and mouse are USB
devices.

## Build and run (arm64)

On Debian or Ubuntu:

```bash
sudo apt install make gcc-aarch64-linux-gnu clang lld qemu-system-arm qemu-efi-aarch64 xorriso mtools python3
cd ribos1
make            # build/arm64/ribos.img (the kernel, with the programs and Windows DLLs inside)
make run        # starts it in QEMU with a display, network and an 8 MB disk
make iso        # build/arm64/ribos-arm64.iso
make run-iso    # boots the ISO through UEFI with UTM-like hardware
```

`clang` and `lld` (its `lld-link`) build the Windows DLLs and the sample
Windows programs. On a Mac with [Homebrew](https://brew.sh):

```bash
brew install qemu aarch64-elf-gcc llvm lld xorriso mtools
cd ribos1
make CROSS=aarch64-elf- WIN_CC=$(brew --prefix llvm)/bin/clang WIN_LINK=$(brew --prefix lld)/bin/lld-link iso
```

## Build and run (x86 PCs)

```bash
sudo apt install make gcc nasm qemu-system-x86 grub-pc-bin grub-common xorriso mtools python3
cd ribos1
make ARCH=x86          # build/x86/kernel.elf (Multiboot)
make ARCH=x86 run      # QEMU with an Intel e1000 card and an IDE disk
make ARCH=x86 iso      # build/x86/ribos1.iso, bootable with GRUB (BIOS)
```

## Using RibOS

* Click the round **Start** button (or press the logo key, or Ctrl+Esc) and
  type to search: Enter starts the first program found.
* The taskbar keeps **Internet Explorer**, **Explorer** and the **Command
  Prompt** pinned. Rest the pointer on a button to see its window.
* Drag a window to the **top** of the screen to maximize it, or to the
  **left** or **right** edge to fill half the screen.
* Double-click Windows programs (`.exe`) in Explorer, or type their names in
  the Command Prompt: `winhello`, `snake`.
* **Control Panel > Display** changes the colour scheme (five Aero glass
  colours, XP and Classic), wallpaper and screen saver.
* Keyboard: Alt+Tab switches windows, Alt+F4 closes one, Ctrl+Alt+Del opens
  Task Manager, F2 renames a file.

Command Prompt commands (type `HELP`): `DIR`, `CD`, `MD`, `TYPE`, `COPY`,
`DEL`, `START`, `MEM`, `DEVICES`, `DISKS`, `IPCONFIG`, `PING`, `NSLOOKUP`,
`ARP`, `TIME`, `VER`, `SHUTDOWN`, and the name of any program.

## Testing

```bash
make test             # arm64: boot headless, search the Start menu, open the Command Prompt, ping
make test-iso         # arm64: the same, booting the ISO through UEFI with UTM-like hardware
make test-install     # arm64: Setup onto a blank disk, then start from the disk and log on
make test-windows     # arm64: run the sample Windows programs and check what they print and draw
make ARCH=x86 test
```

`tools/qemu-test.py` drives QEMU through its monitor and QMP: it types,
moves and clicks the mouse, and saves screenshots to `build/<arch>/test*/`.

## How it is organised

```
include/         shared headers: kernel.h, drivers.h, gui.h, net.h, fs.h, apps.h,
                 abi.h (system calls), proc.h, pe.h
kernel/          kmain.c, mm.c (heap), proc.c (processes, system calls),
                 pe.c (Windows program loader), install.c (Setup's disk work)
lib/             string functions, printf, maths
arch/arm64/      boot, UEFI, MMU, exceptions, user mode (user.c, user.S)
arch/x86/        boot, CPU, interrupts, paging, timer
drivers/         common/ (input, disks), virt/ (arm64 virt machine), pc/ (x86)
net/             net.c (Ethernet/ARP/IP/ICMP/UDP), tcp.c, dhcp.c, dns.c
fs/              RibFS
gui/             gfx.c (drawing, glass, shadows), wm.c (window manager), taskbar.c,
                 menu.c, startmenu.c, dialog.c, desktop.c, theme.c, logon.c,
                 setup.c, splash.c, icons.c, fonts
apps/            the programs; registry.c lists them
programs/        RibOS programs (ELF) and their SDK
win32/           the Windows layer: dll/ (kernel32, user32, gdi32, msvcrt),
                 include/ (windows.h ...), crt/, samples/
tools/           qemu-test.py, mkblob.py, mkdisk.py, font converters
```

## Current limits

* Windows programs must be built for **ARM64**; x64 and x86 programs can't
  run (that would need an x86 emulator). Only part of the Windows API is
  there (see [win32/README.md](win32/README.md)): no threads, no menus of
  their own, no dialog resources, no COM, no DirectX.
* Internet Explorer has no TLS (no `https`), no pictures, no JavaScript and
  no CSS layout.
* One CPU core; no sound.
* RibFS keeps the whole file system in memory (up to 24 MB).
* x86: 32-bit only, BIOS boot, no user-mode programs.

## Credits

The interface fonts are made from DejaVu Sans (free software; see
`gui/font_ui.c`). The 8x16 font comes from the public-domain
`Lat15-Fixed16` console font. Everything else in `ribos1/` was written for
RibOS.
