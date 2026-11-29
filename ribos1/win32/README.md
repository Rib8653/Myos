# Windows programs on RibOS

RibOS 10 runs Windows programs: real PE (`.exe`) files built for **Windows
on ARM64**, the same files that run on an ARM Windows PC, and ones built for
**x64 PCs**. ARM64 code runs directly on the processor, in user mode, like a
RibOS program; x64 code runs through `ribx64.dll`, an x64 interpreter (see
below). What Windows would provide comes from RibOS's own DLLs, written from
scratch in this folder and installed in `C:\Windows\System32`:

| DLL | What it does |
|-----|--------------|
| `kernel32.dll` | starting and ending, memory (heaps, `VirtualAlloc`), files and folders, the console, time, environment, text conversion, modules (`GetProcAddress`), TLS |
| `user32.dll` | windows and messages (`CreateWindowEx`, `GetMessage`, `DispatchMessage`, timers, painting), keyboard and mouse, message boxes, the clipboard, and the standard controls `BUTTON` (push, check box, radio, group box), `STATIC`, `EDIT` (one line or many) and `LISTBOX` |
| `gdi32.dll` | drawing: pens, brushes, fonts, text, lines, rectangles, ellipses, polygons, bitmaps, memory DCs, `BitBlt`, `StretchBlt`, `StretchDIBits`, DIB sections |
| `msvcrt.dll` | the C library: `printf` and `scanf` families, files, strings, memory, maths, time, `setjmp`, start-up and exit |
| `ribx64.dll` | RibOS's x64 interpreter, loaded into x64 programs |

RibOS also loads `msvcrt.dll` for the newer names of Microsoft's C runtime
(`ucrtbase.dll`, `api-ms-win-crt-*.dll`, `vcruntime140.dll`) and
`kernel32.dll` for `kernelbase.dll`, `ntdll.dll` and `api-ms-win-core-*.dll`,
so programs built with Visual Studio's or MinGW's ARM64 tools can find what
they import.

## How it works

`kernel/pe.c` reads the program's headers, then the DLLs it imports (looking
in the program's own folder first, then `C:\Windows\System32`), and lays them
out one after another in the program's memory. It applies their relocations,
fills in their import tables (delay-loaded imports too), and sets up the
thread and process blocks (TEB and PEB; on ARM64 the TEB's address lives in
register x18) and thread-local storage. The program then starts in
`kernel32.dll`'s `RibStartProcess`, which calls DLL entry points and TLS
callbacks, then the program's own entry point.

A function the program imports that no DLL has becomes a stub. The program
still starts; if it calls the stub, the call returns 0 and is written to the
serial log, and if the program then crashes, the crash message names that
function.

Each top-level window is a RibOS window. The program draws its client area
into a picture that `user32.dll` hands to RibOS (`SYS_WIN_PRESENT`); RibOS
draws the frame. Child windows and controls are drawn by `user32.dll`
inside that picture. RibOS's events become `WM_KEYDOWN`, `WM_CHAR`,
`WM_LBUTTONDOWN`, `WM_MOUSEMOVE`, `WM_SIZE`, `WM_CLOSE` and so on.

## x64 programs

An x64 program is laid out like an ARM64 one, but its own code (and any x64
DLLs it brings) goes first, in memory that the kernel marks as not
executable (UXN), and the loader adds `ribx64.dll`. Its imports are bound
to RibOS's ordinary ARM64 DLLs.

When the program starts, the processor faults on the first x64 instruction;
the kernel (`proc_exec_fault`) sends that fault to `RibX64Enter` in
`ribx64.dll`, which runs the x64 code one instruction at a time: the general
registers, flags, the stack, and the SSE/SSE2 registers. A `call` (or a
tail `jmp`) out of the x64 code is a call to an ARM64 function, so the
interpreter moves the arguments from the x64 calling convention (`rcx`,
`rdx`, `r8`, `r9`, `xmm0-3`, then the stack) to ARM64 registers, calls it,
and puts the result back in `rax`/`xmm0`. Window procedures and other
callbacks go the other way: an ARM64 DLL calling an x64 address faults the
same way and lands back in the interpreter. `gs` points at the thread block,
as on Windows.

Windows on ARM runs x64 programs in a similar setting (x64 code calling
ARM64 system DLLs), but it translates the x64 code into ARM64 code and
keeps the translation, rather than interpreting each instruction, so it is
far faster. Interpreted, the Mandelbrot sample takes about ten
seconds to draw; built for ARM64 it is instant.

`kernel32.dll` tells an x64 program it is on an x64 PC (`GetSystemInfo`),
and tells the truth to `GetNativeSystemInfo`, like Windows on ARM.

## Drivers (.sys)

