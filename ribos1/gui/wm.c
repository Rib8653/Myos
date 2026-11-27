/* RibOS - the window manager.
 *
 * Overlapping windows in the style of the early 1990s: a thick sizing
 * border, a control-menu box on the left of the title bar, minimize and
 * maximize buttons on the right, windows dragged and sized as an outline,
 * minimized programs as icons on the desktop, and a Task List.
 *
 * wins[] holds the windows from the bottom of the pile to the top. */
#include "gui.h"
#include "apps.h"
#include "net.h"
#include "fs.h"

#define MAX_WINDOWS 24
#define ITEM_H 18
#define SEP_H  7

static window_t *wins[MAX_WINDOWS];
static int nwins;
static window_t *graveyard[MAX_WINDOWS * 2];
static int ndead;
static window_t *focus, *capture;
static bool dirty = true;
static int cascade_next;

static int mx, my, mbuttons;
static uint32_t last_click_time;
static int last_click_x, last_click_y;

/* the open menu: one of a window's menus, or its control menu */
static window_t *menu_win;
static const menu_t *menu_open;
static int menu_idx = -1, menu_hover = -1, menu_x, menu_y;
static bool menu_above;             /* pops up above (menu_x, menu_y): desktop icons */

enum { SC_RESTORE = 0x7F01, SC_MINIMIZE, SC_MAXIMIZE, SC_CLOSE, SC_TASKS };
static const menu_item_t sys_items[] = {
    { "Restore", SC_RESTORE }, { "Minimize", SC_MINIMIZE }, { "Maximize", SC_MAXIMIZE }, { "-", 0 },
    { "Close        Alt+F4", SC_CLOSE }, { "-", 0 }, { "Switch To... Ctrl+Esc", SC_TASKS },
};
static const menu_t sys_menu = MENU("", sys_items);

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
} drag;

enum { DLG_MESSAGE, DLG_CONFIRM, DLG_PROMPT, DLG_TASKS };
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
    int pressed;                /* button index held down, -1 none */
    int sel;                    /* task list selection */
    window_t *tasks[MAX_WINDOWS];
    int ntasks;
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

/* ---- geometry --------------------------------------------------------------- */

static int frame_of(window_t *w) { return w->resizable ? FRAME : THIN_FRAME; }
static int deco_h(window_t *w) { return 2 * frame_of(w) + TITLE_H + 1 + (w->nmenus ? MENU_H + 1 : 0); }

static void update_client(window_t *w)
{
    int f = frame_of(w);
    if (w->maximized) {
        w->x = -f;
        w->y = -f;
        w->w = scr_w + 2 * f;
        w->h = scr_h + 2 * f;
    }
    w->cx = w->x + f;
    w->cy = w->y + f + TITLE_H + 1 + (w->nmenus ? MENU_H + 1 : 0);
    w->cw = w->w - 2 * f;
    w->ch = w->y + w->h - f - w->cy;
}

static void icon_xy(window_t *w, int *x, int *y)
{
    int cols = MAX(scr_w / ICON_CELL_W, 1);
    *x = (w->icon_slot % cols) * ICON_CELL_W;
    *y = scr_h - ICON_CELL_H * (1 + w->icon_slot / cols);
}

static int free_icon_slot(void)
{
    for (int slot = 0;; slot++) {
        bool used = false;
        for (int i = 0; i < nwins && !used; i++)
            used = wins[i]->minimized && wins[i]->icon_slot == slot;
        if (!used)
            return slot;
    }
}

static void title_buttons(window_t *w, int *min_x, int *max_x)
{
    int f = frame_of(w), right = w->x + w->w - f;
    *max_x = w->no_maximize ? -1000 : right - TITLE_H;
    *min_x = w->no_maximize ? right - TITLE_H : right - 2 * TITLE_H;
}

enum { HT_NONE, HT_CLIENT, HT_TITLE, HT_MENU, HT_SYSBOX, HT_MIN, HT_MAX, HT_BORDER };

