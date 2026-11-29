/* RibOS - the window manager.
 *
 * Overlapping windows in the style of the mid-1990s: a 3D frame, a title
 * bar with the program's small icon, minimize, maximize and close buttons,
 * windows dragged and sized as an outline, and a taskbar along the bottom
 * of the screen (taskbar.c) with the Start menu (menu.c, shell.c).
 *
 * wins[] holds the windows from the bottom of the pile to the top. */
#include "wm_internal.h"
#include "apps.h"
#include "net.h"
#include "fs.h"
#include "proc.h"

#define MAX_WINDOWS 32
#define BTN_W (theme.ten ? 46 : theme.aero ? 43 : theme.xp ? 21 : 16)     /* the close button */
#define BTN_H (theme.ten ? TITLE_H : theme.aero ? 19 : theme.xp ? 21 : 14)
/* the Aero look's minimize and maximize buttons are narrower than close */
#define BTN_W_OF(kind) (theme.aero && !theme.ten && (kind) % 100 != HT_CLOSE ? 26 : BTN_W)
#define SIDE_W (theme.ten ? BTN_W : 26)     /* minimize and maximize */
#define GRAB 6                              /* RibOS 10: the resize border outside the thin frame */

static window_t *wins[MAX_WINDOWS];
static int nwins;
static window_t *graveyard[MAX_WINDOWS * 2];
static int ndead;
static window_t *focus, *capture;
static bool dirty = true;
static int cascade_next;

int ptr_x, ptr_y, ptr_buttons;
uint32_t idle_ms;                   /* time spent waiting for something to do */
static uint32_t last_click_time, last_input;
static int last_click_x, last_click_y;
static bool last_double;

/* a title-bar button held down, and the one the pointer is over */
static struct { window_t *w; int ht; bool inside; } held;
static struct { window_t *w; int ht; } hot;
static bool paint_hot;

/* dragging a window or one of its edges */
enum { DRAG_NONE, DRAG_PENDING, DRAG_ACTIVE };
#define EDGE_L 1
#define EDGE_R 2
#define EDGE_T 4
#define EDGE_B 8
static struct {
    int mode, edges;            /* edges == 0: moving */
    window_t *w;
    int sx, sy, ox, oy, ow, oh, nx, ny, nw, nh;
    int snap;                   /* Aero Snap: 1 maximize, 2 left half, 3 right half */
} drag;

/* Alt+Tab */
static struct { bool on; window_t *list[MAX_WINDOWS]; int n, sel; } sw;

void wm_invalidate(void) { dirty = true; }
void wm_pointer(int *x, int *y) { *x = ptr_x; *y = ptr_y; }

/* the clipboard: text, shared by everything */
static char *clip_text;
static int clip_len;
void clipboard_set(const char *s, int n)
{
    char *t = kmalloc(n + 1);
    if (!t)
        return;
    memcpy(t, s, n);
    t[n] = 0;
    kfree(clip_text);
    clip_text = t;
    clip_len = n;
}
const char *clipboard_get(int *n)
{
    *n = clip_len;
    return clip_text ? clip_text : "";
}
window_t *wm_focused(void) { return focus; }
int wm_count(void) { return nwins; }
window_t *wm_get(int i) { return (i >= 0 && i < nwins) ? wins[i] : NULL; }
bool wm_is_double(void) { return last_double; }
static bool alive(window_t *w);
bool wm_is_window(window_t *w) { return alive(w); }   /* still open (for callbacks that come later) */
int wm_work_h(void) { return scr_h - TASKBAR_H; }

void wm_work_area(int *x, int *y, int *w, int *h)
{
    *x = 0;
    *y = 0;
    *w = scr_w;
    *h = wm_work_h();
}

static bool alive(window_t *w)
{
    for (int i = 0; i < nwins; i++)
        if (wins[i] == w)
            return true;
    return false;
}

/* ---- geometry --------------------------------------------------------------- */

static int frame_of(window_t *w) { return w->frameless ? 0 : w->resizable ? FRAME : THIN_FRAME; }
static int deco_top(window_t *w) { return w->frameless ? 0 : frame_of(w) + TITLE_H + 1 + (w->nmenus ? MENU_H : 0); }

/* how far the client area is in from each edge of a window's frame */
void wm_frame_extents(bool resizable, int *l, int *t, int *r, int *b)
{
    int f = resizable ? FRAME : THIN_FRAME;
    *l = *r = *b = f;
    *t = f + TITLE_H + 1;
}

int menubar_y(window_t *w) { return w->y + frame_of(w) + TITLE_H + 1; }

static void update_client(window_t *w)
{
    int f = frame_of(w);
    if (w->maximized) {
        w->x = -f;
        w->y = -f;
        w->w = scr_w + 2 * f;
        w->h = wm_work_h() + 2 * f;
    }
    w->cx = w->x + f;
    w->cy = w->y + deco_top(w);
    w->cw = w->w - 2 * f;
    w->ch = w->y + w->h - f - w->cy;
}

static bool dialog_style(window_t *w) { return w->no_minimize && w->no_maximize; }

/* x of each title-bar button, or -1000 if it has none */
static void title_buttons(window_t *w, int *min_x, int *max_x, int *close_x)
{
    int f = frame_of(w), right = w->x + w->w - f - (theme.xp ? 3 : 2);
    if (theme.ten)                          /* flush with the top right corner */
        right = w->x + w->w - f;
    else if (theme.aero)                         /* hanging from the top edge, as one group */
        right = w->x + w->w - (w->maximized ? f + 2 : 6);
    *close_x = right - BTN_W;
    if (dialog_style(w)) {
        *min_x = *max_x = -1000;
        return;
    }
    if (theme.aero) {
        *max_x = *close_x - SIDE_W;
        *min_x = *max_x - SIDE_W;
        return;
    }
    *max_x = *close_x - 2 - BTN_W;
    *min_x = *max_x - BTN_W - (theme.xp ? 2 : 0);
}

/* the top of the title-bar buttons */
static int button_y(window_t *w)
{
    if (theme.ten)
        return w->y + frame_of(w);
    if (theme.aero)
        return w->y + (w->maximized ? frame_of(w) : 1);
    return w->y + frame_of(w) + (TITLE_H - BTN_H) / 2;
}

enum { HT_NONE, HT_CLIENT, HT_TITLE, HT_MENU, HT_SYSBOX, HT_MIN, HT_MAX, HT_CLOSE, HT_BORDER };

static int hit_test(window_t *w, int x, int y, int *edges)
{
    if (w->minimized)
        return HT_NONE;
    *edges = 0;
    /* RibOS 10's frame is one pixel: the resize border is just outside it */
    int g = theme.ten && w->resizable && !w->maximized && !w->frameless ? GRAB : 0;
    if (x < w->x - g || y < w->y - g || x >= w->x + w->w + g || y >= w->y + w->h + g)
        return HT_NONE;
    if (g && (x < w->x || y < w->y || x >= w->x + w->w || y >= w->y + w->h)) {
        int e = 0, corner = 12;
        if (x < w->x + corner) e |= EDGE_L;
        if (x >= w->x + w->w - corner) e |= EDGE_R;
        if (y < w->y + corner) e |= EDGE_T;
        if (y >= w->y + w->h - corner) e |= EDGE_B;
        *edges = e;
        return HT_BORDER;
    }
    int f = frame_of(w);
    if (w->frameless)
        return HT_CLIENT;
    if (theme.aero) {                       /* the buttons reach into the top edge */
        int min_x, max_x, close_x, by = button_y(w);
        title_buttons(w, &min_x, &max_x, &close_x);
        if (y >= by && y < by + BTN_H) {
            if (x >= close_x && x < close_x + BTN_W) return HT_CLOSE;
            if (x >= max_x && x < max_x + SIDE_W) return HT_MAX;
            if (x >= min_x && x < min_x + SIDE_W) return HT_MIN;
        }
    }
    if (x < w->x + f || x >= w->x + w->w - f || y < w->y + f || y >= w->y + w->h - f) {
        if (!w->resizable || w->maximized)
            return HT_TITLE;            /* fixed frames just let you grab the window */
        int e = 0, corner = 16;
        if (x < w->x + f) e |= EDGE_L;
        if (x >= w->x + w->w - f) e |= EDGE_R;
        if (y < w->y + f) e |= EDGE_T;
        if (y >= w->y + w->h - f) e |= EDGE_B;
        if (e & (EDGE_T | EDGE_B)) {
            if (x < w->x + corner) e |= EDGE_L;
            if (x >= w->x + w->w - corner) e |= EDGE_R;
        }
        if (e & (EDGE_L | EDGE_R)) {
            if (y < w->y + corner) e |= EDGE_T;
            if (y >= w->y + w->h - corner) e |= EDGE_B;
        }
        *edges = e;
        return HT_BORDER;
    }
    int ty = w->y + f;
    if (y < ty + TITLE_H) {
        int min_x, max_x, close_x;
        title_buttons(w, &min_x, &max_x, &close_x);
        int by = button_y(w);
        bool on_btn_row = y >= by && y < by + BTN_H && !theme.aero;
        if (x < w->x + f + 18)
            return HT_SYSBOX;
        if (on_btn_row && x >= close_x && x < close_x + BTN_W) return HT_CLOSE;
        if (on_btn_row && x >= max_x && x < max_x + BTN_W) return HT_MAX;
        if (on_btn_row && x >= min_x && x < min_x + BTN_W) return HT_MIN;
        return HT_TITLE;
    }
    if (w->nmenus && y >= menubar_y(w) && y < menubar_y(w) + MENU_H)
        return HT_MENU;
    if (y >= w->cy)
        return HT_CLIENT;
    return HT_TITLE;
}

