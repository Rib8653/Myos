/* RibOS - Sticky Notes: little coloured notes on the desktop.
 *
 * Each note is a window without a frame: a bar along the top to drag it by,
 * with + for a new note and x to throw it away, and the text below. Right-
 * click a note for its colour. The notes are kept in $System\StickyNotes.dat
 * and come back the next time Sticky Notes starts. */
#include "apps.h"
#include "fs.h"

#define NOTE_W   220
#define NOTE_H   200
#define BAR_H    22
#define MAX_TEXT 2000
#define DATA     "$System/StickyNotes.dat"

static const struct { const char *name; uint32_t bg, bar; } colours[] = {
    { "Yellow", 0xFDF8A6, 0xF3E874 }, { "Blue", 0xD4ECFA, 0xB4DAF2 }, { "Green", 0xD4F7C6, 0xB4EAA0 },
    { "Pink", 0xF9D6EC, 0xF2B8DC }, { "Purple", 0xE2D4F8, 0xCDB8F2 }, { "White", 0xFFFFFF, 0xEDEDED },
};
enum { CMD_COLOUR = 1, CMD_DELETE = 20, CMD_NEW };
static const menu_item_t menu_items[] = {
    { "Yellow", CMD_COLOUR + 0 }, { "Blue", CMD_COLOUR + 1 }, { "Green", CMD_COLOUR + 2 }, { "Pink", CMD_COLOUR + 3 },
    { "Purple", CMD_COLOUR + 4 }, { "White", CMD_COLOUR + 5 }, { "-", 0 }, { "New Note", CMD_NEW },
    { "Delete Note", CMD_DELETE },
};
static const menu_t note_menu = MENU("", menu_items);

typedef struct {
    char text[MAX_TEXT];
    int len, caret, colour, top;
    int lx, ly;                     /* where it was: to notice moves */
} note_t;

static bool loading, save_soon;
static uint32_t save_at;

static window_t *new_note(int x, int y, int colour, const char *text);

static int note_count(void)
{
    int n = 0;
    for (int i = 0; i < wm_count(); i++)
        n += wm_get(i)->app && !strcmp(wm_get(i)->app->file, "STICKY.EXE") && !wm_get(i)->dead;
    return n;
}

static void save_all(void)
{
    char *buf = kmalloc(32 * (MAX_TEXT + 64));
    if (!buf)
        return;
    int n = 0;
    for (int i = 0; i < wm_count(); i++) {
        window_t *w = wm_get(i);
        if (!w->app || strcmp(w->app->file, "STICKY.EXE") || w->dead || n > 31 * (MAX_TEXT + 64))
            continue;
        note_t *nt = w->data;
        n += ksnprintf(buf + n, 64, "@note %d %d %d\n", w->x, w->y, nt->colour);
        for (int k = 0; k < nt->len; k++)
            buf[n++] = nt->text[k] == '\n' ? '\x01' : nt->text[k];     /* one line per note */
        buf[n++] = '\n';
    }
    fs_write(DATA, buf, n);
    kfree(buf);
}

static void changed(void)
{
    save_soon = true;
    save_at = timer_ms();
}

/* the lines of a note, wrapped to its width: start of line k, or -1 */
static int wrap(note_t *nt, int width, int *starts, int max)
{
    int n = 0, pos = 0;
    while (n < max) {
        starts[n++] = pos;
        int end = pos, space = -1;
        while (end < nt->len && nt->text[end] != '\n' && gfx_text_width_n(nt->text + pos, end - pos + 1) <= width) {
            if (nt->text[end] == ' ')
                space = end;
            end++;
        }
        if (end >= nt->len)
            break;
        if (nt->text[end] == '\n')
            pos = end + 1;
        else
            pos = space > pos ? space + 1 : MAX(end, pos + 1);
    }
    return n;
}

