/* RibOS 1.0 - the window manager.
 *
 * Like the very first graphical DOS shells, windows are *tiled*: they never
 * overlap but share the screen in columns. Minimized windows become icons in
 * the icon area along the bottom edge. Only menus and dialog boxes are drawn
 * on top of other windows. */
#include "gui.h"
#include "apps.h"
#include "net.h"
#include "fs.h"

#define MAX_WINDOWS 16
#define BTN_W 18
#define BTN_H 16
#define ITEM_H 18
#define SEP_H 7
#define ICON_SLOT 84

static window_t *wins[MAX_WINDOWS];
static int nwins;
static window_t *graveyard[MAX_WINDOWS * 2];
static int ndead;
static window_t *focus, *zoomed, *capture;
static window_t *shown[MAX_WINDOWS];
static int nshown;
static bool dirty = true;

static int mx, my, mbuttons;
static uint32_t last_click_time;
static int last_click_x, last_click_y;

static window_t *menu_win;
static int menu_idx = -1, menu_hover = -1;

enum { DLG_MESSAGE, DLG_CONFIRM, DLG_PROMPT };
static struct {
    bool open;
    int kind;
    char title[48];
    char text[600];
    char label[64];
    char input[64];
    void (*confirm_cb)(void *ctx, bool ok);
    void (*prompt_cb)(void *ctx, bool ok, const char *text);
    void *ctx;
    int x, y, w, h;
    int nlines;
    int line_start[24], line_len[24];
    bool pressed_ok, pressed_cancel;
} dlg;

void wm_invalidate(void) { dirty = true; }
window_t *wm_focused(void) { return focus; }
int wm_count(void) { return nwins; }
window_t *wm_get(int i) { return (i >= 0 && i < nwins) ? wins[i] : NULL; }
bool wm_dialog_open(void) { return dlg.open; }

static bool alive(window_t *w)
{
    for (int i = 0; i < nwins; i++)
        if (wins[i] == w)
            return true;
    return false;
}

/* ---- layout ------------------------------------------------------------------ */

static void set_rect(window_t *w, int x, int y, int ww, int hh)
{
    w->x = x;
    w->y = y;
    w->w = ww;
    w->h = hh;
    w->cx = x + 1;
    w->cy = y + 1 + TITLE_H + 1 + (w->nmenus ? MENU_H + 1 : 0);
    w->cw = ww - 2;
    w->ch = y + hh - 1 - w->cy;
}

static void layout(void)
{
    int area_h = scr_h - ICON_AREA_H;
    nshown = 0;
    if (zoomed && (!alive(zoomed) || zoomed->minimized))
        zoomed = NULL;
    if (zoomed)
        shown[nshown++] = zoomed;
    else
        for (int i = 0; i < nwins; i++)
            if (!wins[i]->minimized)
                shown[nshown++] = wins[i];
    if (!nshown)
        return;
    int cols = nshown == 1 ? 1 : 2, idx = 0;
    for (int col = 0; col < cols; col++) {
        int count = cols == 1 ? 1 : (col == 0 ? nshown / 2 : nshown - nshown / 2);
        int x = col == 0 ? 0 : scr_w / 2;
        int w = cols == 1 ? scr_w : (col == 0 ? scr_w / 2 : scr_w - scr_w / 2);
        for (int k = 0; k < count; k++) {
            int y = area_h * k / count, y2 = area_h * (k + 1) / count;
            set_rect(shown[idx++], x, y, w, y2 - y);
        }
    }
}

/* ---- window list management ------------------------------------------------------ */

