# Windows programs on RibOS

RibOS 7 runs Windows programs: real PE (`.exe`) files built for **Windows
on ARM64**, the same files that run on an ARM Windows PC. The code runs
directly on the processor, in user mode, like a RibOS program. What Windows
would provide comes from RibOS's own DLLs, written from scratch in this
folder and installed in `C:\Windows\System32`:

| DLL | What it does |
|-----|--------------|
| `kernel32.dll` | starting and ending, memory (heaps, `VirtualAlloc`), files and folders, the console, time, environment, text conversion, modules (`GetProcAddress`), TLS |
| `user32.dll` | windows and messages (`CreateWindowEx`, `GetMessage`, `DispatchMessage`, timers, painting), keyboard and mouse, message boxes, the clipboard, and the standard controls `BUTTON` (push, check box, radio, group box), `STATIC`, `EDIT` (one line or many) and `LISTBOX` |
| `gdi32.dll` | drawing: pens, brushes, fonts, text, lines, rectangles, ellipses, polygons, bitmaps, memory DCs, `BitBlt`, `StretchBlt`, `StretchDIBits`, DIB sections |
| `msvcrt.dll` | the C library: `printf` and `scanf` families, files, strings, memory, maths, time, `setjmp`, start-up and exit |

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

## The samples

`samples/` holds three programs, built by `make` with the headers in
`include/` and installed in `C:\Program Files\Windows Samples`:

* **WinHello**: a console program. It prints the Windows version, the time
  and its arguments, asks your name, and writes a file.
* **Win32 Demo**: a window with buttons, an edit field, a check box and a
  list box. It draws a landscape with GDI and answers clicks with message
  boxes.
* **Snake**: a game. A timer moves the snake, the arrow keys steer, and each
  frame is drawn off-screen and copied with `BitBlt`. It uses the Unicode
  (`W`) functions.

Run them from Start > All Programs > Windows Samples, or type `winhello` or
`snake` in the Command Prompt.

## Writing your own

Any ARM64 Windows toolchain works. With the tools RibOS is built with:

```bash
clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Iwin32/include -c myprog.c
lld-link /machine:arm64 /nodefaultlib /subsystem:windows /entry:WinMainCRTStartup \
      build/arm64/win32/crt/gui.o myprog.o build/arm64/win32/{kernel32,user32,gdi32,msvcrt}.lib
```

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

* **Other processors**: x64 and x86 Windows programs (most Windows programs)
  can't run. That would need an x86 emulator. RibOS says so when you try.
* **Threads**: `CreateThread` fails. Locks and events are there, but nothing
  waits on them.
* **Resources**: menus, dialog templates, string tables, icons and bitmaps
  inside the `.exe` aren't read. `DialogBox` isn't there, and menus made in
  code don't appear.
* **Exceptions**: C++ exceptions and structured exception handling end the
  program.
* No COM, DirectX, sockets, registry, common controls (`comctl32`) or common
  dialogs (`comdlg32`).
* Text uses RibOS's fonts, which have only plain ASCII characters.
