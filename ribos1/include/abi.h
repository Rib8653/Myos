/* RibOS - the interface between programs and the kernel: system call
 * numbers and the structures they pass. Shared by the kernel and the SDK in
 * programs/sdk, so it uses only fixed-size types.
 *
 * On arm64 a program asks for a system call with "svc #0": the call number
 * goes in x8, up to six arguments in x0-x5, and the result comes back in x0.
 * Programs are static ELF files linked at RIBOS_USER_BASE. */
#pragma once
#include <stdint.h>

#define RIBOS_USER_BASE 0x10000000000ULL      /* 1 TiB */

enum {
    SYS_EXIT = 0,           /* (code)                                        */
    SYS_WRITE,              /* (fd, buf, len): 1 = the console               */
    SYS_READ,               /* (fd, buf, max): a line typed in the console   */
    SYS_TIME_MS,            /* (): milliseconds since start-up               */
    SYS_SLEEP,              /* (ms)                                          */
    SYS_LOCALTIME,          /* (ribos_time_t *)                              */
    SYS_RANDOM,             /* (): 32 random bits                            */
    SYS_SBRK,               /* (bytes): old end of the heap, or -1           */
    SYS_WIN_CREATE,         /* (title, width, height, flags): window number  */
    SYS_WIN_UPDATE,         /* (win, pixels, stride): show a new picture     */
    SYS_WIN_CLOSE,          /* (win)                                         */
    SYS_WAIT_EVENT,         /* (ribos_event_t *, timeout ms, -1 = forever): 1 or 0 */
    SYS_POLL_EVENT,         /* (ribos_event_t *): 1 if there was one         */
    SYS_FILE_READ,          /* (path, buf, max): bytes read, or -1           */
    SYS_FILE_WRITE,         /* (path, buf, len): 0, or -1                    */
    SYS_FILE_SIZE,          /* (path): bytes, or -1; folders: -2             */
    SYS_FILE_DELETE,        /* (path): 0, or -1 (to the Trash)               */
    SYS_LIST_DIR,           /* (path, buf, max): names, one per line         */
    SYS_MESSAGE,            /* (title, text): a message box                  */
    SYS_WIN_TITLE,          /* (win, title)                                  */
    SYS_RUN,                /* (program or file, argument): 0, or -1         */
    /* added for RibOS 7 and the Windows programs layer */
    SYS_WIN_PRESENT,        /* (win, pixels, width, height): a picture of any size; the
                               window's client area takes that size if the size changed
                               because of the program (not the user)                    */
    SYS_WIN_PLACE,          /* (win, x, y, width, height): -1 keeps a value; client size */
    SYS_WIN_INFO,           /* (win, int32_t out[8]): frame x y w h, client x y w h;
                               win 0: screen w h, work area x y w h, mouse x y         */
    SYS_MSGBOX,             /* (title, text, type): waits; RIBOS_ID_*                  */
    SYS_MKDIR,              /* (path): 0, or -1                                        */
    SYS_W32_MISSING,        /* x16 = which: a Windows function RibOS does not have     */
    SYS_WIN_STATE,          /* (win, RIBOS_SHOW_*)                                     */
    SYS_CLIPBOARD,          /* (buf, len, set): set text, or get it (bytes)            */
    SYS_THREAD_CREATE,      /* (entry, arg, stack top, TEB): thread id, or -1          */
    SYS_THREAD_EXIT,        /* (): this thread ends; the process goes on               */
    SYS_YIELD,              /* (): let other threads and programs run                  */
    SYS_THREAD_KILL,        /* (thread id): 0, or -1                                   */
    SYS_WIN_MENU,           /* (win, menu, bytes): the window's menu bar (0 bytes: none) */
    SYS_POPUP_MENU,         /* (win, menu, bytes, x, y): a popup at screen x, y; the choice
                               comes as RIBOS_EV_COMMAND, or RIBOS_EV_MENU_CLOSED       */
    SYS_SOCK_CONNECT,       /* (ip, port): a TCP connection starts; its number, or -1   */
    SYS_SOCK_STATE,         /* (sock): RIBOS_TCP_*                                     */
    SYS_SOCK_SEND,          /* (sock, buf, len): bytes taken (maybe fewer), or -1       */
    SYS_SOCK_RECV,          /* (sock, buf, max): bytes read, 0 if none yet              */
    SYS_SOCK_AVAIL,         /* (sock): bytes waiting                                    */
    SYS_SOCK_CLOSE,         /* (sock)                                                   */
    SYS_DNS,                /* (name, uint32_t *ip): 1 found, 0 still looking, -1 not found;
                               call again with the same name until it isn't 0          */
    SYS_SOUND_WRITE,        /* (frames, n): queue 48 kHz 16-bit stereo; frames taken, -1: no card */
    SYS_SOUND_QUEUED,       /* (stop): frames waiting to play (stop != 0: drop them first) */
    SYS_COUNT
};

/* window flags */
#define RIBOS_WIN_RESIZABLE 1   /* the user can change its size (and maximize it) */
#define RIBOS_WIN_NO_MIN    2
#define RIBOS_WIN_MOVES     4   /* send mouse moves even with no button down */
#define RIBOS_WIN_AT        8   /* SYS_WIN_CREATE's 5th and 6th arguments are x, y */

/* SYS_WIN_STATE */
enum { RIBOS_SHOW_NORMAL = 1, RIBOS_SHOW_MINIMIZE, RIBOS_SHOW_MAXIMIZE, RIBOS_SHOW_FOCUS };

