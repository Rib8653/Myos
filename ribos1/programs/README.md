# Writing programs for RibOS

RibOS XP loads programs from the disk and runs them as processes, each in
user mode with its own memory. A program is a static ELF file built from C
with the small SDK in `programs/sdk/`. RibOS gives programs the `.exe` file
extension, but they are RibOS programs, not Windows ones. Only the arm64
version of RibOS runs them so far.

## Make one

1. Make a folder `programs/<name>/` with your C files, for example
   `programs/hello/main.c`.
2. `#include "ribos.h"` and write a `main(int argc, char **argv)`.
3. Run `make` (or `make iso`). Every folder in `programs/` becomes
   `<Name>.exe`, is built into the kernel, and is copied to
   `C:\Program Files\RibOS Samples` when RibOS starts.

Then run it in any of these ways:

* type its name in the Command Prompt (`hello`, or `hello some words`)
* double-click it in Explorer
* choose it from Start > All Programs > RibOS Samples

## What a program can use

All of it is declared in `sdk/ribos.h`:

* **The console**: `printf`, `puts` and `read_line`. A program started
  from the Command Prompt uses that window; otherwise a console window
  opens the first time it prints.
* **Windows**: `window_open(title, width, height)` gives you a picture,
  `w->pixels`, which you draw into with `fill_rect`, `draw_line`,
  `fill_circle`, `draw_text` and so on. `window_show(w)` puts it on the
  screen. `wait_event(&e, timeout_ms)` waits for keys, mouse clicks and the
  close button, or for the timeout (good for animation).
* **Files**: `file_read`, `file_write`, `file_size`, `file_delete` and
  `list_dir`, with paths like `Documents/notes.txt`.
* **The rest**: `time_ms`, `sleep_ms`, `local_time`, `random32`,
  `malloc`/`free`, strings, `message_box`, and `run` to start another
  program.

The samples show the main kinds of program:

| Sample | Shows |
|--------|-------|
| `hello`  | console output and input, arguments |
| `primes` | a long calculation that leaves the desktop responsive |
| `bounce` | a window with animation and mouse clicks |
| `life`   | a window you click on, with keyboard commands |

## How it works

* `kernel/proc.c` loads the program:
  * It checks the ELF file. A Windows program, which starts with "MZ", gets
    a message saying RibOS can't run it.
  * It copies the program's code and data into a block of memory with room
    for a 16 MB heap and a 1 MB stack.
  * It maps that block at `RIBOS_USER_BASE` (1 TiB) in an address space of
    the program's own (`arch/arm64/user.c`).
* Programs run at EL0 and call the kernel with `svc #0`. `include/abi.h`
  lists the system calls.
* The timer ends each program's turn after 10 ms, so programs share the
  processor with each other and with the desktop.
* If a program crashes, it gets a "has encountered a problem and needs to
  close" message, and the rest of RibOS carries on.
* Task Manager (Ctrl+Alt+Del) shows every program and can end any of them.
