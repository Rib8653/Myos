/* RibOS - the driver interface every platform implements.
 *
 * Platform code lives in drivers/pc (x86 PCs: PS/2, PCI, IDE, ...) and
 * drivers/virt (arm64 "virt" machines: virtio, PL011, PL031, ramfb, ...).
 * Everything above this header is shared. */
#pragma once
#include "kernel.h"

/* ---- serial log -------------------------------------------------------------- */
void serial_init(void);
void serial_putc(char c);
void serial_write(const char *s);

/* ---- keyboard (drivers/common/input.c) ---------------------------------------- */
enum {
    KEY_BACKSPACE = 8, KEY_TAB = 9, KEY_ENTER = 10, KEY_ESC = 27,
    KEY_UP = 0x100, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END,
    KEY_PGUP, KEY_PGDN, KEY_INSERT, KEY_DELETE,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
    KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
    KEY_WIN, KEY_MENU,          /* the logo key (Command on a Mac) and the menu key */
};
#define MOD_SHIFT 1
#define MOD_CTRL  2
#define MOD_ALT   4
typedef struct { int key; int mods; } key_event_t;

/* Drivers feed PC "scan code set 1" make/break codes (Linux input key codes
 * 1-88 are the same numbers); "extended" marks the E0-prefixed keys. */
void input_scancode(uint8_t code, bool release, bool extended);
bool kbd_get(key_event_t *ev);
bool kbd_pending(void);
int  input_mods(void);          /* MOD_* keys held down right now */

/* ---- mouse --------------------------------------------------------------------- */
#define MOUSE_LEFT   1
#define MOUSE_RIGHT  2
#define MOUSE_MIDDLE 4
typedef struct {
    int  dx, dy;            /* relative motion (mice) */
    bool absolute;          /* tablets: x, y are 0..65535 across the screen */
    int  x, y;
    int  buttons;
} mouse_packet_t;
void mouse_push(const mouse_packet_t *p);
bool mouse_get(mouse_packet_t *p);
bool mouse_pending(void);

/* ---- platform hooks ------------------------------------------------------------- */
typedef struct fb_info {
    uintptr_t   addr;
    uint32_t    width, height, pitch, bpp;
    bool        swap_rb;            /* 32 bpp with red in the low byte */
    const char *driver;
} fb_info_t;

void        platform_init(void);                       /* bus scans, early devices */
bool        display_init(fb_info_t *fb, int want_w, int want_h);
void        display_flush(int x, int y, int w, int h);  /* after the framebuffer changed */
bool        display_set_mode(fb_info_t *fb, int w, int h);   /* false if the size can't change */
const char *input_init(void);                          /* returns a description */
void        input_poll(void);                          /* polled input devices */
void        net_probe(void);                           /* registers network cards */
void        block_probe(void);                         /* registers disks */
int         hw_device_count(void);
void        hw_device_describe(int index, char *buf, size_t n);

/* ---- real-time clock ---------------------------------------------------------------- */
typedef struct { int sec, min, hour, day, month, year, weekday; } rtc_time_t;
void rtc_read(rtc_time_t *t);
void rtc_from_unix(uint64_t secs, rtc_time_t *t);
uint64_t rtc_to_unix(const rtc_time_t *t);
extern const char *const rtc_day_names[7];
extern const char *const rtc_month_names[12];

/* ---- sound: 48 kHz, 16-bit stereo frames (drivers/virt/hda.c) ---------------------------- */
bool        sound_present(void);
const char *sound_name(void);
int         sound_write(const int16_t *frames, int n);  /* frames taken (fewer if the queue is full) */
int         sound_space(void);                          /* frames that can be queued now */
int         sound_queued(void);                         /* frames waiting to play */
void        sound_stop(void);                           /* drop what is queued */
void        sound_poll(void);                           /* from the event loop */
int         sound_volume(void);                         /* 0..100 */
void        sound_set_volume(int v);

/* ---- power ---------------------------------------------------------------------------- */
void power_reboot(void) __attribute__((noreturn));
void power_off(void);      /* returns if the machine could not be switched off */

/* ---- block devices (drivers/common/block.c) ------------------------------------------- */
typedef struct blockdev {
    char     name[48];
    uint32_t sectors;                  /* 512-byte sectors */
    bool     readonly;
    bool   (*read)(struct blockdev *b, uint32_t lba, uint32_t count, void *buf);
    bool   (*write)(struct blockdev *b, uint32_t lba, uint32_t count, const void *buf);
    void    *priv;
} blockdev_t;
void        block_register(blockdev_t *b);
int         block_count(void);
blockdev_t *block_get(int index);
void        block_scan_partitions(void);         /* GPT partitions become devices too */
blockdev_t *block_parent(blockdev_t *b);         /* the disk a partition is on, or NULL */