static int hit_test(window_t *w, int x, int y, int *edges)
{
    if (w->minimized || x < w->x || y < w->y || x >= w->x + w->w || y >= w->y + w->h)
        return HT_NONE;
    int f = frame_of(w);
    *edges = 0;
    if (x < w->x + f || x >= w->x + w->w - f || y < w->y + f || y >= w->y + w->h - f) {
        if (!w->resizable || w->maximized)
            return HT_TITLE;            /* thin frames just let you grab the window */
        int e = 0;
        if (x < w->x + f) e |= EDGE_L;
        if (x >= w->x + w->w - f) e |= EDGE_R;
        if (y < w->y + f) e |= EDGE_T;
        if (y >= w->y + w->h - f) e |= EDGE_B;
        if (e & (EDGE_T | EDGE_B)) {
            if (x < w->x + TITLE_H) e |= EDGE_L;
            if (x >= w->x + w->w - TITLE_H) e |= EDGE_R;
        }
        if (e & (EDGE_L | EDGE_R)) {
            if (y < w->y + TITLE_H) e |= EDGE_T;
            if (y >= w->y + w->h - TITLE_H) e |= EDGE_B;
        }
        *edges = e;
        return HT_BORDER;
    }
    int ty = w->y + f;
    if (y < ty + TITLE_H) {
        int min_x, max_x;
        title_buttons(w, &min_x, &max_x);
        if (x < w->x + f + TITLE_H) return HT_SYSBOX;
        if (x >= max_x && x < max_x + TITLE_H) return HT_MAX;
        if (x >= min_x && x < min_x + TITLE_H) return HT_MIN;
        return HT_TITLE;
    }
    if (w->nmenus && y < ty + TITLE_H + 1 + MENU_H)
        return HT_MENU;
    if (y >= w->cy)
        return HT_CLIENT;
    return HT_TITLE;
}

static window_t *window_at(int x, int y, int *ht, int *edges)
{
    for (int i = nwins - 1; i >= 0; i--) {
        int e = 0, h = hit_test(wins[i], x, y, &e);
        if (h != HT_NONE) {
            if (ht) *ht = h;
            if (edges) *edges = e;
            return wins[i];
        }
    }
    return NULL;
}