window_t *wm_create(const char *title, int icon)
{
    if (nwins >= MAX_WINDOWS) {
        wm_message("Too many windows", "Close a window before opening another one.");
        return NULL;
    }
    window_t *w = kzalloc(sizeof *w);
    if (!w)
        return NULL;
    strlcpy(w->title, title, sizeof w->title);
    w->icon = icon;
    w->bg = COL_WHITE;
    wins[nwins++] = w;
    focus = w;
    zoomed = NULL;
    dirty = true;
    layout();
    return w;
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
    if (zoomed == w) zoomed = NULL;
    if (menu_win == w) menu_win = NULL, menu_idx = -1;
    if (focus == w) {
        focus = NULL;
        for (int j = nwins - 1; j >= 0 && !focus; j--)
            if (!wins[j]->minimized)
                focus = wins[j];
        if (!focus && nwins)
            focus = wins[nwins - 1];
    }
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
    if (focus != w)
        dirty = true;
    focus = w;
}

void wm_minimize(window_t *w)
{
    w->minimized = true;
    if (zoomed == w)
        zoomed = NULL;
    if (capture == w)
        capture = NULL;
    for (int j = nwins - 1; j >= 0; j--)
        if (!wins[j]->minimized) {
            focus = wins[j];
            break;
        }
    dirty = true;
}

void wm_restore(window_t *w)
{
    w->minimized = false;
    focus = w;
    if (zoomed && zoomed != w)
        zoomed = NULL;
    dirty = true;
}

void wm_toggle_zoom(window_t *w)
{
    zoomed = (zoomed == w) ? NULL : w;
    w->minimized = false;
    focus = w;
    dirty = true;
}

void wm_set_title(window_t *w, const char *title)
{
    strlcpy(w->title, title, sizeof w->title);
    dirty = true;
}

/* ---- geometry helpers ---------------------------------------------------------------- */

static window_t *window_at(int x, int y)
{
    for (int i = 0; i < nshown; i++) {
        window_t *w = shown[i];
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h)
            return w;
    }
    return NULL;
}

static int title_button_x(window_t *w, int n)   /* 0 = minimize, 1 = zoom, 2 = close */
{
    return w->x + w->w - 1 - 3 - (3 - n) * (BTN_W + 3) + 3;
}

static int title_button_at(window_t *w, int x, int y)
{
    int by = w->y + 3;
    if (y < by || y >= by + BTN_H)
        return -1;
    for (int n = 0; n < 3; n++) {
        int bx = title_button_x(w, n);
        if (x >= bx && x < bx + BTN_W)
            return n;
    }
    return -1;
}

static int menu_title_x(window_t *w, int i)
{
    int x = w->x + 1 + 6;
    for (int k = 0; k < i; k++)
        x += gfx_text_width(w->menus[k].title) + 16;
    return x;
}

static int menubar_y(window_t *w) { return w->y + 1 + TITLE_H + 1; }

static int menubar_hit(window_t *w, int x, int y)
{
    if (!w->nmenus || y < menubar_y(w) || y >= menubar_y(w) + MENU_H)
        return -1;
    for (int i = 0; i < w->nmenus; i++) {
        int tx = menu_title_x(w, i) - 6, tw = gfx_text_width(w->menus[i].title) + 12;
        if (x >= tx && x < tx + tw)
            return i;
    }
    return -1;
}

static void dropdown_rect(int *x, int *y, int *w, int *h)
{
    const menu_t *m = &menu_win->menus[menu_idx];
    int width = 0, height = 4;
    for (int i = 0; i < m->count; i++) {
        width = MAX(width, gfx_text_width(m->items[i].label));
        height += strcmp(m->items[i].label, "-") ? ITEM_H : SEP_H;
    }
    *w = MAX(width + 32, 140);
    *h = height;
    *x = menu_title_x(menu_win, menu_idx) - 6;
    *y = menubar_y(menu_win) + MENU_H;
    if (*x + *w > scr_w - 2)
        *x = scr_w - 2 - *w;
}

static int dropdown_item_at(int px, int py)
{
    int x, y, w, h;
    dropdown_rect(&x, &y, &w, &h);
    if (px < x || px >= x + w || py < y || py >= y + h)
        return -2;      /* outside */
    const menu_t *m = &menu_win->menus[menu_idx];
    int iy = y + 2;
    for (int i = 0; i < m->count; i++) {
        bool sep = !strcmp(m->items[i].label, "-");
        int ih = sep ? SEP_H : ITEM_H;
        if (py >= iy && py < iy + ih)
            return sep ? -1 : i;
        iy += ih;
    }
    return -1;
}