static window_t *window_at(int x, int y, int *ht, int *edges)
{
    for (int pass = 0; pass < 2; pass++)    /* windows on the desktop come last */
    for (int i = nwins - 1; i >= 0; i--) {
        if (wins[i]->on_desktop != (pass == 1))
            continue;
        int e = 0, h = hit_test(wins[i], x, y, &e);
        if (h != HT_NONE) {
            if (ht) *ht = h;
            if (edges) *edges = e;
            return wins[i];
        }
    }
    return NULL;
}

/* ---- window list -------------------------------------------------------------- */

static window_t *top_visible(window_t *except)
{
    for (int i = nwins - 1; i >= 0; i--)
        if (wins[i] != except && !wins[i]->minimized)
            return wins[i];
    return NULL;
}

static void raise_window(window_t *w)
{
    int i = 0;
    while (i < nwins && wins[i] != w)
        i++;
    if (i == nwins)
        return;
    memmove(&wins[i], &wins[i + 1], (nwins - i - 1) * sizeof(window_t *));
    wins[nwins - 1] = w;
}

window_t *wm_create(const char *title, int icon)
{
    if (nwins >= MAX_WINDOWS) {
        wm_message_icon("Too many windows", "Close a window before opening another one.", ICON_WARNING);
        return NULL;
    }
    window_t *w = kzalloc(sizeof *w);
    if (!w)
        return NULL;
    strlcpy(w->title, title, sizeof w->title);
    w->icon = icon;
    w->bg = COL_WHITE;
    w->resizable = true;
    w->min_w = 120;
    w->min_h = 40;
    int off = (cascade_next++ % 8) * (TITLE_H + 4);
    w->x = 24 + off;
    w->y = 16 + off;
    w->w = MIN(520, scr_w - 48);
    w->h = MIN(380, wm_work_h() - 64);
    wins[nwins++] = w;
    focus = w;
    dirty = true;
    update_client(w);
    return w;
}

void wm_move(window_t *w, int x, int y)
{
    w->x = CLAMP(x, -w->w + 64, scr_w - 64);
    w->y = CLAMP(y, 0, wm_work_h() - TITLE_H - 8);
    update_client(w);
    dirty = true;
}

void wm_center(window_t *w)
{
    wm_move(w, (scr_w - w->w) / 2, MAX((wm_work_h() - w->h) / 2, 0));
}

void wm_set_client_size(window_t *w, int cw, int ch)
{
    w->w = MIN(cw + 2 * frame_of(w), scr_w);
    w->h = MIN(ch + deco_top(w) + frame_of(w), wm_work_h());
    if (w->x + w->w > scr_w)
        w->x = MAX(scr_w - w->w, 0);
    if (w->y + w->h > wm_work_h())
        w->y = MAX(wm_work_h() - w->h, 0);
    update_client(w);
    dirty = true;
}

void wm_destroy(window_t *w)
{
    int i = 0;
    while (i < nwins && wins[i] != w)
        i++;
    if (i == nwins)
        return;
    memmove(&wins[i], &wins[i + 1], (nwins - i - 1) * sizeof(window_t *));
    nwins--;
    w->dead = true;
    if (ndead < (int)ARRAY_SIZE(graveyard))
        graveyard[ndead++] = w;
    if (capture == w) capture = NULL;
    if (drag.w == w) {
        if (drag.mode == DRAG_ACTIVE)
            gfx_outline_hide();
        drag.mode = DRAG_NONE, drag.w = NULL;
    }
    if (held.w == w) held.w = NULL;
    menu_forget(w);
    dlg_forget(w);
    if (focus == w)
        focus = top_visible(NULL);
    sw.on = false;
    dirty = true;
}

static void bury_dead(void)
{
    for (int i = 0; i < ndead; i++) {
        window_t *w = graveyard[i];
        if (w->on_destroy)
            w->on_destroy(w);
        kfree(w);
    }
    ndead = 0;
}

void wm_close(window_t *w)
{
    if (!w || w->dead)
        return;
    if (w->on_close && !w->on_close(w))
        return;
    wm_destroy(w);
}

void wm_focus(window_t *w)
{
    if (!w)
        return;
    raise_window(w);
    focus = w;
    desktop_deselect();
    dirty = true;
}

/* the "exploding rectangle" between a window and its taskbar button */
void wm_zoom_rect(int x0, int y0, int w0, int h0, int x1, int y1, int w1, int h1)
{
    for (int i = 1; i <= 8; i++) {
        gfx_outline_show(x0 + (x1 - x0) * i / 9, y0 + (y1 - y0) * i / 9, MAX(w0 + (w1 - w0) * i / 9, 8),
                         MAX(h0 + (h1 - h0) * i / 9, 8), 2);
        timer_sleep(12);
    }
    gfx_outline_hide();
}

void wm_minimize(window_t *w)
{
    if (w->minimized || w->no_minimize)
        return;
    int bx, by, bw, bh;
    taskbar_button_rect(w, &bx, &by, &bw, &bh);
    wm_zoom_rect(w->x, w->y, w->w, w->h, bx, by, bw, bh);
    w->minimized = true;
    if (capture == w)
        capture = NULL;
    focus = top_visible(w);
    dirty = true;
}

void wm_restore(window_t *w)
{
    if (w->minimized) {
        int bx, by, bw, bh;
        taskbar_button_rect(w, &bx, &by, &bw, &bh);
        update_client(w);
        wm_zoom_rect(bx, by, bw, bh, w->x, w->y, w->w, w->h);
        w->minimized = false;
    } else if (w->maximized) {
        w->maximized = false;
        w->x = w->rx;
        w->y = w->ry;
        w->w = w->rw;
        w->h = w->rh;
    }
    update_client(w);
    wm_focus(w);
}

void wm_switch_to(window_t *w)
{
    if (w->minimized)
        wm_restore(w);
    else
        wm_focus(w);
}

void wm_maximize(window_t *w)
{
    if (w->no_maximize)
        return;
    if (!w->maximized) {
        w->rx = w->x;
        w->ry = w->y;
        w->rw = w->w;
        w->rh = w->h;
        w->maximized = true;
    }
    w->minimized = false;
    update_client(w);
    wm_focus(w);
}

bool wm_set_screen(int sw, int sh)
{
    if (!gfx_set_mode(sw, sh))
        return false;
    for (int i = 0; i < nwins; i++) {
        window_t *w = wins[i];
        if (!w->maximized) {
            w->w = MIN(w->w, scr_w);
            w->h = MIN(w->h, wm_work_h());
            w->x = CLAMP(w->x, 0, MAX(scr_w - w->w, 0));
            w->y = CLAMP(w->y, 0, MAX(wm_work_h() - w->h, 0));
        }
        update_client(w);
    }
    ptr_x = MIN(ptr_x, scr_w - 1);
    ptr_y = MIN(ptr_y, scr_h - 1);
    wallpaper_refresh();
    wm_invalidate();
    return true;
}

