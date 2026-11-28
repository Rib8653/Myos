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
    SYS_COUNT
};

/* window flags */
#define RIBOS_WIN_RESIZABLE 1   /* reserved */

/* events */
enum {
    RIBOS_EV_NONE = 0,
    RIBOS_EV_KEY,           /* key: a character, or one of RIBOS_KEY_*; mods */
    RIBOS_EV_MOUSE_DOWN,    /* x, y, buttons; clicks = 2 for a double-click  */
    RIBOS_EV_MOUSE_UP,
    RIBOS_EV_MOUSE_MOVE,
    RIBOS_EV_CLOSE,         /* the close button of window "win" was clicked  */
};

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