static window_t *icon_at(int x, int y)
{
    if (y < scr_h - ICON_AREA_H)
        return NULL;
    int slot = 0;
    for (int i = 0; i < nwins; i++) {
        if (!wins[i]->minimized)
            continue;
        int sx = 8 + slot * ICON_SLOT;
        if (x >= sx && x < sx + ICON_SLOT)
            return wins[i];
        slot++;
    }
    return NULL;
}

/* ---- drawing ---------------------------------------------------------------------------- */

static void draw_button_glyph(int bx, int by, int n, bool zoomed_now)
{
    int cx = bx + BTN_W / 2, cy = by + BTN_H / 2;
    if (n == 0) {                       /* down triangle */
        for (int i = 0; i < 4; i++)
            gfx_hline(cx - 4 + i, cy - 2 + i, 9 - 2 * i, COL_BLACK);
    } else if (n == 1) {                /* up triangle, or a diamond when zoomed */
        if (zoomed_now) {
            for (int i = 0; i < 4; i++) {
                gfx_hline(cx - i, cy - 5 + i, 2 * i + 1, COL_BLACK);
                gfx_hline(cx - i, cy + 3 - i, 2 * i + 1, COL_BLACK);
            }
        } else {
            for (int i = 0; i < 4; i++)
                gfx_hline(cx - i, cy - 2 + i, 2 * i + 1, COL_BLACK);
            gfx_hline(cx - 4, cy + 2, 9, COL_BLACK);
        }
    } else {                            /* close cross */
        for (int d = -3; d <= 3; d++) {
            gfx_fill(cx + d - 1, cy + d, 2, 1, COL_BLACK);
            gfx_fill(cx - d - 1, cy + d, 2, 1, COL_BLACK);
        }
    }
}

static void draw_window(window_t *w)
{
    bool active = (w == focus);
    gfx_reset_view();
    gfx_rect(w->x, w->y, w->w, w->h, COL_BLACK);
    int tx = w->x + 1, ty = w->y + 1, tw = w->w - 2;
    uint32_t tbg = active ? COL_BLUE : COL_WHITE, tfg = active ? COL_WHITE : COL_BLACK;
    gfx_fill(tx, ty, tw, TITLE_H, tbg);

    for (int n = 0; n < 3; n++) {
        int bx = title_button_x(w, n), by = w->y + 3;
        gfx_round_rect(bx, by, BTN_W, BTN_H, COL_BLACK, COL_WHITE);
        draw_button_glyph(bx, by, n, zoomed == w);
    }
    int title_right = title_button_x(w, 0) - 4;
    gfx_set_view(tx, ty, title_right - tx, TITLE_H);
    int text_w = MIN(gfx_text_width(w->title), title_right - tx - 8);
    int text_x = MAX((tw - text_w) / 2, 4);
    if (text_x + text_w > title_right - tx - 4)
        text_x = 4;
    gfx_text(text_x, 2, w->title, tfg, COL_NONE);
    gfx_reset_view();
    gfx_hline(tx, ty + TITLE_H, tw, COL_BLACK);

    if (w->nmenus) {
        int y = menubar_y(w);
        gfx_set_view(tx, y, tw, MENU_H);
        gfx_fill(0, 0, tw, MENU_H, COL_WHITE);
        for (int i = 0; i < w->nmenus; i++) {
            int mxp = menu_title_x(w, i) - tx;
            bool open = (menu_win == w && menu_idx == i);
            if (open)
                gfx_fill(mxp - 6, 0, gfx_text_width(w->menus[i].title) + 12, MENU_H, COL_BLACK);
            gfx_text(mxp, 2, w->menus[i].title, open ? COL_WHITE : COL_BLACK, COL_NONE);
        }
        gfx_reset_view();
        gfx_hline(tx, y + MENU_H, tw, COL_BLACK);
    }

    gfx_fill(w->cx, w->cy, w->cw, w->ch, w->bg);
    if (w->on_paint && w->cw > 0 && w->ch > 0) {
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
        w->on_paint(w);
        gfx_reset_view();
    }
}

