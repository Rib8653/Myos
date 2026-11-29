# RibOS 10: an operating system written from scratch

RibOS is a small graphical operating system with its **own kernel, drivers,
network stack, file system and windowing system**. Nothing comes from Linux
or any other OS. It follows the path Windows took: 1.0 had tiled windows,
3.1 overlapping ones, 95 the taskbar and Explorer, XP user accounts and a
graphical Setup, 7 Aero and Windows programs. **RibOS 10** adds:

* **Several processors.** RibOS starts every core the VM has (up to 8) and
  runs programs, and the threads of one program, on them side by side.
* **A file system on the disk**, not in memory: only the list of files is
  kept in memory, a file is read when it is opened, and saving writes only
  what changed. Disks of many gigabytes, files of any size, all the VM's RAM.
* **Bigger screens**: 800x600 up to 2560x1600 (Settings > System, or
  `MODE 1920x1080` in the Command Prompt).
* **HTTPS**: a TLS 1.3 client written from scratch (X25519, AES-128-GCM,
  ChaCha20-Poly1305, SHA-256), used by Internet Explorer and `curl.exe`.
* **Sound**: an Intel HD Audio driver, Media Player, and `winmm.dll`
  (`PlaySound`, `waveOut*`, `Beep`) for Windows programs.
* **More programs**: Settings, Calendar, Media Player, an **App Catalog**
  (every program, by category, with Pin to taskbar), Blocks, Sudoku,
  Notepad with **tabs**, and `regedit.exe`, `reg.exe` and `curl.exe`.
* **Much more of Windows for programs**: threads and their locks and waits,
  the registry, menus, dialogs and string tables from `.rc` resources,
  combo boxes, common controls (progress bar, trackbar, status bar), the
  Open, Save As and Colour dialogs, Winsock (`ws2_32.dll`) and `winmm.dll`.

* **A kernel that runs on DLLs and EXEs.** The kernel loads its drivers from
  **`.sys` files** in `C:\Windows\System32\drivers`: PE files like Windows
  drivers, which import what they need from `ntoskrnl.exe` (the kernel's
  export table: `DbgPrint`, `ExAllocatePool2`, ... and RibOS's own virtio and
  network functions) and start at `DriverEntry`. The network card's driver,
  `virtio_net.sys`, is one. `DRIVERQUERY` lists them.
* **x64 Windows programs**, as well as ARM64 ones. An x64 `.exe` is loaded
  into memory the processor refuses to execute; when the program's code is
  reached, the kernel hands it to **`ribx64.dll`**, RibOS's x64 interpreter,
  which runs it instruction by instruction and calls RibOS's ARM64 DLLs for
  what it imports. See [win32/README.md](win32/README.md).
* RibOS's own **Windows programs in System32**: `winver.exe` and
  `systeminfo.exe`. RibOS reports itself to programs as Windows 10.0
  (build 19045).
* **The flat look**: thin window borders and wide caption buttons, a dark
  taskbar with a **search box**, a **Start menu** with a rail of places, a
  program list and **tiles**, a **lock screen** and a sign-in screen.
* **A full installer**: RibOS Setup (language, Install now, license, type of
  installation, a drive table, a status list while it copies) and, after the
  restart, **first-run questions** (time zone, keyboard, account, password,
  picture, PC name).

Snap, Peek, Internet Explorer, WordPad, Sticky Notes and the other RibOS 7
programs are still here, and so are the Aero, XP and Classic looks
(Control Panel > Display).

It runs on **arm64**, including as a bootable ISO for **UTM on Apple silicon
Macs**, and on **32-bit x86 PCs**.

