/* RibOS - programs loaded from disk and run as processes (kernel/proc.c).
 *
 * A program is a static ELF file (see programs/ and include/abi.h). Each
 * process gets its own memory, runs in user mode with preemptive time
 * slices, and talks to the kernel through system calls: windows it draws
 * into, events, files, the console and the clock. */
#pragma once
#include "gui.h"

#define PROGRAMS_DIR "Program Files/RibOS Samples"
#define WIN_PROGRAMS_DIR "Program Files/Windows Samples"
#define WIN64_PROGRAMS_DIR "Program Files (x64)/Windows Samples"

typedef struct proc proc_t;

/* what kind of file this is, for a friendly message */
enum { PROG_OK, PROG_NOT_FOUND, PROG_WINDOWS_X64, PROG_WINDOWS_X86, PROG_DOS, PROG_DLL, PROG_OTHER_CPU,
       PROG_NOT_PROGRAM, PROG_UNSUPPORTED };
int      proc_check(const char *path);
const char *proc_problem(int check, const char *name, char *buf, size_t n);

/* start a program; console: the Command Prompt window it was typed in, or
 * NULL (one is opened if the program prints anything) */
proc_t  *proc_spawn(const char *path, const char *args, window_t *console);
extern const char *proc_spawn_cwd;      /* set around proc_spawn: the current folder to start in */
/* find "hello" or "hello.exe" in folder cwd, then in PROGRAMS_DIR */
bool     proc_find(const char *name, const char *cwd, char *out);
void     proc_install_samples(void);      /* copy the built-in samples to PROGRAMS_DIR */

void     proc_schedule(void);             /* run programs for a while (the event loop) */
bool     proc_busy(void);                 /* some program wants the CPU */
void     proc_kill(proc_t *p);

typedef struct {
    int pid;
    char name[64];
    uint32_t mem_kb, cpu_ms;
    const char *state;
    int windows, threads;
} proc_info_t;
int      proc_count(void);
proc_t  *proc_get(int i);
void     proc_info(proc_t *p, proc_info_t *out);
proc_t  *proc_of_window(window_t *w);
uint32_t proc_cpu_ms_total(void);         /* time spent in all programs so far */

/* the Command Prompt window a program uses for its console */
void     proc_console_input(proc_t *p, const char *line);
void     proc_console_closed(window_t *console);
bool     proc_console_is(proc_t *p, window_t *console);

/* apps/terminal.c */
window_t *terminal_console(const char *title);
void      terminal_write(window_t *w, const char *s, int n);
void      terminal_program_ended(window_t *w, proc_t *p, int code);

/* the samples built into the kernel (build/<arch>/programs_blob.c) */
typedef struct { const char *name; const uint8_t *start, *end; } embedded_prog_t;
extern const embedded_prog_t embedded_programs[];
extern const int embedded_program_count;