void wm_toggle_zoom(window_t *w)
{
    if (w->maximized)
        wm_restore(w);
    else
        wm_maximize(w);
}

void wm_set_title(window_t *w, const char *title)
{
    strlcpy(w->title, title, sizeof w->title);
    dirty = true;
}

void wm_cascade(void)
{
    int k = 0;
    for (int i = 0; i < nwins; i++) {
        window_t *w = wins[i];
        if (w->minimized)
            continue;
        if (w->maximized)
            wm_restore(w);
        int off = k++ * (TITLE_H + 6);
        w->x = off % (scr_w / 3);
        w->y = off % (wm_work_h() / 3);
        if (w->resizable) {
            w->w = scr_w * 2 / 3;
            w->h = wm_work_h() * 2 / 3;
        }
        update_client(w);
    }
    dirty = true;
}

void wm_tile(bool side_by_side)
{
    window_t *list[MAX_WINDOWS];
    int n = 0;
    for (int i = nwins - 1; i >= 0; i--)
        if (!wins[i]->minimized)
            list[n++] = wins[i];
    if (!n)
        return;
    int lines = n <= 3 ? 1 : n <= 8 ? 2 : 3, idx = 0, area_h = wm_work_h();
    for (int l = 0; l < lines; l++) {
        int count = n / lines + (l < n % lines ? 1 : 0);
        for (int k = 0; k < count; k++, idx++) {
            window_t *w = list[idx];
            w->maximized = false;
            if (side_by_side) {             /* columns, stacked in lines */
                w->x = scr_w * k / count;
                w->w = scr_w * (k + 1) / count - w->x;
                w->y = area_h * l / lines;
                w->h = area_h * (l + 1) / lines - w->y;
            } else {                        /* rows, side by side in lines */
                w->y = area_h * k / count;
                w->h = area_h * (k + 1) / count - w->y;
                w->x = scr_w * l / lines;
                w->w = scr_w * (l + 1) / lines - w->x;
            }
            update_client(w);
        }
    }
    dirty = true;
}

void wm_minimize_all(void)
{
    for (int i = 0; i < nwins; i++)
        if (!wins[i]->no_minimize)
            wins[i]->minimized = true;
    focus = NULL;
    dirty = true;
}

/* ---- drawing ---------------------------------------------------------------------- */

static void glyph(int x, int y, int kind, uint32_t c)  /* inside a 16x14 button */
{
    switch (kind) {
    case HT_MIN:
        gfx_fill(x + 4, y + 9, 6, 2, c);
        break;
    case HT_MAX:
        gfx_rect(x + 3, y + 2, 9, 9, c);
        gfx_hline(x + 3, y + 3, 9, c);
        break;
    case HT_MAX + 100:                  /* restore: two windows */
        gfx_rect(x + 5, y + 1, 6, 6, c);
        gfx_hline(x + 5, y + 2, 6, c);
        gfx_fill(x + 3, y + 4, 6, 6, theme.face);
        gfx_rect(x + 3, y + 4, 6, 6, c);
        gfx_hline(x + 3, y + 5, 6, c);
        break;
    case HT_CLOSE:
        for (int i = 0; i < 7; i++) {
            gfx_fill(x + 4 + i, y + 3 + i, 2, 1, c);
            gfx_fill(x + 10 - i, y + 3 + i, 2, 1, c);
        }
        break;
    }
}

/* the XP title-bar buttons: 21x21, rounded, white glyphs */
static void xp_glyph(int x, int y, int kind, uint32_t c, uint32_t bg)
{
    switch (kind) {
    case HT_MIN:
        gfx_fill(x + 5, y + 13, 7, 3, c);
        break;
    case HT_MAX:
        gfx_rect(x + 5, y + 5, 11, 11, c);
        gfx_fill(x + 5, y + 5, 11, 3, c);
        break;
    case HT_MAX + 100:
        gfx_rect(x + 8, y + 4, 8, 8, c);
        gfx_fill(x + 8, y + 4, 8, 2, c);
        gfx_fill(x + 5, y + 8, 8, 8, bg);
        gfx_rect(x + 5, y + 8, 8, 8, c);
        gfx_fill(x + 5, y + 8, 8, 2, c);
        break;
    case HT_CLOSE:
        for (int i = 0; i < 9; i++) {
            gfx_fill(x + 5 + i, y + 5 + i, 3, 2, c);
            gfx_fill(x + 13 - i, y + 5 + i, 3, 2, c);
        }
        break;
    }
}

/* the Aero look's caption buttons: glass, with a red close button */
static void aero_glyph(int x, int y, int bw, int kind, uint32_t c)
{
    int cx = x + bw / 2, cy = y + BTN_H / 2;
    switch (kind) {
    case HT_MIN:
        gfx_fill(cx - 5, cy + 2, 10, 3, c);
        break;
    case HT_MAX:
        gfx_rect(cx - 5, cy - 4, 10, 8, c);
        gfx_fill(cx - 5, cy - 4, 10, 3, c);
        break;
    case HT_MAX + 100:
        gfx_rect(cx - 2, cy - 5, 8, 6, c);
        gfx_fill(cx - 2, cy - 5, 8, 2, c);
        gfx_rect(cx - 6, cy - 1, 8, 6, c);
        gfx_fill(cx - 6, cy - 1, 8, 2, c);
        break;
    case HT_CLOSE:
        for (int i = 0; i < 8; i++) {
            gfx_fill(cx - 5 + i, cy - 4 + i, 3, 1, c);
            gfx_fill(cx + 2 - i, cy - 4 + i, 3, 1, c);
        }
        break;
    }
}

static void aero_button(int x, int y, int kind, bool down, bool hover, bool enabled, bool active)
{
    int bw = BTN_W_OF(kind), bh = BTN_H;
    if (kind % 100 == HT_CLOSE) {
        uint32_t t1 = 0xE8A493, t2 = 0xD8705A, b1 = 0xC7381E, b2 = 0xD9694A;
        if (hover && !down)
            t1 = 0xF7BBAA, t2 = 0xEF8064, b1 = 0xE0401C, b2 = 0xF26A3E;
        if (down)
            t1 = 0xC86A55, t2 = 0xB0402A, b1 = 0x8E1C08, b2 = 0xA8381C;
        if (!active && !hover)
            t1 = color_mix(t1, 0xD8E0EA, 170), t2 = color_mix(t2, 0xD8E0EA, 170),
            b1 = color_mix(b1, 0xC8D2DE, 170), b2 = color_mix(b2, 0xC8D2DE, 170);
        gfx_gradient(x, y, bw, bh / 2, t1, t2);
        gfx_gradient(x, y + bh / 2, bw, bh - bh / 2, b1, b2);
    } else {
        gfx_gradient_alpha(x, y, bw, bh / 2, COL_WHITE, COL_WHITE, 110, 60);
        gfx_gradient_alpha(x, y + bh / 2, bw, bh - bh / 2, 0x9CB8D8, 0xC8DCF0, 70, 110);
        if (hover && enabled)
            gfx_gradient_alpha(x, y, bw, bh, 0x9AD4FF, 0x2A8AE0, 120, 200);
        if (down && enabled)
            gfx_gradient_alpha(x, y, bw, bh, 0x2060A8, 0x6AA8E0, 200, 160);
    }
    uint32_t gc = enabled ? COL_WHITE : 0xC8D0DA;
    aero_glyph(x + 1, y + 1, bw, kind, 0x203040);
    aero_glyph(x, y, bw, kind, gc);
}