static void draw_icon_area(void)
{
    int y0 = scr_h - ICON_AREA_H;
    gfx_reset_view();
    gfx_dither(0, y0, scr_w, ICON_AREA_H, COL_CYAN, COL_LIGHTCYAN);
    gfx_hline(0, y0, scr_w, COL_BLACK);
    int slot = 0;
    for (int i = 0; i < nwins; i++) {
        window_t *w = wins[i];
        if (!w->minimized)
            continue;
        int sx = 8 + slot * ICON_SLOT;
        slot++;
        if (w->on_icon_paint)
            w->on_icon_paint(w, sx + (ICON_SLOT - 32) / 2, y0 + 8);
        else
            icon_draw(w->icon, sx + (ICON_SLOT - 32) / 2, y0 + 8);
        char label[11];
        strlcpy(label, w->title, sizeof label);
        int lw = gfx_text_width(label);
        int lx = sx + (ICON_SLOT - lw) / 2;
        if (w == focus) {
            gfx_fill(lx - 2, y0 + 44, lw + 4, FONT_H + 2, COL_BLACK);
            gfx_text(lx, y0 + 45, label, COL_WHITE, COL_NONE);
        } else {
            gfx_fill(lx - 2, y0 + 44, lw + 4, FONT_H + 2, COL_WHITE);
            gfx_text(lx, y0 + 45, label, COL_BLACK, COL_NONE);
        }
    }

    /* status corner: network and time */
    rtc_time_t t;
    rtc_read(&t);
    char buf[40];
    ksnprintf(buf, sizeof buf, "%02d:%02d", t.hour, t.min);
    int bw = gfx_text_width(buf) + 12;
    int bx = scr_w - bw - 8, by = y0 + ICON_AREA_H - 28;
    gfx_round_rect(bx, by, bw, 22, COL_BLACK, COL_WHITE);
    gfx_text(bx + 6, by + 3, buf, COL_BLACK, COL_NONE);
    if (net_if) {
        if (net_if->ip) {
            char ip[16];
            ip_to_str(net_if->ip, ip);
            ksnprintf(buf, sizeof buf, "Net %s", ip);
        } else {
            strlcpy(buf, "Net: connecting", sizeof buf);
        }
        int nw = gfx_text_width(buf) + 12;
        gfx_round_rect(bx - nw - 6, by, nw, 22, COL_BLACK, COL_WHITE);
        gfx_text(bx - nw, by + 3, buf, COL_BLACK, COL_NONE);
    }
}

static void draw_dropdown(void)
{
    int x, y, w, h;
    dropdown_rect(&x, &y, &w, &h);
    gfx_reset_view();
    gfx_fill(x + 3, y + 3, w, h, COL_BLACK);          /* shadow */
    gfx_fill(x, y, w, h, COL_WHITE);
    gfx_rect(x, y, w, h, COL_BLACK);
    const menu_t *m = &menu_win->menus[menu_idx];
    int iy = y + 2;
    for (int i = 0; i < m->count; i++) {
        if (!strcmp(m->items[i].label, "-")) {
            gfx_hline(x + 1, iy + SEP_H / 2, w - 2, COL_BLACK);
            iy += SEP_H;
            continue;
        }
        bool hot = (i == menu_hover);
        if (hot)
            gfx_fill(x + 2, iy, w - 4, ITEM_H, COL_BLACK);
        gfx_text(x + 14, iy + 1, m->items[i].label, hot ? COL_WHITE : COL_BLACK, COL_NONE);
        iy += ITEM_H;
    }
}