![RibOS 10: the Start menu with tiles, and the taskbar's search box](docs/desktop.png)

![x64 Windows programs run by ribx64.dll, next to winver and DRIVERQUERY](docs/windows.png)

![Setup and the first-run questions](docs/setup.png)

![Internet Explorer, WordPad, Sticky Notes and Gadgets (in the Aero look)](docs/apps.png)

This lives next to the Debian-based RibOS distribution in this repository
but shares no code with it.

## What's inside

* **Kernel**: on arm64 one file is both a UEFI application and a Linux-style
  `Image`. It relocates itself, sets up exception vectors, the MMU, the
  interrupt controller (GICv2 or GICv3) and the timer. Programs run in user
  mode (EL0), each in its own address space, with preemptive time slices.
  The other processors are started through PSCI and run programs; the
  kernel itself runs on one processor at a time (a "big kernel lock").
  On x86 it boots through Multiboot (no user-mode programs there yet).
* **Program loader** (`kernel/proc.c`): RibOS programs (static ELF, see
  [programs/README.md](programs/README.md)) and Windows programs (PE, ARM64
  and x64, see `kernel/pe.c`) loaded from the disk.
* **Driver loader** (`kernel/ntos.c`): `.sys` drivers (PE, ARM64) loaded
  into the kernel at start-up and linked against its export table.
* **Drivers (arm64)**: UEFI hand-over, ACPI and device tree, PCI Express,
  USB 3 (xHCI) with keyboards, mice, tablets and USB storage, virtio (GPU,
  keyboard, tablet, disk), ramfb, PL011, PL031, PSCI; the virtio network
  card's driver is `virtio_net.sys` (`win32/drivers/`).
* **Drivers (x86)**: PCI, Bochs VGA or VESA, PS/2 keyboard and mouse, IDE,
  Intel e1000, Realtek RTL8139, CMOS clock.
* **Network stack**: Ethernet, ARP, IPv4, ICMP, UDP, **TCP**, DHCP, DNS and
  **TLS 1.3** (`net/tls.c`, `lib/crypto.c`).
* **Sound**: Intel HD Audio (`drivers/virt/hda.c`), 48 kHz stereo.
* **File system (RibFS 3)**: files and folders with long names on the disk;
  the file table is kept twice and written last, so a save that is cut off
  leaves the old version whole. Deleted files wait in the Trash. Setup puts
  it on its own GPT partition.
* **Window manager**: RibOS 10, Aero, XP and Classic looks; taskbar, Start menu,
  overlapping windows, right-click menus, desktop icons, Alt+Tab, dialogs,
  wallpapers and screen savers; user accounts and a log-on screen.
* **Programs**: Internet Explorer, Explorer, Settings, Control Panel, App
  Catalog, Find, Help, Notepad, WordPad, Paint, Calculator, Calendar, Clock,
  Media Player, Sticky Notes, Snipping Tool, Photo Viewer, Desktop Gadgets,
  Command Prompt, Task Manager, Network, System Information, and the games
  Patience, Mines, Reversi, Blocks and Sudoku. In `C:\Windows\System32`:
  `regedit`, `reg`, `curl`, `winver`, `systeminfo`.

## Installing on a UTM virtual machine

When RibOS starts from its CD it opens RibOS Setup. Click **Next**, then
**Install now** to put RibOS on the VM's hard disk, or **Try RibOS without
installing** to use it from the CD:

1. Give the VM a disk first (Settings > Drives > New Drive, VirtIO, 1 GB is
   plenty).
2. In Setup, accept the license terms, choose **Custom**, and choose the
   drive.
3. Setup partitions the drive: a small EFI boot partition and a RibOS
   partition for your files. It then copies RibOS onto it.
4. Eject the CD (the CD/DVD button in UTM's toolbar) and click **Restart
   now**. The VM starts RibOS from its disk and asks the first-run
   questions: time zone, keyboard, your name, a password (or Skip), a
   picture and the PC's name. Then it goes to the desktop. Next time it
   starts on the lock screen: press a key, type your password.

To browse the web, keep UTM's network on its default ("Shared Network").
Internet Explorer opens `http://` and `https://` pages (text and links; no
pictures, scripts or style sheets).

Other UTM settings worth changing:

* **Processors**: Settings > System > CPU Cores, e.g. 4. RibOS uses up to 8.
* **Sound**: Settings > Sound > add **Intel HD Audio** (`intel-hda`).
* **Screen size**: with the display set to **virtio-gpu-pci**, RibOS can
  change resolution itself (Settings > System > Display).
* **Memory**: RibOS uses all of it; 1 GB or more is comfortable.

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

* Click **Start** (or press the logo key, or Ctrl+Esc), or click the
  search box next to it, and type: Enter starts the first program found.
  The rail on Start's left edge has your account, Documents, Pictures,
  Settings and Power (Sign out, Shut down).
* The taskbar keeps **Internet Explorer**, **Explorer** and the **Command
  Prompt** pinned. Rest the pointer on a button to see its window.
* Drag a window to the **top** of the screen to maximize it, or to the
  **left** or **right** edge to fill half the screen. Resize a window from
  just outside its thin border.
* Double-click Windows programs (`.exe`) in Explorer, or type their names in
  the Command Prompt: `winhello`, `snake`, `winver`, `systeminfo`. The x64
  builds of the samples are in `C:\Program Files (x64)\Windows Samples`
  and in Start > All apps > Windows Samples (x64).
* **Control Panel > Display** changes the colour scheme (six RibOS 10
  schemes, five Aero glass colours, XP and Classic), wallpaper and screen
  saver.
* Keyboard: Alt+Tab switches windows, Alt+F4 closes one, Ctrl+Alt+Del opens
  Task Manager, F2 renames a file.

Command Prompt commands (type `HELP`): `DIR`, `CD`, `MD`, `TYPE`, `COPY`,
`DEL`, `START`, `MEM`, `DEVICES`, `DRIVERQUERY`, `DISKS`, `IPCONFIG`, `PING`, `NSLOOKUP`,
`ARP`, `TIME`, `VER`, `SHUTDOWN`, and the name of any program.

## Testing

```bash
make test             # arm64: boot headless, search the Start menu, open the Command Prompt, ping
make test-iso         # arm64: the same, booting the ISO through UEFI with UTM-like hardware
make test-install     # arm64: Setup onto a blank disk, then start from the disk: first-run questions,
                      #        sign out, sign in
make test-windows     # arm64: run the sample Windows programs and check what they print and draw
make test-x64         # arm64: run the x64 builds of the samples through ribx64.dll
make test-https       # arm64: Internet Explorer and curl.exe against a local TLS 1.3 server
make test-sound       # arm64: Media Player through HD Audio, recorded and checked for the right note
make ARCH=x86 test
```

`tools/qemu-test.py` drives QEMU through its monitor and QMP: it types,
moves and clicks the mouse, and saves screenshots to `build/<arch>/test*/`.
The arm64 tests run with 4 processors.

## How it is organised

```
include/         shared headers: kernel.h, drivers.h, gui.h, net.h, fs.h, apps.h,
                 abi.h (system calls), proc.h, pe.h, ntos.h
kernel/          kmain.c, mm.c (heap), proc.c (processes, system calls),
                 pe.c (Windows program loader), ntos.c (.sys driver loader),
                 install.c (Setup's disk work)
lib/             string functions, printf, maths, crypto.c, random.c
arch/arm64/      boot, UEFI, MMU, exceptions, user mode (user.c, user.S),
                 the other processors (smp.c)
arch/x86/        boot, CPU, interrupts, paging, timer
drivers/         common/ (input, disks), virt/ (arm64 virt machine), pc/ (x86)
net/             net.c (Ethernet/ARP/IP/ICMP/UDP), tcp.c, dhcp.c, dns.c, tls.c
fs/              RibFS
gui/             gfx.c (drawing, glass, shadows), wm.c (window manager), taskbar.c,
                 menu.c, startmenu.c, dialog.c, desktop.c, theme.c, logon.c,
                 setup.c, splash.c, icons.c, fonts
apps/            the programs; registry.c lists them
programs/        RibOS programs (ELF) and their SDK
win32/           the Windows layer: dll/ (kernel32, user32, gdi32, msvcrt, advapi32,
                 ws2_32, comctl32, comdlg32, winmm, ribx64), include/ (windows.h ...),
                 crt/, samples/, system/ (regedit, reg, curl, winver, systeminfo),
                 ddk/ (ntddk.h, ntoskrnl.def), drivers/ (virtio_net)
tools/           qemu-test.py, mkblob.py, mkdisk.py, font converters
```

## Current limits

* **x64 programs are interpreted, not run natively.** A Mac's processor (and
  RibOS's arm64 build) is ARM64, so `ribx64.dll` runs x64 code instruction
  by instruction: much slower than ARM64 programs (Mandelbrot takes about
  ten seconds). It has the common integer, SSE and SSE2 instructions, not
  AVX or x87. 32-bit x86 programs can't run.
* **HTTPS does not check certificates.** The connection is encrypted, but
  RibOS doesn't verify who is at the other end, so it does not protect you
  from someone in the middle. Internet Explorer's status bar says so. Only
  TLS 1.3 is spoken; sites that only offer TLS 1.2 won't open.
* **Several processors, one kernel at a time.** Programs run in parallel,
  but system calls, drawing, files and drivers take turns behind one lock,
  so programs that spend their time in the kernel don't get faster. The
  desktop runs on the first processor. The x86 build uses one processor.
* Only part of the Windows API is there (see
  [win32/README.md](win32/README.md)): no COM, no DirectX, no tree or list
  views, no Unicode window classes of its own. Programs are 1 GiB at most.
* Drivers get RibOS's small kernel API, not Windows': a driver written for
  Windows has to be ported (no IRPs, no Plug and Play, no WDM).
* Internet Explorer shows text and links: no pictures, JavaScript or CSS
  layout.
* All users can read and change all files: accounts have passwords but no
  file permissions.
* x86: 32-bit only, BIOS boot, no user-mode programs.

## Credits

The interface fonts are made from DejaVu Sans (free software; see
`gui/font_ui.c`). The 8x16 font comes from the public-domain
`Lat15-Fixed16` console font. Everything else in `ribos1/` was written for
RibOS.