/* RibOS 10's caption buttons: flat, thin glyphs; close turns red under the pointer */
static void ten_button(int x, int y, int kind, bool down, bool hover, bool enabled, bool active)
{
    int bw = BTN_W, bh = BTN_H, cx = x + bw / 2, cy = y + bh / 2;
    uint32_t bg = active ? theme.title_active : theme.title_inactive;
    uint32_t c = active ? theme.title_active_text : theme.title_inactive_text;
    bool dark = ((bg >> 16 & 0xFF) + (bg >> 8 & 0xFF) + (bg & 0xFF)) < 384;
    if (kind % 100 == HT_CLOSE && (hover || down)) {
        gfx_fill(x, y, bw, bh, down ? 0xF1707A : 0xE81123);
        c = COL_WHITE;
    } else if (enabled && (hover || down)) {
        gfx_fill(x, y, bw, bh, color_mix(bg, dark ? COL_WHITE : COL_BLACK, down ? 50 : 26));
    }
    if (!enabled)
        c = color_mix(c, bg, 150);
    switch (kind) {
    case HT_MIN:
        gfx_hline(cx - 5, cy, 10, c);
        break;
    case HT_MAX:
        gfx_rect(cx - 5, cy - 5, 10, 10, c);
        break;
    case HT_MAX + 100:
        gfx_rect(cx - 5, cy - 3, 8, 8, c);
        gfx_hline(cx - 3, cy - 5, 8, c);
        gfx_vline(cx + 4, cy - 5, 8, c);
        break;
    case HT_CLOSE:
        for (int i = 0; i < 10; i++) {
            gfx_pixel(cx - 5 + i, cy - 5 + i, c);
            gfx_pixel(cx + 4 - i, cy - 5 + i, c);
        }
        break;
    }
}

void wm_paint_button(int x, int y, int kind, bool down, bool enabled, bool active)
{
    int bw = BTN_W, bh = BTN_H;
    if (theme.ten) {
        ten_button(x, y, kind, down, paint_hot, enabled, active);
        return;
    }
    if (theme.aero) {
        aero_button(x, y, kind, down, paint_hot, enabled, active);
        return;
    }
    if (theme.xp) {
        bool red = kind == HT_CLOSE;
        uint32_t top = red ? 0xE88A6C : 0x4D8DF8, bottom = red ? 0xC4361A : 0x1F57D6;
        if (theme.title_active_text == COL_BLACK && !red)                /* silver */
            top = 0xFFFFFF, bottom = 0xC8C9D6;
        if (down) {
            uint32_t t = top;
            top = color_mix(bottom, COL_BLACK, 30);
            bottom = t;
        }
        if (!active) {
            top = color_mix(top, theme.cap_in_top, 140);
            bottom = color_mix(bottom, theme.cap_in_bottom, 140);
        }
        gfx_gradient(x + 1, y + 1, bw - 2, bh - 2, top, bottom);
        ui_round_outline(x, y, bw, bh, active ? COL_WHITE : color_mix(COL_WHITE, theme.cap_in_top, 100));
        uint32_t gc = theme.title_active_text == COL_BLACK && !red ? 0x4D4D69 : COL_WHITE;
        if (!enabled)
            gc = color_mix(gc, bottom, 150);
        xp_glyph(x, y, kind, gc, color_mix(top, bottom, 128));
        return;
    }
    if (down) {
        gfx_fill(x, y, bw, bh, theme.face);
        gfx_rect(x, y, bw, bh, theme.dark);
        gfx_rect(x + 1, y + 1, bw - 2, bh - 2, theme.shadow);
    } else {
        gfx_fill(x, y, bw, bh, theme.face);
        ui_bevel(x, y, bw, bh, true);
    }
    int off = down ? 1 : 0;
    if (!enabled) {
        glyph(x + 1, y + 1, kind, theme.hilight);
        glyph(x, y, kind, theme.shadow);
    } else {
        glyph(x + off, y + off, kind, theme.button_text);
    }
}

static void title_button(window_t *w, int x, int y, int kind, bool enabled)
{
    bool down = held.w == w && held.ht == (kind % 100) && held.inside;
    paint_hot = hot.w == w && hot.ht == kind % 100;
    wm_paint_button(x, y, kind, down, enabled, w == focus);
    paint_hot = false;
}

/* the title bar text, cut short with "..." if it does not fit */
static void caption_text(int x, int y, int max_w, const char *title, bool active)
{
    if (theme.ten) {
        gfx_set_view(x, y, MAX(max_w, 0), TITLE_H);
        gfx_text_ellipsis(0, (TITLE_H - FONT_H) / 2, max_w, title, false,
                          active ? theme.title_active_text : theme.title_inactive_text);
        gfx_reset_view();
        return;
    }
    if (theme.aero) {                       /* dark text glowing on the glass */
        char buf[80];
        strlcpy(buf, title, sizeof buf);
        int n = strlen(buf);
        while (n > 0 && gfx_text_width(buf) > max_w) {
            n--;
            buf[n] = 0;
            if (n > 3)
                memcpy(buf + n - 3, "...", 3);
        }
        gfx_set_view(0, y - 4, scr_w, TITLE_H + 8);
        gfx_text_glow(x, 4 + (TITLE_H - FONT_H) / 2, buf, false, active ? COL_BLACK : 0x3A3A3A, COL_WHITE,
                      active ? 200 : 150);
        gfx_reset_view();
        return;
    }
    if (!theme.xp) {
        gfx_set_view(x, y, MAX(max_w, 0), TITLE_H);
        gfx_text_ellipsis(0, 1, max_w, title, true, active ? theme.title_active_text : theme.title_inactive_text);
        gfx_reset_view();
        return;
    }
    char buf[80];
    strlcpy(buf, title, sizeof buf);
    int n = strlen(buf);
    while (n > 0 && gfx_font_width(&font_title, buf) > max_w) {
        n--;
        buf[n] = 0;
        if (n > 3)
            memcpy(buf + n - 3, "...", 3);
    }
    uint32_t fg = active ? theme.title_active_text : theme.title_inactive_text;
    int ty = y + (TITLE_H - font_title.height) / 2 + 1;
    if (active)
        gfx_text_font(&font_title, x + 1, ty + 1, buf, theme.cap_text_shadow);
    gfx_text_font(&font_title, x, ty, buf, fg);
}

/* the title bar and frame (and the edges of a dialog box) */
void wm_draw_caption(int x, int y, int w, int icon, bool active)
{
    uint32_t a = active ? theme.title_active : theme.title_inactive;
    uint32_t b = active ? theme.title_active2 : theme.title_inactive2;
    if (a == b) {
        gfx_fill(x, y, w, TITLE_H, a);
    } else {
        for (int i = 0; i < w; i += 2)
            gfx_fill(x + i, y, 2, TITLE_H, color_mix(a, b, i * 256 / MAX(w, 1)));
    }
    if (icon != ICON_NONE)
        icon_draw_small(icon, x + 1, y + 1);
}

/* the XP frame: a rounded title bar shading down from a light top edge,
 * and coloured borders */
static void xp_frame(int x, int y, int w, int h, int f, bool active)
{
    static const int inset[6] = { 5, 3, 2, 1, 1, 0 };
    int cap = f + TITLE_H;
    uint32_t top = active ? theme.cap_top : theme.cap_in_top, mid = active ? theme.cap_mid : theme.cap_in_bottom;
    uint32_t bottom = active ? theme.cap_bottom : theme.cap_in_bottom;
    uint32_t border = active ? theme.frame : theme.frame_in;
    uint32_t outer = color_mix(border, COL_BLACK, 70);
    for (int j = 0; j < cap; j++) {
        int in = j < 6 ? inset[j] : 0;
        uint32_t c = j < 3 ? color_mix(top, mid, j * 85) : color_mix(mid, bottom, (j - 3) * 256 / MAX(cap - 4, 1));
        gfx_hline(x + in, y + j, w - 2 * in, c);
        if (j >= 1)
            gfx_pixel(x + in, y + j, j < 4 ? color_mix(top, outer, 128) : outer),
            gfx_pixel(x + w - 1 - in, y + j, outer);
    }
    gfx_hline(x + 5, y, w - 10, color_mix(top, outer, 100));
    gfx_fill(x, y + cap, f, h - cap, border);
    gfx_fill(x + w - f, y + cap, f, h - cap, border);
    gfx_fill(x, y + h - f, w, f, border);
    gfx_vline(x, y + 4, h - 4, outer);
    gfx_vline(x + w - 1, y + 4, h - 4, outer);
    gfx_hline(x, y + h - 1, w, outer);
    gfx_vline(x + f - 1, y + cap, h - cap - f + 1, color_mix(border, COL_WHITE, 60));
}

/* the Aero look's frame: a soft shadow, then frosted glass tinted with the
 * scheme's colour, a sheen across the top and fine light and dark edges */