static void dlg_buttons(int *okx, int *cx, int *by)
{
    *by = dlg.y + dlg.h - 38;
    if (dlg.kind == DLG_MESSAGE) {
        *okx = dlg.x + (dlg.w - 84) / 2;
        *cx = -1000;
    } else {
        *okx = dlg.x + dlg.w / 2 - 84 - 8;
        *cx = dlg.x + dlg.w / 2 + 8;
    }
}

static void draw_dialog(void)
{
    gfx_reset_view();
    gfx_fill(dlg.x + 6, dlg.y + 6, dlg.w, dlg.h, COL_BLACK);
    gfx_fill(dlg.x, dlg.y, dlg.w, dlg.h, COL_WHITE);
    gfx_rect(dlg.x, dlg.y, dlg.w, dlg.h, COL_BLACK);
    gfx_rect(dlg.x + 1, dlg.y + 1, dlg.w - 2, dlg.h - 2, COL_BLACK);
    gfx_rect(dlg.x + 5, dlg.y + 5, dlg.w - 10, dlg.h - 10, COL_BLACK);
    gfx_fill(dlg.x + 6, dlg.y + 6, dlg.w - 12, 22, COL_BLUE);
    gfx_text_center(dlg.x, dlg.y + 9, dlg.w, dlg.title, COL_WHITE, COL_NONE);
    int ty = dlg.y + 40;
    for (int i = 0; i < dlg.nlines; i++) {
        gfx_text_n(dlg.x + 24, ty, dlg.text + dlg.line_start[i], dlg.line_len[i], COL_BLACK, COL_NONE);
        ty += FONT_H + 2;
    }
    if (dlg.kind == DLG_PROMPT) {
        ty += 4;
        if (dlg.label[0]) {
            gfx_text(dlg.x + 24, ty, dlg.label, COL_BLACK, COL_NONE);
            ty += FONT_H + 4;
        }
        int bw = dlg.w - 48;
        gfx_fill(dlg.x + 24, ty, bw, 22, COL_WHITE);
        gfx_rect(dlg.x + 24, ty, bw, 22, COL_BLACK);
        int maxc = (bw - 12) / FONT_W - 1;
        int len = strlen(dlg.input), start = len > maxc ? len - maxc : 0;
        int w = gfx_text(dlg.x + 30, ty + 3, dlg.input + start, COL_BLACK, COL_NONE);
        gfx_vline(dlg.x + 30 + w + 1, ty + 3, FONT_H, COL_BLACK);
    }
    int okx, cx, by;
    dlg_buttons(&okx, &cx, &by);
    ui_button(okx, by, 84, 26, "OK", dlg.pressed_ok, true);
    if (dlg.kind != DLG_MESSAGE)
        ui_button(cx, by, 84, 26, "Cancel", dlg.pressed_cancel, false);
}

static void draw_all(void)
{
    layout();
    gfx_reset_view();
    if (!nshown)
        gfx_dither(0, 0, scr_w, scr_h - ICON_AREA_H, COL_CYAN, COL_LIGHTCYAN);
    for (int i = 0; i < nshown; i++)
        draw_window(shown[i]);
    draw_icon_area();
    if (menu_win)
        draw_dropdown();
    if (dlg.open)
        draw_dialog();
    gfx_reset_view();
}

/* ---- dialogs ------------------------------------------------------------------------------- */

static void dlg_open(int kind, const char *title, const char *text)
{
    memset(&dlg, 0, sizeof dlg);
    dlg.kind = kind;
    strlcpy(dlg.title, title, sizeof dlg.title);
    strlcpy(dlg.text, text, sizeof dlg.text);
    dlg.w = MIN(440, scr_w - 40);
    int maxc = (dlg.w - 48) / FONT_W;
    /* word wrap */
    int pos = 0, len = strlen(dlg.text);
    while (pos < len && dlg.nlines < 24) {
        int end = pos, last_space = -1;
        while (end < len && dlg.text[end] != '\n' && end - pos < maxc) {
            if (dlg.text[end] == ' ')
                last_space = end;
            end++;
        }
        if (end < len && dlg.text[end] != '\n' && last_space > pos)
            end = last_space;
        dlg.line_start[dlg.nlines] = pos;
        dlg.line_len[dlg.nlines] = end - pos;
        dlg.nlines++;
        pos = end;
        if (pos < len && (dlg.text[pos] == '\n' || dlg.text[pos] == ' '))
            pos++;
    }
    dlg.h = 40 + dlg.nlines * (FONT_H + 2) + 56;
    if (kind == DLG_PROMPT)
        dlg.h += 34;
    dlg.x = (scr_w - dlg.w) / 2;
    dlg.y = (scr_h - ICON_AREA_H - dlg.h) / 2;
    dlg.open = true;
    menu_win = NULL;
    capture = NULL;
    dirty = true;
}