static void paint(window_t *w)
{
    note_t *nt = w->data;
    int c = nt->colour;
    gfx_fill(0, 0, w->cw, w->ch, colours[c].bg);
    gfx_gradient(0, 0, w->cw, BAR_H, colours[c].bar, colours[c].bg);
    gfx_rect(0, 0, w->cw, w->ch, color_mix(colours[c].bar, COL_BLACK, 60));
    bool active = wm_focused() == w;
    uint32_t ink = color_mix(colours[c].bar, COL_BLACK, active ? 150 : 90);
    gfx_fill(7, 10, 11, 2, ink);                    /* + */
    gfx_fill(11, 6, 2, 11, ink);
    for (int i = 0; i < 9; i++) {                   /* x */
        gfx_pixel(w->cw - 17 + i, 7 + i, ink);
        gfx_pixel(w->cw - 16 + i, 7 + i, ink);
        gfx_pixel(w->cw - 9 - i, 7 + i, ink);
        gfx_pixel(w->cw - 8 - i, 7 + i, ink);
    }
    int starts[64];
    int n = wrap(nt, w->cw - 16, starts, 64);
    int y = BAR_H + 6;
    for (int i = 0; i < n && y < w->ch - 4; i++, y += FONT_H + 2) {
        int end = i + 1 < n ? starts[i + 1] : nt->len;
        while (end > starts[i] && (nt->text[end - 1] == '\n' || nt->text[end - 1] == ' ') && i + 1 < n)
            end--;
        gfx_text_n(8, y, nt->text + starts[i], end - starts[i], 0x202020, COL_NONE);
        if (active && nt->caret >= starts[i] && (i + 1 >= n || nt->caret < starts[i + 1]))
            gfx_vline(8 + gfx_text_width_n(nt->text + starts[i], nt->caret - starts[i]), y, FONT_H, COL_BLACK);
    }
    /* a folded corner */
    for (int i = 0; i < 12; i++)
        gfx_hline(w->cw - 12 + i, w->ch - 1 - i, 12 - i, color_mix(colours[c].bar, COL_BLACK, 30));
}

static void delete_answer(void *ctx, bool ok)
{
    window_t *w = ctx;
    if (!ok)
        return;
    for (int i = 0; i < wm_count(); i++)
        if (wm_get(i) == w) {
            wm_close(w);
            changed();
            return;
        }
}