static void aero_frame(int x, int y, int w, int h, int f, bool active, bool maximized)
{
    int top = f + TITLE_H + 1;
    if (!maximized)
        gfx_shadow(x, y, w, h, 11, active ? 170 : 110);
    uint32_t tint = active ? theme.glass : theme.glass_in;
    int a = active ? theme.glass_alpha : theme.glass_alpha_in;
    int r = maximized ? 0 : 6;
    gfx_glass_round(x, y, w, top, tint, a, r, 0);
    gfx_glass(x, y + top, f, h - top, tint, a);
    gfx_glass(x + w - f, y + top, f, h - top, tint, a);
    gfx_glass_round(x + f, y + h - f, w - 2 * f, f, tint, a, 0, 0);
    /* light from above, and a few soft streaks */
    gfx_gradient_alpha(x + 2, y + 1, w - 4, 12, COL_WHITE, COL_WHITE, active ? 90 : 60, 0);
    for (int k = 0; k < 3; k++) {
        int sx = x + w / 5 + k * w / 4;
        for (int j = 0; j < top; j++)
            gfx_fill_alpha(sx - j / 2, y + j, 18 + k * 6, 1, COL_WHITE, active ? 14 : 8);
    }
    if (!maximized) {
        gfx_round_outline_alpha(x, y, w, h, r, 0x0A1420, active ? 190 : 130);
        gfx_round_outline_alpha(x + 1, y + 1, w - 2, h - 2, MAX(r - 1, 0), COL_WHITE, active ? 110 : 70);
    }
    /* the edge around the client area */
    gfx_rect(x + f - 1, y + top - 1, w - 2 * f + 2, h - top - f + 2, color_mix(tint, 0x0A1420, 140));
}

/* RibOS 10's frame: a flat title bar, a one-pixel border and a soft shadow */
static void ten_frame(int x, int y, int w, int h, int f, bool active, bool maximized)
{
    if (!maximized)
        gfx_shadow(x, y, w, h, 10, active ? 120 : 70);
    gfx_fill(x, y, w, f + TITLE_H + 1, active ? theme.title_active : theme.title_inactive);
    if (f > 0)
        gfx_rect(x, y, w, h, active ? theme.frame : theme.frame_in);
}

/* the caption buttons sit in a group with a dark rim */
static void aero_button_rim(int x, int y, int w)
{
    gfx_round_outline_alpha(x - 1, y - 1, w + 2, BTN_H + 2, 4, 0x0A1828, 200);
    gfx_round_outline_alpha(x, y, w, BTN_H, 3, COL_WHITE, 70);
}

/* a frame with a title and no buttons but close: dialog boxes */
void wm_paint_window(int x, int y, int w, int h, const char *title, int icon, bool active)
{
    int f = THIN_FRAME;
    if (theme.ten) {
        ten_frame(x, y, w, h, f, active, false);
        gfx_fill(x + f, y + f + TITLE_H + 1, w - 2 * f, h - 2 * f - TITLE_H - 1, theme.face);
        if (icon != ICON_NONE)
            icon_draw_small(icon, x + f + 7, y + f + (TITLE_H - 16) / 2);
    } else if (theme.aero) {
        aero_frame(x, y, w, h, f, active, false);
        gfx_fill(x + f, y + f + TITLE_H + 1, w - 2 * f, h - 2 * f - TITLE_H - 1, theme.face);
        if (icon != ICON_NONE)
            icon_draw_small(icon, x + f + 2, y + f + (TITLE_H - 16) / 2);
    } else if (theme.xp) {
        gfx_fill(x + f, y + f + TITLE_H, w - 2 * f, h - 2 * f - TITLE_H, theme.face);
        xp_frame(x, y, w, h, f, active);
        if (icon != ICON_NONE)
            icon_draw_small(icon, x + f + 3, y + f + (TITLE_H - 16) / 2);
    } else {
        gfx_fill(x, y, w, h, theme.face);
        ui_window_frame(x, y, w, h);
        wm_draw_caption(x + f, y + f, w - 2 * f, icon, active);
    }
    int bx, by;
    wm_close_button_xy(x, y, w, &bx, &by);
    int tx = x + f + (icon != ICON_NONE ? (theme.ten ? 30 : theme.xp ? 23 : 20) : theme.ten ? 10 : 4);
    caption_text(tx, y + f, bx - 4 - tx, title, active);
    wm_paint_button(bx, by, HT_CLOSE, false, true, active);
    if (theme.aero && !theme.ten)
        aero_button_rim(bx, by, BTN_W);
}

void wm_close_button_xy(int x, int y, int w, int *bx, int *by)
{
    if (theme.ten) {
        *bx = x + w - THIN_FRAME - BTN_W;
        *by = y + THIN_FRAME;
        return;
    }
    if (theme.aero) {
        *bx = x + w - 6 - BTN_W;
        *by = y + 1;
        return;
    }
    *bx = x + w - THIN_FRAME - (theme.xp ? 3 : 2) - BTN_W;
    *by = y + THIN_FRAME + (TITLE_H - BTN_H) / 2;
}

int wm_button_w(void) { return BTN_W; }
int wm_button_h(void) { return BTN_H; }

static void draw_window(window_t *w)
{
    bool active = (w == focus) && !sw.on;
    gfx_reset_view();
    if (w->frameless) {
        if (theme.aero && !w->on_desktop)
            gfx_shadow(w->x, w->y, w->w, w->h, 9, 140);
        if (w->bg != COL_NONE)
            gfx_fill(w->cx, w->cy, w->cw, w->ch, w->bg == COL_FACE ? theme.face : w->bg);
        if (w->on_paint && w->cw > 0 && w->ch > 0) {
            gfx_set_view(w->cx, w->cy, w->cw, w->ch);
            w->on_paint(w);
            gfx_reset_view();
        }
        return;
    }
    int f = frame_of(w), tx = w->x + f, ty = w->y + f, tw = w->w - 2 * f;
    if (theme.ten) {
        ten_frame(w->x, w->y, w->w, w->h, f, active, w->maximized);
        if (w->icon != ICON_NONE)
            icon_draw_small(w->icon, tx + 7, ty + (TITLE_H - 16) / 2);
    } else if (theme.aero) {
        aero_frame(w->x, w->y, w->w, w->h, f, active, w->maximized);
        if (w->icon != ICON_NONE)
            icon_draw_small(w->icon, tx + 1, ty + (TITLE_H - 16) / 2);
    } else if (theme.xp) {
        gfx_fill(w->x + f, w->y + f + TITLE_H, w->w - 2 * f, w->h - 2 * f - TITLE_H, theme.face);
        xp_frame(w->x, w->y, w->w, w->h, f, active);
        if (w->icon != ICON_NONE)
            icon_draw_small(w->icon, tx + 3, ty + (TITLE_H - 16) / 2);
    } else {
        gfx_fill(w->x, w->y, w->w, w->h, theme.face);
        ui_window_frame(w->x, w->y, w->w, w->h);
        wm_draw_caption(tx, ty, tw, w->icon, active);
    }
    int min_x, max_x, close_x;
    title_buttons(w, &min_x, &max_x, &close_x);
    int by = button_y(w);
    title_button(w, close_x, by, HT_CLOSE, true);
    if (max_x > -1000) {
        title_button(w, max_x, by, w->maximized ? HT_MAX + 100 : HT_MAX, !w->no_maximize);
        title_button(w, min_x, by, HT_MIN, !w->no_minimize);
    }
    if (theme.aero && !theme.ten) {
        int left = max_x > -1000 ? min_x : close_x;
        if (max_x > -1000) {
            gfx_fill_alpha(max_x, by, 1, BTN_H, 0x0A1828, 150);
            gfx_fill_alpha(close_x, by, 1, BTN_H, 0x0A1828, 150);
        }
        aero_button_rim(left, by, close_x + BTN_W - left);
    }
    int text_x = tx + (theme.ten ? (w->icon != ICON_NONE ? 30 : 10) : theme.aero ? 22 : theme.xp ? 23 : 20);
    int text_right = (min_x > -1000 ? min_x : close_x) - 4;
    caption_text(text_x, ty, text_right - text_x, w->title, active);

    if (w->nmenus) {
        int y = menubar_y(w), open_idx = -1;
        if (menu_bar_window(&open_idx) != w)
            open_idx = -1;
        gfx_set_view(tx, y, tw, MENU_H);
        if (theme.xp)
            gfx_fill(0, 0, tw, MENU_H, theme.face);
        for (int i = 0; i < w->nmenus; i++) {
            int iw, ix = menu_bar_title_x(w, i, &iw) - tx;
            bool open = i == open_idx;
            int off = open && !theme.xp ? 1 : 0;
            if (open && theme.xp)
                gfx_fill(ix, 0, iw, MENU_H, theme.highlight);
            else if (open)
                ui_bevel_thin(ix, 0, iw, MENU_H, false);
            gfx_text(ix + 7 + off, 1 + off, w->menus[i].title,
                     open && theme.xp ? theme.highlight_text : theme.menu_text, COL_NONE);
        }
        gfx_reset_view();
    }

    gfx_fill(w->cx, w->cy, w->cw, w->ch, w->bg == COL_FACE ? theme.face : w->bg);
    if (w->on_paint && w->cw > 0 && w->ch > 0) {
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
        w->on_paint(w);
        gfx_reset_view();
    }
}

