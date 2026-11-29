/* RibOS - keyboard translation (US layout) and the input event queues. */
#include "drivers.h"

#define KQUEUE 64
#define MQUEUE 128
static key_event_t kqueue[KQUEUE];
static volatile int kq_head, kq_tail;
static mouse_packet_t mqueue[MQUEUE];
static volatile int mq_head, mq_tail;

static char map_normal[128], map_shift[128];
static bool shift_l, shift_r, ctrl_l, ctrl_r, alt_l, alt_r, caps, maps_ready;
static bool gui_down, gui_used;       /* the Windows-logo (Command) keys */

static void map_range(char *map, int start, const char *s)
{
    while (*s)
        map[start++] = *s++;
}

static void init_maps(void)
{
    map_range(map_normal, 0x02, "1234567890-=");
    map_range(map_shift,  0x02, "!@#$%^&*()_+");
    map_range(map_normal, 0x10, "qwertyuiop[]");
    map_range(map_shift,  0x10, "QWERTYUIOP{}");
    map_range(map_normal, 0x1E, "asdfghjkl;'`");
    map_range(map_shift,  0x1E, "ASDFGHJKL:\"~");
    map_range(map_normal, 0x2B, "\\zxcvbnm,./");
    map_range(map_shift,  0x2B, "|ZXCVBNM<>?");
    /* keypad, treated as if Num Lock were on */
    map_range(map_normal, 0x47, "789-456+1230.");
    map_range(map_shift,  0x47, "789-456+1230.");
    map_normal[0x01] = map_shift[0x01] = KEY_ESC;
    map_normal[0x0E] = map_shift[0x0E] = KEY_BACKSPACE;
    map_normal[0x0F] = map_shift[0x0F] = KEY_TAB;
    map_normal[0x1C] = map_shift[0x1C] = KEY_ENTER;
    map_normal[0x39] = map_shift[0x39] = ' ';
    map_normal[0x37] = map_shift[0x37] = '*';
    maps_ready = true;
}

int input_mods(void)
{
    return ((shift_l || shift_r) ? MOD_SHIFT : 0) | ((ctrl_l || ctrl_r) ? MOD_CTRL : 0) |
           ((alt_l || alt_r) ? MOD_ALT : 0);
}

static void push_key(int key)
{
    int mods = input_mods();
    if (key != KEY_WIN)
        gui_used |= gui_down;
    int next = (kq_head + 1) % KQUEUE;
    if (next == kq_tail)
        return;
    kqueue[kq_head].key = key;
    kqueue[kq_head].mods = mods;
    kq_head = next;
}

void input_scancode(uint8_t sc, bool release, bool extended)
{
    random_add(&sc, 1);
    if (!maps_ready)
        init_maps();
    sc &= 0x7F;
    if (extended) {
        switch (sc) {
        case 0x1D: ctrl_r = !release; return;
        case 0x38: alt_r = !release; return;
        case 0x2A: case 0x36: return;          /* fake shifts */
        case 0x5B: case 0x5C:                  /* the logo keys open the Start menu when */
            if (!release) {                    /* pressed and let go on their own */
                gui_down = true;
                gui_used = false;
            } else {
                if (gui_down && !gui_used)
                    push_key(KEY_WIN);
                gui_down = false;
            }
            return;
        }
        if (release)
            return;
        switch (sc) {
        case 0x48: push_key(KEY_UP); break;
        case 0x50: push_key(KEY_DOWN); break;
        case 0x4B: push_key(KEY_LEFT); break;
        case 0x4D: push_key(KEY_RIGHT); break;
        case 0x47: push_key(KEY_HOME); break;
        case 0x4F: push_key(KEY_END); break;
        case 0x49: push_key(KEY_PGUP); break;
        case 0x51: push_key(KEY_PGDN); break;
        case 0x52: push_key(KEY_INSERT); break;
        case 0x53: push_key(KEY_DELETE); break;
        case 0x1C: push_key(KEY_ENTER); break;
        case 0x35: push_key('/'); break;
        case 0x5D: push_key(KEY_MENU); break;
        }
        return;
    }
    switch (sc) {
    case 0x2A: shift_l = !release; return;
    case 0x36: shift_r = !release; return;
    case 0x1D: ctrl_l = !release; return;
    case 0x38: alt_l = !release; return;
    case 0x3A: if (!release) caps = !caps; return;
    }
    if (release)
        return;
    if (sc >= 0x3B && sc <= 0x44) { push_key(KEY_F1 + sc - 0x3B); return; }
    if (sc == 0x57) { push_key(KEY_F11); return; }
    if (sc == 0x58) { push_key(KEY_F12); return; }
    bool shift = shift_l || shift_r;
    char c = shift ? map_shift[sc] : map_normal[sc];
    if (caps && isalpha(c))
        c = shift ? tolower(c) : toupper(c);
    if (c)
        push_key((uint8_t)c);
}

bool kbd_pending(void) { return kq_head != kq_tail; }

bool kbd_get(key_event_t *ev)
{
    uint32_t f = irq_save();
    bool ok = kq_head != kq_tail;
    if (ok) {
        *ev = kqueue[kq_tail];
        kq_tail = (kq_tail + 1) % KQUEUE;
    }
    irq_restore(f);
    return ok;
}

void mouse_push(const mouse_packet_t *p)
{
    random_add(p, sizeof *p);
    int next = (mq_head + 1) % MQUEUE;
    if (next == mq_tail)
        return;
    mqueue[mq_head] = *p;
    mq_head = next;
}

bool mouse_pending(void) { return mq_head != mq_tail; }

bool mouse_get(mouse_packet_t *p)
{
    uint32_t f = irq_save();
    bool ok = mq_head != mq_tail;
    if (ok) {
        *p = mqueue[mq_tail];
        mq_tail = (mq_tail + 1) % MQUEUE;
    }
    irq_restore(f);
    return ok;
}