static window_t *icon_at(int x, int y)
{
    for (int i = nwins - 1; i >= 0; i--) {
        window_t *w = wins[i];
        if (!w->minimized)
            continue;
        int ix, iy;
        icon_xy(w, &ix, &iy);
        if (x >= ix && x < ix + ICON_CELL_W && y >= iy && y < iy + ICON_CELL_H)
            return w;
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
        wm_message("Too many windows", "Close a window before opening another one.");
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
    w->h = MIN(380, scr_h - 96);
    wins[nwins++] = w;
    focus = w;
    dirty = true;
    update_client(w);
    return w;
}

void wm_move(window_t *w, int x, int y)
{
    w->x = CLAMP(x, -w->w + 64, scr_w - 64);
    w->y = CLAMP(y, 0, scr_h - TITLE_H - 8);
    update_client(w);
    dirty = true;
}

void wm_set_client_size(window_t *w, int cw, int ch)
{
    w->w = MIN(cw + 2 * frame_of(w), scr_w);
    w->h = MIN(ch + deco_h(w), scr_h);
    if (w->x + w->w > scr_w)
        w->x = MAX(scr_w - w->w, 0);
    if (w->y + w->h > scr_h)
        w->y = MAX(scr_h - w->h, 0);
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
    if (drag.w == w) drag.mode = DRAG_NONE, drag.w = NULL;
    if (menu_win == w) menu_win = NULL, menu_open = NULL;
    if (focus == w) {
        focus = top_visible(NULL);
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
    if (!w)
        return;
    raise_window(w);
    focus = w;
    dirty = true;
}

void wm_minimize(window_t *w)
{
    if (w->minimized)
        return;
    w->icon_slot = free_icon_slot();
    w->minimized = true;
    if (capture == w)
        capture = NULL;
    window_t *next = top_visible(w);
    focus = next ? next : w;
    dirty = true;
}

void wm_restore(window_t *w)
{
    if (w->minimized) {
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
        int off = k++ * (TITLE_H + 4);
        w->x = off % (scr_w / 3);
        w->y = off % (scr_h / 3);
        if (w->resizable) {
            w->w = scr_w * 2 / 3;
            w->h = scr_h * 2 / 3;
        }
        update_client(w);
    }
    dirty = true;
}

void wm_tile(void)
{
    window_t *list[MAX_WINDOWS];
    int n = 0;
    for (int i = 0; i < nwins; i++)
        if (!wins[i]->minimized)
            list[n++] = wins[i];
    if (!n)
        return;
    bool icons = false;
    for (int i = 0; i < nwins; i++)
        icons |= wins[i]->minimized;
    int area_h = scr_h - (icons ? ICON_CELL_H : 0);
    int cols = n == 1 ? 1 : n <= 4 ? 2 : 3, idx = 0;
    for (int col = 0; col < cols; col++) {
        int count = n / cols + (col < n % cols ? 1 : 0);
        int x = scr_w * col / cols, x2 = scr_w * (col + 1) / cols;
        for (int k = 0; k < count; k++, idx++) {
            window_t *w = list[idx];
            w->maximized = false;
            w->x = x;
            w->y = area_h * k / count;
            w->w = x2 - x;
            w->h = area_h * (k + 1) / count - w->y;
            update_client(w);
        }
    }
    dirty = true;
}

void wm_arrange_icons(void)
{
    int slot = 0;
    for (int i = 0; i < nwins; i++)
        if (wins[i]->minimized)
            wins[i]->icon_slot = slot++;
    dirty = true;
}

/* ---- drawing ---------------------------------------------------------------------- */

static void tri(int cx, int cy, bool up)
{
    for (int i = 0; i < 4; i++)
        gfx_hline(cx - i, up ? cy - 2 + i : cy + 1 - i, 2 * i + 1, COL_BLACK);
}

static void title_button(int x, int y, int kind)    /* 0 minimize, 1 maximize, 2 restore */
{
    gfx_vline(x, y, TITLE_H, COL_BLACK);
    gfx_fill(x + 1, y, TITLE_H - 1, TITLE_H, theme.face);
    ui_bevel(x + 1, y, TITLE_H - 1, TITLE_H, true);
    int cx = x + TITLE_H / 2, cy = y + TITLE_H / 2;
    if (kind == 0) {
        tri(cx, cy + 1, false);
    } else if (kind == 1) {
        tri(cx, cy - 1, true);
    } else {
        tri(cx, cy - 4, true);
        tri(cx, cy + 4, false);
    }
}

static void sysbox(int x, int y, bool active)
{
    gfx_fill(x, y, TITLE_H, TITLE_H, theme.face);
    gfx_fill(x + 4, y + 8, TITLE_H - 7, 4, theme.shadow);       /* shadow */
    gfx_fill(x + 3, y + 7, TITLE_H - 7, 4, COL_WHITE);
    gfx_rect(x + 3, y + 7, TITLE_H - 7, 4, COL_BLACK);
    gfx_vline(x + TITLE_H, y, TITLE_H, COL_BLACK);
}

static void draw_frame(window_t *w, bool active)
{
    int f = frame_of(w);
    uint32_t border = active ? theme.border_active : theme.border_inactive;
    gfx_rect(w->x, w->y, w->w, w->h, COL_BLACK);
    gfx_fill(w->x + 1, w->y + 1, w->w - 2, f - 1, border);
    gfx_fill(w->x + 1, w->y + w->h - f, w->w - 2, f - 1, border);
    gfx_fill(w->x + 1, w->y + 1, f - 1, w->h - 2, border);
    gfx_fill(w->x + w->w - f, w->y + 1, f - 1, w->h - 2, border);
    gfx_rect(w->x + f - 1, w->y + f - 1, w->w - 2 * f + 2, w->h - 2 * f + 2, COL_BLACK);
    if (w->resizable && !w->maximized) {
        /* notches marking the corners you can drag */
        int c = TITLE_H + f;
        gfx_vline(w->x + c, w->y, f, COL_BLACK);
        gfx_vline(w->x + w->w - 1 - c, w->y, f, COL_BLACK);
        gfx_vline(w->x + c, w->y + w->h - f, f, COL_BLACK);
        gfx_vline(w->x + w->w - 1 - c, w->y + w->h - f, f, COL_BLACK);
        gfx_hline(w->x, w->y + c, f, COL_BLACK);
        gfx_hline(w->x + w->w - f, w->y + c, f, COL_BLACK);
        gfx_hline(w->x, w->y + w->h - 1 - c, f, COL_BLACK);
        gfx_hline(w->x + w->w - f, w->y + w->h - 1 - c, f, COL_BLACK);
    }
}

static int menu_title_x(window_t *w, int i)
{
    int x = w->cx + 6;
    for (int k = 0; k < i; k++)
        x += gfx_text_width(w->menus[k].title) + 16;
    return x;
}

static int menubar_y(window_t *w) { return w->y + frame_of(w) + TITLE_H + 1; }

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

static void draw_window(window_t *w)
{
    bool active = (w == focus);
    gfx_reset_view();
    draw_frame(w, active);
    int f = frame_of(w), tx = w->x + f, ty = w->y + f, tw = w->w - 2 * f;
    uint32_t tbg = active ? theme.title_active : theme.title_inactive;
    uint32_t tfg = active ? theme.title_active_text : theme.title_inactive_text;
    gfx_fill(tx, ty, tw, TITLE_H, tbg);
    sysbox(tx, ty, active);
    int min_x, max_x;
    title_buttons(w, &min_x, &max_x);
    title_button(min_x, ty, 0);
    if (!w->no_maximize)
        title_button(max_x, ty, w->maximized ? 2 : 1);
    int left = tx + TITLE_H + 1, right = min_x;
    gfx_set_view(left, ty, right - left, TITLE_H);
    int text_w = gfx_text_width(w->title), space = right - left;
    gfx_text(text_w < space ? (space - text_w) / 2 : 4, 2, w->title, tfg, COL_NONE);
    gfx_reset_view();
    gfx_hline(tx, ty + TITLE_H, tw, COL_BLACK);

    if (w->nmenus) {
        int y = menubar_y(w);
        gfx_set_view(tx, y, tw, MENU_H);
        gfx_fill(0, 0, tw, MENU_H, theme.menu);
        for (int i = 0; i < w->nmenus; i++) {
            int mxp = menu_title_x(w, i) - tx;
            bool open = menu_win == w && menu_open == &w->menus[i];
            if (open)
                gfx_fill(mxp - 6, 0, gfx_text_width(w->menus[i].title) + 12, MENU_H, theme.highlight);
            gfx_text(mxp, 2, w->menus[i].title, open ? theme.highlight_text : theme.menu_text, COL_NONE);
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

static void draw_icons(void)
{
    gfx_reset_view();
    for (int i = 0; i < nwins; i++) {
        window_t *w = wins[i];
        if (!w->minimized)
            continue;
        int x, y;
        icon_xy(w, &x, &y);
        int ix = x + (ICON_CELL_W - 32) / 2, iy = y + 4;
        if (w->on_icon_paint)
            w->on_icon_paint(w, ix, iy);
        else
            icon_draw(w->icon, ix, iy);
        ui_icon_label(x + ICON_CELL_W / 2, y + 38, ICON_CELL_W - 4, w->title, w == focus, COL_WHITE, theme.desktop);
    }
}

static void menu_rect(int *x, int *y, int *w, int *h)
{
    int width = 0, height = 4;
    for (int i = 0; i < menu_open->count; i++) {
        width = MAX(width, gfx_text_width(menu_open->items[i].label));
        height += strcmp(menu_open->items[i].label, "-") ? ITEM_H : SEP_H;
    }
    *w = MAX(width + 32, 140);
    *h = height;
    *x = menu_x;
    *y = menu_above ? menu_y - *h : menu_y;
    if (*x + *w > scr_w - 2) *x = scr_w - 2 - *w;
    if (*y + *h > scr_h - 2) *y = MAX(menu_y - *h - TITLE_H, 0);
    if (*y < 0) *y = 0;
}

static int menu_item_at(int px, int py)
{
    int x, y, w, h;
    menu_rect(&x, &y, &w, &h);
    if (px < x || px >= x + w || py < y || py >= y + h)
        return -2;
    int iy = y + 2;
    for (int i = 0; i < menu_open->count; i++) {
        bool sep = !strcmp(menu_open->items[i].label, "-");
        int ih = sep ? SEP_H : ITEM_H;
        if (py >= iy && py < iy + ih)
            return sep ? -1 : i;
        iy += ih;
    }
    return -1;
}

static void draw_menu(void)
{
    int x, y, w, h;
    menu_rect(&x, &y, &w, &h);
    gfx_reset_view();
    gfx_fill(x + 3, y + 3, w, h, COL_BLACK);
    gfx_fill(x, y, w, h, theme.menu);
    gfx_rect(x, y, w, h, COL_BLACK);
    int iy = y + 2;
    for (int i = 0; i < menu_open->count; i++) {
        if (!strcmp(menu_open->items[i].label, "-")) {
            gfx_hline(x + 1, iy + SEP_H / 2, w - 2, COL_BLACK);
            iy += SEP_H;
            continue;
        }
        bool hot = i == menu_hover;
        if (hot)
            gfx_fill(x + 2, iy, w - 4, ITEM_H, theme.highlight);
        gfx_text(x + 14, iy + 1, menu_open->items[i].label, hot ? theme.highlight_text : theme.menu_text, COL_NONE);
        iy += ITEM_H;
    }
}

/* ---- dialog boxes ------------------------------------------------------------------ */

#define DBTN_W 88
#define DBTN_H 26

static const char *const task_buttons[6] = { "Switch To", "End Task", "Cancel", "Cascade", "Tile", "Arrange Icons" };

static int dlg_button_count(void)
{
    switch (dlg.kind) {
    case DLG_MESSAGE: return 1;
    case DLG_TASKS:   return 6;
    default:          return 2;
    }
}

static const char *dlg_button_label(int i)
{
    if (dlg.kind == DLG_TASKS)
        return task_buttons[i];
    return i == 0 ? "OK" : "Cancel";
}

static void dlg_button_rect(int i, int *x, int *y, int *w)
{
    if (dlg.kind == DLG_TASKS) {
        *w = (dlg.w - 48 - 2 * 8) / 3;
        *x = dlg.x + 24 + (i % 3) * (*w + 8);
        *y = dlg.y + dlg.h - 2 * (DBTN_H + 8) - 4 + (i / 3) * (DBTN_H + 8);
        return;
    }
    int n = dlg_button_count();
    *w = DBTN_W;
    *x = dlg.x + (dlg.w - n * DBTN_W - (n - 1) * 16) / 2 + i * (DBTN_W + 16);
    *y = dlg.y + dlg.h - DBTN_H - 14;
}

static void dlg_list_rect(int *x, int *y, int *w, int *h)
{
    *x = dlg.x + 24;
    *y = dlg.y + TITLE_H + 16;
    *w = dlg.w - 48;
    *h = dlg.h - TITLE_H - 16 - 2 * (DBTN_H + 8) - 16;
}

static void draw_dialog(void)
{
    gfx_reset_view();
    gfx_fill(dlg.x + 6, dlg.y + 6, dlg.w, dlg.h, COL_BLACK);
    gfx_fill(dlg.x, dlg.y, dlg.w, dlg.h, theme.face);
    gfx_rect(dlg.x, dlg.y, dlg.w, dlg.h, COL_BLACK);
    gfx_rect(dlg.x + 1, dlg.y + 1, dlg.w - 2, dlg.h - 2, theme.border_active);
    gfx_rect(dlg.x + 2, dlg.y + 2, dlg.w - 4, dlg.h - 4, theme.border_active);
    gfx_rect(dlg.x + 3, dlg.y + 3, dlg.w - 6, dlg.h - 6, COL_BLACK);
    int tx = dlg.x + 4, ty = dlg.y + 4, tw = dlg.w - 8;
    gfx_fill(tx, ty, tw, TITLE_H, theme.title_active);
    sysbox(tx, ty, true);
    gfx_text_center(tx + TITLE_H, ty + 2, tw - TITLE_H, dlg.title, theme.title_active_text, COL_NONE);
    gfx_hline(tx, ty + TITLE_H, tw, COL_BLACK);

    if (dlg.kind == DLG_TASKS) {
        int lx, ly, lw, lh;
        dlg_list_rect(&lx, &ly, &lw, &lh);
        const char *names[MAX_WINDOWS];
        for (int i = 0; i < dlg.ntasks; i++)
            names[i] = dlg.tasks[i]->title;
        ui_list(lx, ly, lw, lh, names, dlg.ntasks, dlg.sel, 0);
    } else {
        int text_x = dlg.x + 24, ty2 = dlg.y + TITLE_H + 18;
        if (dlg.kind != DLG_PROMPT) {
            /* an information (i) or question (?) sign */
            int cx = dlg.x + 36, cy = ty2 + 14;
            gfx_fill_circle(cx, cy, 14, dlg.kind == DLG_CONFIRM ? COL_WHITE : COL_WHITE);
            gfx_circle(cx, cy, 14, COL_BLACK);
            gfx_text_bold(cx - 4, cy - 8, dlg.kind == DLG_CONFIRM ? "?" : "i", COL_BLUE);
            text_x = dlg.x + 64;
        }
        for (int i = 0; i < dlg.nlines; i++) {
            gfx_text_n(text_x, ty2, dlg.text + dlg.line_start[i], dlg.line_len[i], COL_BLACK, COL_NONE);
            ty2 += FONT_H + 2;
        }
        if (dlg.kind == DLG_PROMPT) {
            if (dlg.label[0]) {
                gfx_text(dlg.x + 24, ty2, dlg.label, COL_BLACK, COL_NONE);
                ty2 += FONT_H + 6;
            }
            int bw = dlg.w - 48;
            ui_sunken(dlg.x + 24, ty2, bw, 24, COL_WHITE);
            int maxc = (bw - 12) / FONT_W - 1;
            int len = strlen(dlg.input), start = len > maxc ? len - maxc : 0;
            int wpx = gfx_text(dlg.x + 30, ty2 + 4, dlg.input + start, COL_BLACK, COL_NONE);
            gfx_vline(dlg.x + 30 + wpx + 1, ty2 + 4, FONT_H, COL_BLACK);
        }
    }
    for (int i = 0; i < dlg_button_count(); i++) {
        int x, y, w;
        dlg_button_rect(i, &x, &y, &w);
        ui_button(x, y, w, DBTN_H, dlg_button_label(i), dlg.pressed == i, i == 0);
    }
}

static void dlg_open(int kind, const char *title, const char *text)
{
    memset(&dlg, 0, sizeof dlg);
    dlg.kind = kind;
    dlg.pressed = -1;
    strlcpy(dlg.title, title, sizeof dlg.title);
    strlcpy(dlg.text, text, sizeof dlg.text);
    dlg.w = MIN(kind == DLG_PROMPT ? 400 : 440, scr_w - 40);
    int maxc = (dlg.w - (kind == DLG_PROMPT ? 48 : 88)) / FONT_W;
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
    dlg.h = TITLE_H + 18 + MAX(dlg.nlines * (FONT_H + 2), kind == DLG_PROMPT ? 0 : 32) + DBTN_H + 40;
    if (kind == DLG_PROMPT)
        dlg.h += 58;
    if (kind == DLG_TASKS) {
        dlg.w = MIN(420, scr_w - 40);
        dlg.h = 330;
    }
    dlg.x = (scr_w - dlg.w) / 2;
    dlg.y = (scr_h - dlg.h) / 3;
    dlg.open = true;
    menu_win = NULL;
    menu_open = NULL;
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
}

void wm_task_list(void)
{
    dlg_open(DLG_TASKS, "Task List", "");
    for (int i = nwins - 1; i >= 0; i--)
        dlg.tasks[dlg.ntasks++] = wins[i];
    dlg.sel = 0;
    for (int i = 0; i < dlg.ntasks; i++)
        if (dlg.tasks[i] == focus)
            dlg.sel = i;
}

static void dlg_finish(int button)
{
    int kind = dlg.kind;
    void (*ccb)(void *, bool) = dlg.confirm_cb;
    void (*pcb)(void *, bool, const char *) = dlg.prompt_cb;
    void *ctx = dlg.ctx;
    char input[64];
    strlcpy(input, dlg.input, sizeof input);
    window_t *task = dlg.sel >= 0 && dlg.sel < dlg.ntasks ? dlg.tasks[dlg.sel] : NULL;
    dlg.open = false;
    dirty = true;
    bool ok = button == 0;
    if (kind == DLG_CONFIRM && ccb) {
        ccb(ctx, ok);
    } else if (kind == DLG_PROMPT && pcb) {
        pcb(ctx, ok, input);
    } else if (kind == DLG_TASKS) {
        if (task && !alive(task))
            task = NULL;
        switch (button) {
        case 0: if (task) wm_restore(task); break;
        case 1: if (task) wm_close(task); break;
        case 3: wm_cascade(); break;
        case 4: wm_tile(); break;
        case 5: wm_arrange_icons(); break;
        }
    }
}

static void dlg_key(int key)
{
    if (dlg.kind == DLG_TASKS && (key == KEY_UP || key == KEY_DOWN)) {
        dlg.sel = CLAMP(dlg.sel + (key == KEY_UP ? -1 : 1), 0, dlg.ntasks - 1);
    } else if (key == KEY_ENTER) {
        dlg_finish(0);
    } else if (key == KEY_ESC) {
        dlg_finish(dlg.kind == DLG_TASKS ? 2 : 1);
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

static int dlg_button_at(int x, int y)
{
    for (int i = 0; i < dlg_button_count(); i++) {
        int bx, by, bw;
        dlg_button_rect(i, &bx, &by, &bw);
        if (ui_hit(x, y, bx, by, bw, DBTN_H))
            return i;
    }
    return -1;
}

static void dlg_mouse(bool down, bool dbl)
{
    if (down && dlg.kind == DLG_TASKS) {
        int lx, ly, lw, lh;
        dlg_list_rect(&lx, &ly, &lw, &lh);
        int i = ui_list_hit(mx, my, lx, ly, lw, lh, dlg.ntasks, 0);
        if (i >= 0) {
            dlg.sel = i;
            if (dbl)
                dlg_finish(0);
            dirty = true;
            return;
        }
    }
    int b = dlg_button_at(mx, my);
    if (down) {
        dlg.pressed = b;
    } else {
        int was = dlg.pressed;
        dlg.pressed = -1;
        if (was >= 0 && was == b)
            dlg_finish(b);
    }
    dirty = true;
}

/* ---- menus ------------------------------------------------------------------------- */

static void menu_show(window_t *w, const menu_t *m, int idx, int x, int y)
{
    menu_win = w;
    menu_open = m;
    menu_idx = idx;
    menu_hover = -1;
    menu_x = x;
    menu_y = y;
    menu_above = false;
    dirty = true;
}

static void menu_bar_open(window_t *w, int idx)
{
    menu_show(w, &w->menus[idx], idx, menu_title_x(w, idx) - 6, menubar_y(w) + MENU_H);
}

static void sys_menu_open(window_t *w)
{
    int x, y;
    if (w->minimized) {
        icon_xy(w, &x, &y);
        menu_show(w, &sys_menu, -1, x, y);
        menu_above = true;
    } else {
        menu_show(w, &sys_menu, -1, w->x + frame_of(w), w->y + frame_of(w) + TITLE_H + 1);
    }
}

static void menu_close(void)
{
    menu_win = NULL;
    menu_open = NULL;
    menu_idx = -1;
    dirty = true;
}

static void system_command(window_t *w, int cmd)
{
    switch (cmd) {
    case SC_RESTORE:  wm_restore(w); break;
    case SC_MINIMIZE: wm_minimize(w); break;
    case SC_MAXIMIZE: wm_maximize(w); break;
    case SC_CLOSE:    wm_close(w); break;
    case SC_TASKS:    wm_task_list(); break;
    }
}

static void menu_choose(int item)
{
    window_t *w = menu_win;
    const menu_t *m = menu_open;
    int cmd = m->items[item].cmd;
    menu_close();
    if (m == &sys_menu)
        system_command(w, cmd);
    else if (w->on_command)
        w->on_command(w, cmd);
}

static void menu_key(int key)
{
    const menu_t *m = menu_open;
    switch (key) {
    case KEY_ESC:
        menu_close();
        break;
    case KEY_LEFT:
    case KEY_RIGHT:
        if (menu_idx >= 0 && menu_win->nmenus) {
            int n = menu_win->nmenus;
            menu_bar_open(menu_win, (menu_idx + (key == KEY_LEFT ? n - 1 : 1)) % n);
            menu_hover = 0;
        }
        break;
    case KEY_UP:
    case KEY_DOWN: {
        int dir = key == KEY_UP ? -1 : 1, i = menu_hover;
        for (int n = 0; n < m->count; n++) {
            i = (i + dir + m->count) % m->count;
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

/* ---- input --------------------------------------------------------------------------- */

static void send_mouse(window_t *w, int ev)
{
    if (w && !w->dead && w->on_mouse)
        w->on_mouse(w, ev, mx - w->cx, my - w->cy, mbuttons);
}

static void handle_press(void)
{
    uint32_t now = timer_ms();
    bool dbl = now - last_click_time < dblclick_ms && ABS_DIFF(mx, last_click_x) < 5 && ABS_DIFF(my, last_click_y) < 5;
    last_click_time = dbl ? 0 : now;
    last_click_x = mx;
    last_click_y = my;

    if (dlg.open) {
        dlg_mouse(true, dbl);
        return;
    }
    if (menu_open) {
        int item = menu_item_at(mx, my);
        if (item >= 0) {
            menu_choose(item);
            return;
        }
        if (item == -1)
            return;     /* on a separator: keep it open */
        int t = menu_idx >= 0 ? menubar_hit(menu_win, mx, my) : -1;
        if (t >= 0 && t != menu_idx) {
            menu_bar_open(menu_win, t);
            return;
        }
        menu_close();
        if (!dbl)
            return;     /* the second click of a double-click carries on below */
    }

    int ht = HT_NONE, edges = 0;
    window_t *w = window_at(mx, my, &ht, &edges);
    if (!w) {
        window_t *ic = icon_at(mx, my);
        if (ic) {
            focus = ic;
            if (dbl)
                wm_restore(ic);
            else
                sys_menu_open(ic);
        } else if (dbl) {
            wm_task_list();         /* double-click on the desktop */
        }
        dirty = true;
        return;
    }
    wm_focus(w);
    switch (ht) {
    case HT_SYSBOX:
        if (dbl)
            wm_close(w);
        else
            sys_menu_open(w);
        break;
    case HT_MIN:
        wm_minimize(w);
        break;
    case HT_MAX:
        wm_toggle_zoom(w);
        break;
    case HT_TITLE:
    case HT_BORDER:
        if (dbl && ht == HT_TITLE) {
            if (!w->no_maximize)
                wm_toggle_zoom(w);
        } else if (!w->maximized && (ht == HT_TITLE || w->resizable)) {
            drag = (typeof(drag)){ DRAG_PENDING, ht == HT_BORDER ? edges : 0, w, mx, my,
                                   w->x, w->y, w->w, w->h, w->x, w->y, w->w, w->h };
        }
        break;
    case HT_MENU: {
        int t = menubar_hit(w, mx, my);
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
    int dx = mx - drag.sx, dy = my - drag.sy;
    if (drag.mode == DRAG_PENDING) {
        if (ABS_DIFF(mx, drag.sx) < 3 && ABS_DIFF(my, drag.sy) < 3)
            return;
        drag.mode = DRAG_ACTIVE;
    }
    int minw = w->min_w + 2 * frame_of(w), minh = w->min_h + deco_h(w);
    if (!drag.edges) {
        drag.nx = CLAMP(drag.ox + dx, -drag.ow + 64, scr_w - 64);
        drag.ny = CLAMP(drag.oy + dy, 0, scr_h - TITLE_H - 8);
        drag.nw = drag.ow;
        drag.nh = drag.oh;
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
    if (drag.mode == DRAG_ACTIVE && drag.w && alive(drag.w)) {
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
    if (dlg.open) {
        dlg_mouse(false, false);
        return;
    }
    if (drag.mode != DRAG_NONE) {
        drag_finish();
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

static void update_pointer_shape(void)
{
    int shape = CURSOR_ARROW;
    int e = drag.mode != DRAG_NONE ? drag.edges : 0;
    if (drag.mode == DRAG_NONE && !menu_open && !dlg.open) {
        int ht = HT_NONE;
        if (window_at(mx, my, &ht, &e) && ht != HT_BORDER)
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
    } else if (menu_open) {
        int item = menu_item_at(mx, my);
        int hover = item >= 0 ? item : -1;
        if (hover != menu_hover) {
            menu_hover = hover;
            dirty = true;
        }
        int t = menu_idx >= 0 ? menubar_hit(menu_win, mx, my) : -1;
        if (t >= 0 && t != menu_idx)
            menu_bar_open(menu_win, t);
    } else if (capture) {
        send_mouse(capture, EV_MOVE);
    }
    update_pointer_shape();
}

static void switch_next(void)
{
    if (nwins < 2 && !(nwins == 1 && wins[0]->minimized))
        return;
    window_t *w = wins[0];                  /* the bottom window comes to the top */
    if (w->minimized)
        wm_restore(w);
    else
        wm_focus(w);
}

static void handle_key(int key, int mods)
{
    if (dlg.open) {
        dlg_key(key);
        return;
    }
    if (menu_open) {
        menu_key(key);
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_TAB) {
        switch_next();
        return;
    }
    if ((mods & MOD_ALT) && key == KEY_F4) {
        if (focus)
            wm_close(focus);
        dirty = true;
        return;
    }
    if ((mods & MOD_CTRL) && key == KEY_ESC) {
        wm_task_list();
        return;
    }
    if (!focus)
        return;
    if ((mods & MOD_ALT) && key == ' ') {
        sys_menu_open(focus);
        menu_hover = 0;
        return;
    }
    if (!focus->minimized && focus->nmenus) {
        if (key == KEY_F10) {
            menu_bar_open(focus, 0);
            menu_hover = 0;
            return;
        }
        if ((mods & MOD_ALT) && isalpha(key)) {
            for (int i = 0; i < focus->nmenus; i++)
                if (tolower(focus->menus[i].title[0]) == tolower(key)) {
                    menu_bar_open(focus, i);
                    menu_hover = 0;
                    return;
                }
        }
    }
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

/* ---- main loop ------------------------------------------------------------------------- */

static void draw_all(void)
{
    gfx_reset_view();
    for (int i = 0; i < nwins; i++)
        update_client(wins[i]);
    desktop_fill(0, 0, scr_w, scr_h);
    draw_icons();
    for (int i = 0; i < nwins; i++)
        if (!wins[i]->minimized)
            draw_window(wins[i]);
    if (menu_open)
        draw_menu();
    if (dlg.open)
        draw_dialog();
    gfx_reset_view();
}

void wm_init(void)
{
    mx = scr_w / 2;
    my = scr_h / 2;
}

void wm_run(void)
{
    uint32_t last_tick = timer_ms();
    for (;;) {
        input_poll();
        key_event_t k;
        while (kbd_get(&k))
            handle_key(k.key, k.mods);

        mouse_packet_t p;
        while (mouse_get(&p)) {
            int nx, ny;
            if (p.absolute) {
                nx = (int)(((int64_t)p.x * (scr_w - 1) + 32767) / 65535);
                ny = (int)(((int64_t)p.y * (scr_h - 1) + 32767) / 65535);
            } else {
                nx = CLAMP(mx + accel(p.dx), 0, scr_w - 1);
                ny = CLAMP(my + accel(p.dy), 0, scr_h - 1);
            }
            int buttons = p.buttons;
            if (mouse_swap_buttons)
                buttons = (buttons & ~3) | ((buttons & 1) << 1) | ((buttons & 2) >> 1);
            if (nx != mx || ny != my) {
                mx = nx;
                my = ny;
                handle_move();
            }
            if (buttons != mbuttons) {
                int old = mbuttons;
                mbuttons = buttons;
                if (buttons & ~old)
                    handle_press();
                if (old & ~buttons)
                    handle_release(buttons);
            }
        }

        net_poll();

        uint32_t now = timer_ms();
        if (now - last_tick >= 100) {
            last_tick = now;
            for (int i = 0; i < nwins; i++)
                if (wins[i]->on_tick && !wins[i]->dead)
                    wins[i]->on_tick(wins[i]);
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

/* ---- ending the session ------------------------------------------------------------------ */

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