/* a picture of a window as it would look on its own (taskbar thumbnails);
 * buf holds w->w x w->h pixels */
bool wm_render_window(window_t *w, uint32_t *buf)
{
    if (w->w <= 0 || w->h <= 0 || w->minimized)
        return false;
    int ox = w->x, oy = w->y;
    bool max = w->maximized;
    w->x = 0;
    w->y = 0;
    w->maximized = false;
    update_client(w);
    gfx_offscreen_begin(buf, w->w, w->h);
    gfx_fill(0, 0, w->w, w->h, 0x405870);
    draw_window(w);
    gfx_offscreen_end();
    w->x = ox;
    w->y = oy;
    w->maximized = max;
    update_client(w);
    return true;
}

static void draw_switcher(void)
{
    int n = sw.n, cell = 44, bw = MAX(n * cell + 24, 300), bh = 110;
    int x = (scr_w - bw) / 2, y = (scr_h - bh) / 2;
    gfx_reset_view();
    gfx_fill(x, y, bw, bh, theme.face);
    ui_window_frame(x, y, bw, bh);
    int ix = x + (bw - n * cell) / 2;
    for (int i = 0; i < n; i++) {
        if (i == sw.sel)
            gfx_rect(ix + i * cell + 2, y + 14, cell - 4, cell - 4, theme.dark), gfx_rect(ix + i * cell + 3, y + 15, cell - 6, cell - 6, theme.dark);
        icon_draw(sw.list[i]->icon, ix + i * cell + 6, y + 18);
    }
    ui_sunken(x + 12, y + 70, bw - 24, 26, theme.face);
    gfx_set_view(x + 16, y + 74, bw - 32, 18);
    window_t *s = sw.list[sw.sel];
    gfx_text_center(0, 1, bw - 32, s->title, theme.button_text, COL_NONE);
    gfx_reset_view();
}

static void draw_all(void)
{
    gfx_reset_view();
    if (setup_active()) {
        setup_draw();
        dlg_draw();
        return;
    }
    if (logon_active()) {
        logon_draw();
        dlg_draw();
        return;
    }
    for (int i = 0; i < nwins; i++)
        update_client(wins[i]);
    desktop_fill(0, 0, scr_w, wm_work_h());
    desktop_draw();
    if (wm_peeking()) {
        /* Peek: only the windows' outlines, as glass */
        for (int i = 0; i < nwins; i++)
            if (!wins[i]->minimized) {
                window_t *w = wins[i];
                gfx_glass_round(w->x, w->y, w->w, w->h, COL_WHITE, 40, 6, 6);
                gfx_round_outline_alpha(w->x, w->y, w->w, w->h, 6, COL_BLACK, 120);
                gfx_round_outline_alpha(w->x + 1, w->y + 1, w->w - 2, w->h - 2, 5, COL_WHITE, 150);
            }
    } else {
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < nwins; i++)
                if (!wins[i]->minimized && wins[i]->on_desktop == (pass == 0))
                    draw_window(wins[i]);
    }
    taskbar_draw();
    balloon_draw();
    if (sw.on)
        draw_switcher();
    menu_draw();
    dlg_draw();
    tooltip_draw();
    gfx_reset_view();
}

/* ---- system commands ----------------------------------------------------------------- */

void wm_system_command(window_t *w, int cmd)
{
    if (!w || !alive(w))
        return;
    switch (cmd) {
    case SC_RESTORE:  wm_restore(w); break;
    case SC_MINIMIZE: wm_minimize(w); break;
    case SC_MAXIMIZE: wm_maximize(w); break;
    case SC_CLOSE:    wm_close(w); break;
    case SC_MOVE:
        if (!w->maximized && !w->minimized) {
            wm_focus(w);                    /* follows the mouse until a click or Enter */
            drag = (typeof(drag)){ DRAG_PENDING, 0, w, ptr_x, ptr_y, w->x, w->y, w->w, w->h, w->x, w->y, w->w, w->h };
        }
        break;
    }
}

void wm_drag_window(window_t *w)
{
    drag = (typeof(drag)){ DRAG_PENDING, 0, w, ptr_x, ptr_y, w->x, w->y, w->w, w->h, w->x, w->y, w->w, w->h };
}