`ddk/ntddk.h` is the kernel's side of the same idea: drivers are PE files
built for ARM64 with subsystem "native", importing from `ntoskrnl.exe`
(`ddk/ntoskrnl.def` lists what RibOS's kernel exports). At start-up
`kernel/ntos.c` loads every `.sys` in `C:\Windows\System32\drivers` into
kernel memory, relocates it, binds its imports and calls `DriverEntry`.
`drivers/virtio_net/` is the virtio network card's driver; `make` builds
it into `virtio_net.sys`. `DRIVERQUERY` in the Command Prompt shows the
loaded drivers.

```bash
clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Iwin32/ddk -c mydriver.c
lld-link /machine:arm64 /nodefaultlib /driver /subsystem:native /entry:DriverEntry \
      mydriver.obj build/arm64/win32/ntoskrnl.lib /out:mydriver.sys
```

## RibOS's own programs

`system/` holds Windows programs that are part of RibOS, installed in
`C:\Windows\System32`:

* `regedit.exe`: Registry Editor, a window with menus and dialogs.
* `reg.exe`: `reg query`, `reg add`, `reg delete` from the Command Prompt.
* `curl.exe`: fetches `http://` and `https://` addresses through Winsock.
* `winver.exe` (About RibOS) and `systeminfo.exe`.

## What the DLLs provide

* `kernel32`: files, folders, memory, time, processes, **threads**
  (`CreateThread`, `_beginthreadex`), critical sections, SRW locks, events,
  mutexes, semaphores, `WaitForSingleObject`/`WaitForMultipleObjects`,
  `Interlocked*`, thread-local storage, resources (`FindResource` ...),
  `Beep`. Threads of one program run on different processors at once.
* `user32`: windows, messages, buttons, edit fields, list boxes, combo
  boxes, menus (from `.rc` resources or made in code, and pop-up menus),
  accelerators, string tables, dialogs (`DialogBox*`, `CreateDialog*`),
  message boxes, timers, the clipboard.
* `gdi32`: drawing, text, brushes, pens, bitmaps, `BitBlt`, DIBs.
* `advapi32`: the registry, kept in `C:\Windows\System32\config\registry.txt`.
* `ws2_32`: Winsock TCP sockets and `getaddrinfo`/`gethostbyname`.
* `comctl32`: progress bars, trackbars, status bars.
* `comdlg32`: the Open, Save As and Colour dialogs.
* `winmm`: `PlaySound`, `waveOut*`, `timeGetTime`.
* `msvcrt`: the C library.

Resources are compiled with `llvm-rc` (`make` does this for a sample with an
`.rc` file).

## The samples

`samples/` holds these programs, built by `make` with the headers in
`include/` and installed in `C:\Program Files\Windows Samples`, and built
again for x64 into `C:\Program Files (x64)\Windows Samples`:

* **WinHello**: a console program. It prints the Windows version, the time
  and its arguments, asks your name, and writes a file.
* **Win32 Demo**: a window with buttons, an edit field, a check box and a
  list box. It draws a landscape with GDI and answers clicks with message
  boxes.
* **Snake**: a game. A timer moves the snake, the arrow keys steer, and each
  frame is drawn off-screen and copied with `BitBlt`. It uses the Unicode
  (`W`) functions.
* **Mandelbrot**: floating-point arithmetic, drawn with
  `SetDIBitsToDevice`; the title shows how long it took. Click to zoom.
* **Threads**: counts primes with four threads, a critical section and
  `WaitForMultipleObjects`, then checks the answer with one thread. On a VM
  with several processors the threads run at the same time (the x64 build
  takes about 6.5 seconds with 4 processors, 14.5 with one, under QEMU).
* **Resource Demo**: a menu, accelerators, a string table and a dialog, all
  from its `.rc` file.
* **Common Controls**: a progress bar, trackbar, status bar and combo box,
  and the Open and Colour dialogs.
* **Tones**: plays a note with `PlaySound` and another with `Beep`.

Run them from Start > All apps > Windows Samples (or Windows Samples (x64)),
or type `winhello` or `snake` in the Command Prompt. For the x64 ones, type
the path: `"\Program Files (x64)\Windows Samples\Snake"`.

## Writing your own

Any ARM64 Windows toolchain works. With the tools RibOS is built with:

```bash
clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Iwin32/include -c myprog.c
lld-link /machine:arm64 /nodefaultlib /subsystem:windows /entry:WinMainCRTStartup \
      build/arm64/win32/crt/gui.o myprog.o build/arm64/win32/{kernel32,user32,gdi32,msvcrt}.lib
```

For an x64 build, use `--target=x86_64-pc-windows-msvc`, `/machine:x64`, and
the x64 import libraries `make` makes in `build/arm64/win32/x64/`.

Or put the program's `.c` files in `win32/samples/<name>/`, with its file
name in `name.txt`, and `make` builds it into RibOS. A program with a
`WinMain` is linked as a GUI program, otherwise as a console one.

[llvm-mingw](https://github.com/mstorsjo/llvm-mingw)'s `aarch64-w64-mingw32`
compilers and Visual Studio's ARM64 tools make programs that use the real
Windows headers and import libraries; RibOS runs those as long as they stay
within what the DLLs above provide.

To get a program into RibOS without rebuilding it, put it on a web server
and open its address in Internet Explorer: it is saved in
`Documents\Downloads`, and double-clicking it there runs it.

## What is missing

* **32-bit x86** programs can't run; RibOS says so when you try. x64 ones
  run, slowly; the interpreter has no x87, AVX or other newer instruction
  sets.
* **Resources**: icons and bitmaps inside the `.exe` aren't read (menus,
  dialogs, string tables and accelerators are).
* **Exceptions**: C++ exceptions and structured exception handling end the
  program.
* No COM, DirectX, tree views, list views, tool bars, tabs or rich edit;
  sockets are TCP only (no UDP, no listening); HTTPS in `curl` doesn't check
  certificates.
* Text uses RibOS's fonts, which have only plain ASCII characters.