void wm_message(const char *title, const char *text) { dlg_open(DLG_MESSAGE, title, text); }

void wm_confirm(const char *title, const char *text, void (*cb)(void *ctx, bool ok), void *ctx)
{
    dlg_open(DLG_CONFIRM, title, text);
    dlg.confirm_cb = cb;
    dlg.ctx = ctx;
}

void wm_prompt(const char *title, const char *label, const char *initial,
               void (*cb)(void *ctx, bool ok, const char *text), void *ctx)
{
    dlg_open(DLG_PROMPT, title, "");
    strlcpy(dlg.label, label, sizeof dlg.label);
    strlcpy(dlg.input, initial ? initial : "", sizeof dlg.input);
    dlg.prompt_cb = cb;
    dlg.ctx = ctx;
    dlg.h += 6;
}

static void dlg_finish(bool ok)
{
    int kind = dlg.kind;
    void (*ccb)(void *, bool) = dlg.confirm_cb;
    void (*pcb)(void *, bool, const char *) = dlg.prompt_cb;
    void *ctx = dlg.ctx;
    char input[64];
    strlcpy(input, dlg.input, sizeof input);
    dlg.open = false;
    dirty = true;
    if (kind == DLG_CONFIRM && ccb)
        ccb(ctx, ok);
    else if (kind == DLG_PROMPT && pcb)
        pcb(ctx, ok, input);
}

static void dlg_key(int key)
{
    if (key == KEY_ENTER) {
        dlg_finish(true);
    } else if (key == KEY_ESC) {
        dlg_finish(false);
    } else if (dlg.kind == DLG_PROMPT) {
        int len = strlen(dlg.input);
        if (key == KEY_BACKSPACE && len)
            dlg.input[len - 1] = 0;
        else if (key >= 32 && key < 127 && len < (int)sizeof dlg.input - 1) {
            dlg.input[len] = key;
            dlg.input[len + 1] = 0;
        }
    }
    dirty = true;
}

static void dlg_mouse(bool down)
{
    int okx, cx, by;
    dlg_buttons(&okx, &cx, &by);
    bool on_ok = ui_hit(mx, my, okx, by, 84, 26);
    bool on_cancel = dlg.kind != DLG_MESSAGE && ui_hit(mx, my, cx, by, 84, 26);
    if (down) {
        dlg.pressed_ok = on_ok;
        dlg.pressed_cancel = on_cancel;
    } else {
        bool ok = dlg.pressed_ok && on_ok, cancel = dlg.pressed_cancel && on_cancel;
        dlg.pressed_ok = dlg.pressed_cancel = false;
        if (ok)
            dlg_finish(true);
        else if (cancel)
            dlg_finish(false);
    }
    dirty = true;
}

/* ---- menus ------------------------------------------------------------------------------------ */

static void menu_open(window_t *w, int idx)
{
    menu_win = w;
    menu_idx = idx;
    menu_hover = -1;
    dirty = true;
}

static void menu_close(void)
{
    menu_win = NULL;
    menu_idx = -1;
    dirty = true;
}

static void menu_choose(int item)
{
    window_t *w = menu_win;
    int cmd = w->menus[menu_idx].items[item].cmd;
    menu_close();
    if (w->on_command)
        w->on_command(w, cmd);
}