static void sys_menu_open(window_t *w)
{
    static menu_item_t items[8];
    static const menu_t m = { "", items, 8 };
    int i = 0;
    items[i++] = (menu_item_t){ "Restore", SC_RESTORE, NULL, ICON_NONE, (w->maximized || w->minimized) ? 0 : MI_DISABLED };
    items[i++] = (menu_item_t){ "Move", SC_MOVE, NULL, ICON_NONE, (w->maximized || w->minimized) ? MI_DISABLED : 0 };
    items[i++] = (menu_item_t){ "Size", SC_SIZE, NULL, ICON_NONE, MI_DISABLED };
    items[i++] = (menu_item_t){ "Minimize", SC_MINIMIZE, NULL, ICON_NONE, (w->minimized || w->no_minimize) ? MI_DISABLED : 0 };
    items[i++] = (menu_item_t){ "Maximize", SC_MAXIMIZE, NULL, ICON_NONE, (w->maximized || w->no_maximize) ? MI_DISABLED : 0 };
    items[i++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
    items[i++] = (menu_item_t){ "Close\tAlt+F4", SC_CLOSE, NULL, ICON_NONE, MI_DEFAULT };
    if (ptr_y >= wm_work_h()) {             /* from the taskbar */
        menu_popup(w, &m, ptr_x, wm_work_h(), POP_ABOVE);
    } else if (w->minimized) {
        int bx, by, bw, bh;
        taskbar_button_rect(w, &bx, &by, &bw, &bh);
        menu_popup(w, &m, bx, by, POP_ABOVE);
    } else {
        menu_popup(w, &m, w->x + frame_of(w), w->y + frame_of(w) + TITLE_H, POP_BELOW);
    }
}

void wm_popup_menu(window_t *w, const menu_t *m, int x, int y)
{
    menu_popup(w, m, x, y, POP_BELOW);
}

void wm_window_menu(window_t *w) { sys_menu_open(w); }

/* ---- input --------------------------------------------------------------------------- */

static void send_mouse(window_t *w, int ev)
{
    if (w && !w->dead && w->on_mouse)
        w->on_mouse(w, ev, ptr_x - w->cx, ptr_y - w->cy, ptr_buttons);
}

static void handle_press(int new_buttons)
{
    uint32_t now = timer_ms();
    bool right = (new_buttons & MOUSE_RIGHT) && !(new_buttons & MOUSE_LEFT);
    bool dbl = !right && now - last_click_time < dblclick_ms && ABS_DIFF(ptr_x, last_click_x) < 5 &&
               ABS_DIFF(ptr_y, last_click_y) < 5;
    if (!right) {
        last_click_time = dbl ? 0 : now;
        last_click_x = ptr_x;
        last_click_y = ptr_y;
    }
    last_double = dbl;
    tooltip_hide();

    if (drag.mode != DRAG_NONE)         /* keyboard "Move": a click drops the window */
        return;
    if (dlg_is_open()) {
        dlg_press(dbl);
        return;
    }
    if (setup_active()) {
        setup_press();
        return;
    }
    if (logon_active()) {
        logon_press();
        return;
    }
    if (balloon_press())
        return;
    if (menu_is_open() && menu_press())
        return;
    if (taskbar_hit(ptr_x, ptr_y)) {
        taskbar_press(right);
        return;
    }

    int ht = HT_NONE, edges = 0;
    window_t *w = window_at(ptr_x, ptr_y, &ht, &edges);
    if (!w) {
        if (focus) {
            focus = NULL;
            dirty = true;
        }
        desktop_press(right, dbl);
        return;
    }
    wm_focus(w);
    if (right && ht != HT_CLIENT) {
        if (ht == HT_TITLE || ht == HT_SYSBOX)
            sys_menu_open(w);
        return;
    }
    switch (ht) {
    case HT_SYSBOX:
        if (dbl)
            wm_close(w);
        else
            sys_menu_open(w);
        break;
    case HT_MIN:
    case HT_MAX:
    case HT_CLOSE:
        if ((ht == HT_MIN && w->no_minimize) || (ht == HT_MAX && w->no_maximize))
            break;
        held.w = w;
        held.ht = ht;
        held.inside = true;
        break;
    case HT_TITLE:
    case HT_BORDER:
        if (dbl && ht == HT_TITLE) {
            if (!w->no_maximize)
                wm_toggle_zoom(w);
        } else if (!w->maximized && (ht == HT_TITLE || w->resizable)) {
            drag = (typeof(drag)){ DRAG_PENDING, ht == HT_BORDER ? edges : 0, w, ptr_x, ptr_y,
                                   w->x, w->y, w->w, w->h, w->x, w->y, w->w, w->h };
        }
        break;
    case HT_MENU: {
        int t = menu_bar_hit(w, ptr_x, ptr_y);
        if (t >= 0)
            menu_bar_open(w, t);
        break;
    }
    case HT_CLIENT:
        capture = w;
        send_mouse(w, dbl ? EV_DBLCLICK : EV_DOWN);
        break;
    }
}

static void drag_update(void)
{
    window_t *w = drag.w;
    int dx = ptr_x - drag.sx, dy = ptr_y - drag.sy;
    if (drag.mode == DRAG_PENDING) {
        if (ABS_DIFF(ptr_x, drag.sx) < 3 && ABS_DIFF(ptr_y, drag.sy) < 3)
            return;
        drag.mode = DRAG_ACTIVE;
    }
    int minw = w->min_w + 2 * frame_of(w), minh = w->min_h + deco_top(w) + frame_of(w);
    if (!drag.edges) {
        drag.nx = CLAMP(drag.ox + dx, -drag.ow + 64, scr_w - 64);
        drag.ny = CLAMP(drag.oy + dy, 0, wm_work_h() - TITLE_H - 8);
        drag.nw = drag.ow;
        drag.nh = drag.oh;
        /* Aero Snap: to the top edge to fill the screen, to a side for half of it */
        drag.snap = 0;
        if (theme.aero && w->resizable && !w->no_maximize) {
            if (ptr_y <= 1) drag.snap = 1;
            else if (ptr_x <= 1) drag.snap = 2;
            else if (ptr_x >= scr_w - 2) drag.snap = 3;
        }
        if (drag.snap) {
            int hw = scr_w / 2;
            gfx_outline_show(drag.snap == 3 ? hw : 0, 0, drag.snap == 1 ? scr_w : hw, wm_work_h(), 6);
            return;
        }
    } else {
        int x1 = drag.ox, y1 = drag.oy, x2 = drag.ox + drag.ow, y2 = drag.oy + drag.oh;
        if (drag.edges & EDGE_L) x1 = MIN(drag.ox + dx, x2 - minw);
        if (drag.edges & EDGE_R) x2 = MAX(drag.ox + drag.ow + dx, x1 + minw);
        if (drag.edges & EDGE_T) y1 = MIN(drag.oy + dy, y2 - minh);
        if (drag.edges & EDGE_B) y2 = MAX(drag.oy + drag.oh + dy, y1 + minh);
        drag.nx = x1;
        drag.ny = MAX(y1, 0);
        drag.nw = x2 - x1;
        drag.nh = y2 - drag.ny;
    }
    gfx_outline_show(drag.nx, drag.ny, drag.nw, drag.nh, FRAME);
}

static void drag_finish(void)
{
    if (drag.mode == DRAG_ACTIVE && drag.w && alive(drag.w) && drag.snap) {
        gfx_outline_hide();
        window_t *w = drag.w;
        if (drag.snap == 1) {
            wm_maximize(w);
        } else {
            w->rx = drag.ox;                /* where it goes back to */
            w->ry = drag.oy;
            w->rw = drag.ow;
            w->rh = drag.oh;
            w->x = drag.snap == 3 ? scr_w / 2 : 0;
            w->y = 0;
            w->w = scr_w / 2;
            w->h = wm_work_h();
            update_client(w);
        }
        drag.snap = 0;
        dirty = true;
    } else if (drag.mode == DRAG_ACTIVE && drag.w && alive(drag.w)) {
        gfx_outline_hide();
        window_t *w = drag.w;
        w->x = drag.nx;
        w->y = drag.ny;
        w->w = drag.nw;
        w->h = drag.nh;
        update_client(w);
        dirty = true;
    }
    drag.mode = DRAG_NONE;
    drag.w = NULL;
}

static void handle_release(int new_buttons)
{
    if (drag.mode != DRAG_NONE) {
        drag_finish();
        return;
    }
    if (dlg_is_open()) {
        dlg_release();
        return;
    }
    if (setup_active()) {
        setup_release();
        return;
    }
    if (held.w) {
        window_t *w = held.w;
        int ht = held.ht;
        bool inside = held.inside;
        held.w = NULL;
        dirty = true;
        if (inside && alive(w)) {
            if (ht == HT_MIN) wm_minimize(w);
            else if (ht == HT_MAX) wm_toggle_zoom(w);
            else if (ht == HT_CLOSE) wm_close(w);
        }
        return;
    }
    if (menu_is_open()) {
        menu_release();
        return;
    }
    taskbar_release();
    desktop_release();
    if (capture) {
        window_t *w = capture;
        if (!new_buttons)
            capture = NULL;
        send_mouse(w, EV_UP);
        dirty = true;
    }
}

static void update_pointer_shape(void)
{
    int shape = CURSOR_ARROW;
    int e = drag.mode != DRAG_NONE ? drag.edges : 0;
    if (drag.mode == DRAG_NONE && !menu_is_open() && !dlg_is_open() && !capture) {
        int ht = HT_NONE;
        if (window_at(ptr_x, ptr_y, &ht, &e) && ht != HT_BORDER)
            e = 0;
    }
    if ((e & (EDGE_L | EDGE_T)) == (EDGE_L | EDGE_T) || (e & (EDGE_R | EDGE_B)) == (EDGE_R | EDGE_B))
        shape = CURSOR_SIZE_D1;
    else if ((e & (EDGE_R | EDGE_T)) == (EDGE_R | EDGE_T) || (e & (EDGE_L | EDGE_B)) == (EDGE_L | EDGE_B))
        shape = CURSOR_SIZE_D2;
    else if (e & (EDGE_L | EDGE_R))
        shape = CURSOR_SIZE_H;
    else if (e & (EDGE_T | EDGE_B))
        shape = CURSOR_SIZE_V;
    gfx_cursor_shape(shape);
}

static void handle_move(void)
{
    if (drag.mode != DRAG_NONE) {
        drag_update();
    } else if (dlg_is_open()) {
        dlg_move();
    } else if (held.w) {
        int e, ht = hit_test(held.w, ptr_x, ptr_y, &e);
        bool inside = ht == held.ht;
        if (inside != held.inside) {
            held.inside = inside;
            dirty = true;
        }
    } else if (menu_is_open()) {
        menu_move();
    } else if (capture) {
        send_mouse(capture, EV_MOVE);
    } else {
        desktop_move();
        int ht = HT_NONE;
        window_t *w = window_at(ptr_x, ptr_y, &ht, NULL);
        int hot_ht = w && (ht == HT_MIN || ht == HT_MAX || ht == HT_CLOSE) ? ht : HT_NONE;
        if (hot.w != (hot_ht ? w : NULL) || hot.ht != hot_ht) {
            hot.w = hot_ht ? w : NULL;
            hot.ht = hot_ht;
            dirty = true;
        }
        static window_t *hover;
        if (w && w->want_moves && ht == HT_CLIENT && !menu_is_open()) {
            send_mouse(w, EV_MOVE);
            hover = w;
        } else if (hover && alive(hover) && hover != w) {
            send_mouse(hover, EV_MOVE);         /* one last move: the mouse has left */
            hover = NULL;
        }
    }
    update_pointer_shape();
}

/* ---- Alt+Tab ------------------------------------------------------------------------- */

static void switcher_step(int dir)
{
    if (!sw.on) {
        sw.n = 0;
        for (int i = nwins - 1; i >= 0; i--)
            sw.list[sw.n++] = wins[i];
        if (sw.n < 2 && !(sw.n == 1 && sw.list[0]->minimized))
            return;
        sw.on = true;
        sw.sel = sw.n > 1 && sw.list[0] == focus ? 0 : -1;
    }
    sw.sel = (sw.sel + dir + sw.n) % sw.n;
    dirty = true;
}

static void switcher_finish(bool go)
{
    if (!sw.on)
        return;
    sw.on = false;
    window_t *w = sw.list[sw.sel];
    if (go && alive(w))
        wm_switch_to(w);
    dirty = true;
}

static void handle_key(int key, int mods)
{
    tooltip_hide();
    if (sw.on && key != KEY_TAB) {
        switcher_finish(key != KEY_ESC);
        if (key == KEY_ESC)
            return;
    }
    if (dlg_is_open()) {
        dlg_key(key, mods);
        return;
    }
    if (setup_active()) {
        setup_key(key, mods);
        return;
    }
    if (logon_active()) {
        logon_key(key, mods);
        return;
    }
    if (drag.mode != DRAG_NONE) {
        if (key == KEY_ESC || key == KEY_ENTER) {
            if (key == KEY_ESC) {
                drag.nx = drag.ox, drag.ny = drag.oy, drag.nw = drag.ow, drag.nh = drag.oh;
            }
            drag_finish();
        }
        return;
    }
    if (menu_is_open()) {
        menu_key(key);
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_TAB) {
        switcher_step((mods & MOD_SHIFT) ? -1 : 1);
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_F4) {
        if (focus)
            wm_close(focus);
        else
            wm_shutdown_dialog();
        dirty = true;
        return;
    }
    if (((mods & (MOD_CTRL | MOD_ALT)) == (MOD_CTRL | MOD_ALT) && key == KEY_DELETE) ||
        ((mods & (MOD_CTRL | MOD_SHIFT)) == (MOD_CTRL | MOD_SHIFT) && key == KEY_ESC)) {
        app_run("TASKMGR.EXE", NULL);
        return;
    }
    if (key == KEY_WIN || ((mods & MOD_CTRL) && key == KEY_ESC)) {
        start_menu_open();
        return;
    }
    if (!focus || focus->minimized) {
        desktop_key(key, mods);
        return;
    }
    if ((mods & MOD_ALT) && key == ' ') {
        sys_menu_open(focus);
        return;
    }
    if (focus->nmenus) {
        if (key == KEY_F10 && !(mods & MOD_SHIFT)) {
            menu_bar_open(focus, 0);
            return;
        }
        if ((mods & MOD_ALT) && isalpha(key)) {
            for (int i = 0; i < focus->nmenus; i++)
                if (tolower(focus->menus[i].title[0]) == tolower(key)) {
                    menu_bar_open(focus, i);
                    return;
                }
        }
    }
    if (focus->on_key)
        focus->on_key(focus, key, mods);
    dirty = true;
}

static int accel(int d)
{
    int a = d < 0 ? -d : d;
    return a > 8 ? d * 2 : d;
}

/* ---- main loop ------------------------------------------------------------------------- */

void wm_init(void)
{
    ptr_x = scr_w / 2;
    ptr_y = scr_h / 2;
    last_input = timer_ms();
}

static void input_seen(void)
{
    last_input = timer_ms();
    if (saver_active()) {
        saver_end();
        dirty = true;
    }
}

void wm_start_saver(int index)
{
    saver_begin(index);
}

void wm_run(void)
{
    uint32_t last_tick = timer_ms(), last_frame = 0;
    for (;;) {
        input_poll();
        key_event_t k;
        while (kbd_get(&k)) {
            bool was_saver = saver_active();
            input_seen();
            if (!was_saver)
                handle_key(k.key, k.mods);
        }
        if (sw.on && !(input_mods() & MOD_ALT))
            switcher_finish(true);

        mouse_packet_t p;
        while (mouse_get(&p)) {
            int nx, ny;
            if (p.absolute) {
                nx = (int)(((int64_t)p.x * (scr_w - 1) + 32767) / 65535);
                ny = (int)(((int64_t)p.y * (scr_h - 1) + 32767) / 65535);
            } else {
                nx = CLAMP(ptr_x + accel(p.dx), 0, scr_w - 1);
                ny = CLAMP(ptr_y + accel(p.dy), 0, scr_h - 1);
            }
            int buttons = p.buttons;
            if (mouse_swap_buttons)
                buttons = (buttons & ~3) | ((buttons & 1) << 1) | ((buttons & 2) >> 1);
            bool was_saver = saver_active();
            if (nx != ptr_x || ny != ptr_y || buttons != ptr_buttons)
                input_seen();
            if (was_saver) {                /* waking the screen does nothing else */
                ptr_x = nx;
                ptr_y = ny;
                ptr_buttons = buttons;
                continue;
            }
            if (nx != ptr_x || ny != ptr_y) {
                ptr_x = nx;
                ptr_y = ny;
                handle_move();
            }
            if (buttons != ptr_buttons) {
                int old = ptr_buttons;
                ptr_buttons = buttons;
                if (buttons & ~old)
                    handle_press(buttons & ~old);
                if (old & ~buttons)
                    handle_release(buttons);
            }
        }

        net_poll();
        sound_poll();

        uint32_t now = timer_ms();
        if (now - last_tick >= 100) {
            last_tick = now;
            for (int i = 0; i < nwins; i++)
                if (wins[i]->on_tick && !wins[i]->dead)
                    wins[i]->on_tick(wins[i]);
            taskbar_tick();
            logon_tick();
            setup_tick();
            if (!logon_active() && !setup_active())
                taskbar_hover(now);
            if (!saver_active() && saver_index > 0 && now - last_input > (uint32_t)saver_minutes * 60000 &&
                !logon_active() && !setup_active() &&
                !menu_is_open() && drag.mode == DRAG_NONE)
                saver_begin(saver_index);
        }

        proc_schedule();
        bury_dead();
        if (focus && !alive(focus))
            focus = NULL;

        if (saver_active()) {
            if (now - last_frame >= 40) {
                last_frame = now;
                saver_frame();
            }
        } else if (dirty) {
            dirty = false;
            draw_all();
            gfx_present();
        }
        if (!saver_active())
            gfx_cursor_move(ptr_x, ptr_y);

        cli();
        if (!kbd_pending() && !mouse_pending() && !proc_busy()) {
            uint32_t t0 = timer_ms();
            cpu_idle();                         /* other processors may use the kernel meanwhile */
            idle_ms += timer_ms() - t0;
        } else {
            sti();
            kernel_yield();
        }
    }
}

/* ---- ending the session ------------------------------------------------------------------ */

static void farewell(const char *line1, const char *line2, uint32_t color)
{
    gfx_reset_view();
    for (int y = 0; y < scr_h; y++)
        gfx_hline(0, y, scr_w, color_mix(0x000000, 0x102040, y * 256 / scr_h));
    logo_draw(scr_w / 2 - 32, scr_h / 2 - 110, 64);
    int w1 = gfx_text_big_width(line1, true, 2);
    gfx_text_big((scr_w - w1) / 2, scr_h / 2 - 20, line1, true, 2, color);
    if (line2)
        gfx_text_center(0, scr_h / 2 + 24, scr_w, line2, COL_SILVER, COL_NONE);
    gfx_present();
}

void wm_end_session(bool restart)
{
    fs_sync();
    gfx_cursor_move(-100, -100);
    farewell(restart ? "RibOS is restarting..." : "RibOS is shutting down...", "Please wait.", COL_WHITE);
    timer_sleep(800);
    if (restart)
        power_reboot();
    power_off();
    timer_sleep(300);
    farewell("It's now safe to turn off your computer.", NULL, 0xFFA040);
    for (;;) {
        cli();
        hlt();
    }
}