/* SYS_MSGBOX: type = buttons | icon; the result is the button's id */
enum { RIBOS_MB_OK, RIBOS_MB_OKCANCEL, RIBOS_MB_ABORTRETRYIGNORE, RIBOS_MB_YESNOCANCEL, RIBOS_MB_YESNO,
       RIBOS_MB_RETRYCANCEL };
#define RIBOS_MB_ICONERROR    0x10
#define RIBOS_MB_ICONQUESTION 0x20
#define RIBOS_MB_ICONWARNING  0x30
#define RIBOS_MB_ICONINFO     0x40
enum { RIBOS_ID_OK = 1, RIBOS_ID_CANCEL, RIBOS_ID_ABORT, RIBOS_ID_RETRY, RIBOS_ID_IGNORE, RIBOS_ID_YES, RIBOS_ID_NO };

/* events */
enum {
    RIBOS_EV_NONE = 0,
    RIBOS_EV_KEY,           /* key: a character, or one of RIBOS_KEY_*; mods */
    RIBOS_EV_MOUSE_DOWN,    /* x, y, buttons; clicks = 2 for a double-click  */
    RIBOS_EV_MOUSE_UP,
    RIBOS_EV_MOUSE_MOVE,
    RIBOS_EV_CLOSE,         /* the close button of window "win" was clicked  */
    RIBOS_EV_RESIZE,        /* the user changed the client size to x, y      */
    RIBOS_EV_WHEEL,         /* reserved                                      */
    RIBOS_EV_ACTIVATE,      /* key = 1: the window became active, 0: not     */
    RIBOS_EV_COMMAND,       /* key: the menu item chosen                     */
    RIBOS_EV_MENU_CLOSED,   /* a popup menu closed with nothing chosen       */
};

/* SYS_WIN_MENU and SYS_POPUP_MENU take a menu as records:
 *   u8 kind (RIBOS_MENU_*), u8 flags (RIBOS_MF_*), u32 id, u16 bytes, UTF-8 text
 * A SUB record opens a submenu (its text is the title) until the matching END.
 * For a menu bar, the top-level records are its titles. */
enum { RIBOS_MENU_ITEM, RIBOS_MENU_SEP, RIBOS_MENU_SUB, RIBOS_MENU_END };
#define RIBOS_MF_CHECKED  1
#define RIBOS_MF_DISABLED 2
#define RIBOS_MF_RADIO    4
#define RIBOS_MF_DEFAULT  8

/* SYS_SOCK_STATE; IP addresses are in host byte order (0x0A000202 is 10.0.2.2) */
enum { RIBOS_TCP_CONNECTING, RIBOS_TCP_OPEN, RIBOS_TCP_CLOSED, RIBOS_TCP_ERROR };
#define RIBOS_MAX_SOCKS 16

typedef struct {
    int32_t type;
    int32_t win;
    int32_t key, mods;
    int32_t x, y, buttons, clicks;
} ribos_event_t;

/* keys other than characters (the same numbers as the kernel's KEY_*) */
enum {
    RIBOS_KEY_BACKSPACE = 8, RIBOS_KEY_TAB = 9, RIBOS_KEY_ENTER = 10, RIBOS_KEY_ESC = 27,
    RIBOS_KEY_UP = 0x100, RIBOS_KEY_DOWN, RIBOS_KEY_LEFT, RIBOS_KEY_RIGHT, RIBOS_KEY_HOME,
    RIBOS_KEY_END, RIBOS_KEY_PGUP, RIBOS_KEY_PGDN, RIBOS_KEY_INSERT, RIBOS_KEY_DELETE,
    RIBOS_KEY_F1,
};
#define RIBOS_MOD_SHIFT 1
#define RIBOS_MOD_CTRL  2
#define RIBOS_MOD_ALT   4
#define RIBOS_BUTTON_LEFT  1
#define RIBOS_BUTTON_RIGHT 2

typedef struct {
    int32_t sec, min, hour, day, month, year, weekday;
} ribos_time_t;

/* ---- Windows programs (kernel/pe.c and win32/) -----------------------------
 * The kernel loads a Windows program and the DLLs it needs into the
 * program's memory, then starts kernel32.dll's RibStartProcess with x0
 * pointing at this. */
#define RIBOS_PE_MAX_MODS 32
#define RIBOS_PE_MAX_INIT 48
typedef struct {
    uint64_t base, size;
    char name[32];                  /* lower case, e.g. "user32.dll" */
} ribos_pe_module_t;
typedef struct {
    uint64_t entry;                 /* the program's entry point */
    uint64_t image_base;
    uint64_t teb, peb;
    uint64_t stack_base, stack_limit;
    uint32_t gui, nmods, ninit, pid;
    uint64_t x64_base, x64_end;     /* the x64 code of an x64 program */
    char cmdline[512];              /* "C:\Program Files\x\prog.exe" arguments */
    char exe_path[260];             /* C:\Program Files\x\prog.exe */
    char cwd[260];                  /* "/" and the current folder it starts in (a RibOS path), or "" */
    uint32_t ncpus, pad;            /* processors running */
    ribos_pe_module_t mods[RIBOS_PE_MAX_MODS];
    struct { uint64_t fn, module; } init[RIBOS_PE_MAX_INIT];  /* fn(module, 1, 0) */
} ribos_pe_start_t;