static void menu_key(int key)
{
    const menu_t *m = &menu_win->menus[menu_idx];
    switch (key) {
    case KEY_ESC:
        menu_close();
        break;
    case KEY_LEFT:
        menu_open(menu_win, (menu_idx + menu_win->nmenus - 1) % menu_win->nmenus);
        break;
    case KEY_RIGHT:
        menu_open(menu_win, (menu_idx + 1) % menu_win->nmenus);
        break;
    case KEY_UP:
    case KEY_DOWN: {
        int dir = key == KEY_UP ? -1 : 1, i = menu_hover;
        for (int n = 0; n < m->count; n++) {
            i = (i + dir + m->count) % m->count;
            if (i < 0) i = m->count - 1;
            if (strcmp(m->items[i].label, "-"))
                break;
        }
        menu_hover = i;
        break;
    }
    case KEY_ENTER:
        if (menu_hover >= 0)
            menu_choose(menu_hover);
        break;
    }
    dirty = true;
}

/* ---- input ------------------------------------------------------------------------------------ */

static void send_mouse(window_t *w, int ev)
{
    if (w && !w->dead && w->on_mouse)
        w->on_mouse(w, ev, mx - w->cx, my - w->cy, mbuttons);
}

static void handle_press(void)
{
    if (dlg.open) {
        dlg_mouse(true);
        return;
    }
    if (menu_win) {
        int item = dropdown_item_at(mx, my);
        if (item >= 0) {
            menu_choose(item);
            return;
        }
        if (item == -1)
            return;     /* separator: keep the menu open */
        int t = menubar_hit(menu_win, mx, my);
        if (t >= 0 && t != menu_idx)
            menu_open(menu_win, t);
        else
            menu_close();
        return;
    }

    uint32_t now = timer_ms();
    bool dbl = now - last_click_time < 450 && ABS_DIFF(mx, last_click_x) < 5 && ABS_DIFF(my, last_click_y) < 5;
    last_click_time = dbl ? 0 : now;
    last_click_x = mx;
    last_click_y = my;

    if (my >= scr_h - ICON_AREA_H) {
        window_t *w = icon_at(mx, my);
        if (w) {
            wm_focus(w);
            if (dbl)
                wm_restore(w);
        }
        dirty = true;
        return;
    }
    window_t *w = window_at(mx, my);
    if (!w)
        return;
    wm_focus(w);
    dirty = true;
    int b = title_button_at(w, mx, my);
    if (b == 0) {
        wm_minimize(w);
    } else if (b == 1) {
        wm_toggle_zoom(w);
    } else if (b == 2) {
        wm_close(w);
    } else if (my < w->y + 1 + TITLE_H) {
        if (dbl)
            wm_toggle_zoom(w);
    } else if (menubar_hit(w, mx, my) >= 0) {
        menu_open(w, menubar_hit(w, mx, my));
    } else if (mx >= w->cx && mx < w->cx + w->cw && my >= w->cy && my < w->cy + w->ch) {
        capture = w;
        send_mouse(w, dbl ? EV_DBLCLICK : EV_DOWN);
    }
}

static void handle_release(int new_buttons)
{
    if (dlg.open) {
        dlg_mouse(false);
        return;
    }
    if (capture) {
        window_t *w = capture;
        if (!new_buttons)
            capture = NULL;
        send_mouse(w, EV_UP);
        dirty = true;
    }
}

static void handle_move(void)
{
    if (menu_win) {
        int item = dropdown_item_at(mx, my);
        int hover = item >= 0 ? item : -1;
        if (hover != menu_hover) {
            menu_hover = hover;
            dirty = true;
        }
        int t = menubar_hit(menu_win, mx, my);
        if (t >= 0 && t != menu_idx)
            menu_open(menu_win, t);
        return;
    }
    if (capture)
        send_mouse(capture, EV_MOVE);
}