static void key(window_t *w, int k, int mods)
{
    note_t *nt = w->data;
    if (k == KEY_BACKSPACE) {
        if (nt->caret > 0) {
            memmove(nt->text + nt->caret - 1, nt->text + nt->caret, nt->len - nt->caret);
            nt->len--;
            nt->caret--;
        }
    } else if (k == KEY_DELETE) {
        if (nt->caret < nt->len) {
            memmove(nt->text + nt->caret, nt->text + nt->caret + 1, nt->len - nt->caret - 1);
            nt->len--;
        }
    } else if (k == KEY_LEFT) {
        if (nt->caret > 0) nt->caret--;
    } else if (k == KEY_RIGHT) {
        if (nt->caret < nt->len) nt->caret++;
    } else if (k == KEY_HOME) {
        while (nt->caret > 0 && nt->text[nt->caret - 1] != '\n') nt->caret--;
    } else if (k == KEY_END) {
        while (nt->caret < nt->len && nt->text[nt->caret] != '\n') nt->caret++;
    } else if ((k == KEY_ENTER || (k >= 32 && k < 127)) && nt->len < MAX_TEXT - 1 && !(mods & MOD_CTRL)) {
        memmove(nt->text + nt->caret + 1, nt->text + nt->caret, nt->len - nt->caret);
        nt->text[nt->caret++] = k == KEY_ENTER ? '\n' : (char)k;
        nt->len++;
    } else if ((mods & MOD_CTRL) && (k == 'n' || k == 'N')) {
        new_note(w->x + 30, w->y + 30, nt->colour, NULL);
        return;
    } else {
        return;
    }
    nt->text[nt->len] = 0;
    changed();
    wm_invalidate();
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    note_t *nt = w->data;
    if (ev == EV_DOWN && (buttons & MOUSE_RIGHT)) {
        wm_popup_menu(w, &note_menu, w->cx + x, w->cy + y);
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (y < BAR_H) {
        if (x < 22)
            new_note(w->x + 24, w->y + 24, nt->colour, NULL);
        else if (x >= w->cw - 22)
            wm_confirm("Sticky Notes", "Are you sure you want to delete this note?", delete_answer, w);
        else
            wm_drag_window(w);
        return;
    }
    /* put the caret where the click was */
    int starts[64];
    int n = wrap(nt, w->cw - 16, starts, 64);
    int line = CLAMP((y - BAR_H - 6) / (FONT_H + 2), 0, n - 1);
    int end = line + 1 < n ? starts[line + 1] : nt->len;
    int best = starts[line];
    for (int i = starts[line]; i <= end; i++)
        if (gfx_text_width_n(nt->text + starts[line], i - starts[line]) <= x - 8)
            best = i;
    nt->caret = MIN(best, nt->len);
    if (line + 1 < n && nt->caret == starts[line + 1] && nt->caret > starts[line])
        nt->caret--;
    wm_invalidate();
}

static void command(window_t *w, int cmd)
{
    note_t *nt = w->data;
    if (cmd >= CMD_COLOUR && cmd < CMD_COLOUR + (int)ARRAY_SIZE(colours)) {
        nt->colour = cmd - CMD_COLOUR;
        changed();
        wm_invalidate();
    } else if (cmd == CMD_NEW) {
        new_note(w->x + 24, w->y + 24, nt->colour, NULL);
    } else if (cmd == CMD_DELETE) {
        wm_confirm("Sticky Notes", "Are you sure you want to delete this note?", delete_answer, w);
    }
}

static void tick(window_t *w)
{
    note_t *nt = w->data;
    if (w->x != nt->lx || w->y != nt->ly) {     /* moved: remember where */
        bool first = nt->lx == -1;
        nt->lx = w->x;
        nt->ly = w->y;
        if (!first)
            changed();
    }
    if (save_soon && timer_ms() - save_at > 800) {
        save_soon = false;
        save_all();
    }
}

static void destroy(window_t *w)
{
    kfree(w->data);
    if (!loading)
        changed();
}

static window_t *new_note(int x, int y, int colour, const char *text)
{
    window_t *w = wm_create("Sticky Note", ICON_STICKY);
    if (!w)
        return NULL;
    note_t *nt = kzalloc(sizeof *nt);
    if (!nt) {
        wm_destroy(w);
        return NULL;
    }
    w->app = app_find("STICKY.EXE");
    w->data = nt;
    w->frameless = true;
    w->resizable = false;
    w->bg = colours[colour].bg;
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_tick = tick;
    w->on_destroy = destroy;
    nt->colour = CLAMP(colour, 0, (int)ARRAY_SIZE(colours) - 1);
    nt->lx = nt->ly = -1;
    if (text) {
        strlcpy(nt->text, text, sizeof nt->text);
        nt->len = strlen(nt->text);
        nt->caret = nt->len;
    }
    wm_set_client_size(w, NOTE_W, NOTE_H);
    wm_move(w, CLAMP(x, 0, scr_w - NOTE_W), CLAMP(y, 0, scr_h - NOTE_H - TASKBAR_H));
    wm_focus(w);
    if (!loading)
        changed();
    return w;
}

window_t *sticky_launch(const char *arg)
{
    /* the first time: the notes from last time; afterwards: a new one */
    if (note_count() == 0) {
        file_t *f = fs_find(DATA);
        if (f && f->size) {
            window_t *last = NULL;
            loading = true;
            const char *s = (const char *)f->data, *end = s + f->size;
            while (s < end) {
                const char *nl = memchr(s, '\n', end - s);
                if (!nl)
                    break;
                int x = 0, y = 0, c = 0;
                if (!strncmp(s, "@note ", 6)) {
                    const char *p = s + 6;
                    x = (int)strtol(p, &p, 10);
                    y = (int)strtol(p, &p, 10);
                    c = (int)strtol(p, &p, 10);
                    const char *t = nl + 1, *tnl = memchr(t, '\n', end - t);
                    if (!tnl)
                        tnl = end;
                    char text[MAX_TEXT];
                    int n = MIN((int)(tnl - t), MAX_TEXT - 1);
                    for (int i = 0; i < n; i++)
                        text[i] = t[i] == '\x01' ? '\n' : t[i];
                    text[n] = 0;
                    last = new_note(x, y, c, text);
                    s = tnl + 1;
                    continue;
                }
                s = nl + 1;
            }
            loading = false;
            if (last)
                return last;
        }
        return new_note(scr_w - NOTE_W - 40, 40, 0, NULL);
    }
    return new_note(scr_w - NOTE_W - 60, 60, 0, NULL);
}