static void cycle_focus(void)
{
    if (!nwins)
        return;
    int i = 0;
    while (i < nwins && wins[i] != focus)
        i++;
    window_t *next = wins[(i + 1) % nwins];
    if (zoomed && !next->minimized)
        zoomed = next;
    focus = next;
    dirty = true;
}

static void handle_key(int key, int mods)
{
    if (dlg.open) {
        dlg_key(key);
        return;
    }
    if (menu_win) {
        menu_key(key);
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_TAB) {
        cycle_focus();
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_F4) {
        if (focus)
            wm_close(focus);
        dirty = true;
        return;
    }
    if ((mods & MOD_CTRL) && key == KEY_ESC) {
        app_run("EXECUTIVE.EXE", NULL);
        return;
    }
    if (focus && !focus->minimized && focus->nmenus) {
        if (key == KEY_F10) {
            menu_open(focus, 0);
            menu_hover = 0;
            return;
        }
        if ((mods & MOD_ALT) && isalpha(key)) {
            for (int i = 0; i < focus->nmenus; i++)
                if (tolower(focus->menus[i].title[0]) == tolower(key)) {
                    menu_open(focus, i);
                    menu_hover = 0;
                    return;
                }
        }
    }
    if (!focus)
        return;
    if (focus->minimized) {
        if (key == KEY_ENTER)
            wm_restore(focus);
        return;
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

/* ---- main loop ------------------------------------------------------------------------------------ */

void wm_init(void)
{
    mx = scr_w / 2;
    my = scr_h / 2;
}

void wm_run(void)
{
    uint32_t last_tick = timer_ms();
    int last_minute = -1;
    for (;;) {
        input_poll();
        key_event_t k;
        while (kbd_get(&k))
            handle_key(k.key, k.mods);

        mouse_packet_t p;
        while (mouse_get(&p)) {
            int nx, ny;
            if (p.absolute) {
                nx = (int)((int64_t)p.x * (scr_w - 1) / 65535);
                ny = (int)((int64_t)p.y * (scr_h - 1) / 65535);
            } else {
                nx = CLAMP(mx + accel(p.dx), 0, scr_w - 1);
                ny = CLAMP(my + accel(p.dy), 0, scr_h - 1);
            }
            if (nx != mx || ny != my) {
                mx = nx;
                my = ny;
                handle_move();
            }
            if (p.buttons != mbuttons) {
                int old = mbuttons;
                mbuttons = p.buttons;
                if (p.buttons & ~old)
                    handle_press();
                if (old & ~p.buttons)
                    handle_release(p.buttons);
            }
        }

        net_poll();

        uint32_t now = timer_ms();
        if (now - last_tick >= 100) {
            last_tick = now;
            for (int i = 0; i < nwins; i++)
                if (wins[i]->on_tick && !wins[i]->dead)
                    wins[i]->on_tick(wins[i]);
            rtc_time_t t;
            rtc_read(&t);
            if (t.min != last_minute) {
                last_minute = t.min;
                dirty = true;
            }
        }

        bury_dead();
        if (focus && !alive(focus))
            focus = NULL;

        if (dirty) {
            dirty = false;
            draw_all();
            gfx_present();
        }
        gfx_cursor_move(mx, my);

        cli();
        if (!kbd_pending() && !mouse_pending())
            arch_idle();
        else
            sti();
    }
}

/* ---- ending the session --------------------------------------------------------------------------- */

void wm_end_session(bool restart)
{
    fs_sync();
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    gfx_text_center(0, scr_h / 2 - 8, scr_w, restart ? "Restarting RibOS..." : "Ending your RibOS session...",
                    COL_WHITE, COL_NONE);
    gfx_cursor_move(-100, -100);
    gfx_present();
    timer_sleep(600);
    if (restart)
        power_reboot();
    power_off();
    timer_sleep(300);
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    gfx_text_center(0, scr_h / 2 - 8, scr_w, "It is now safe to turn off your computer.", COL_YELLOW, COL_NONE);
    gfx_present();
    for (;;) {
        cli();
        hlt();
    }
}
