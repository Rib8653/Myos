/* RibOS - Control Panel: colours, desktop pattern, mouse and the clock.
 * Settings are kept in RIBOS.INI. */
#include "apps.h"

enum { ITEM_COLOR, ITEM_DESKTOP, ITEM_MOUSE, ITEM_DATETIME, ITEM_NETWORK, ITEM_SYSTEM, NITEMS };
static const char *const item_names[NITEMS] = { "Color", "Desktop", "Mouse", "Date/Time", "Network", "System" };
static const int item_icons[NITEMS] = { ICON_COLOR, ICON_DESKTOP, ICON_MOUSE, ICON_DATETIME, ICON_NETWORK, ICON_SYSTEM };

#define CELL_W 92
#define CELL_H 66

/* ---- the settings windows ------------------------------------------------------ */

typedef struct {
    int kind;
    int sel, top;               /* list selection */
    int dbl_ms;
    bool swap;
    bool tested;                /* mouse test area toggled */
    int pressed;                /* OK / Cancel pressed */
} setting_t;

static const char *const speed_names[3] = { "Slow", "Medium", "Fast" };
static const uint32_t speed_ms[3] = { 700, 450, 300 };

static void buttons_xy(window_t *w, int *x, int *y)
{
    *x = w->cw - 2 * 88 - 24;
    *y = w->ch - 36;
}

static void preview_scheme(int x, int y, int pw, int ph, const theme_t *t)
{
    gfx_fill(x, y, pw, ph, t->desktop);
    gfx_rect(x, y, pw, ph, COL_BLACK);
    int wx = x + 14, wy = y + 14, ww = pw - 40, wh = ph - 40;
    for (int k = 0; k < 2; k++) {
        int ox = wx + k * 22, oy = wy + k * 22;
        bool active = k == 1;
        gfx_fill(ox, oy, ww, wh, active ? t->border_active : t->border_inactive);
        gfx_rect(ox, oy, ww, wh, COL_BLACK);
        gfx_fill(ox + 3, oy + 3, ww - 6, 18, active ? t->title_active : t->title_inactive);
        gfx_text_center(ox + 3, oy + 4, ww - 6, active ? "Active" : "Inactive",
                        active ? t->title_active_text : t->title_inactive_text, COL_NONE);
        gfx_fill(ox + 3, oy + 22, ww - 6, 18, t->menu);
        gfx_text(ox + 8, oy + 23, "File  Edit", t->menu_text, COL_NONE);
        gfx_fill(ox + 3, oy + 41, ww - 6, wh - 44, COL_WHITE);
        if (active) {
            gfx_fill(ox + 10, oy + 48, 90, 18, t->highlight);
            gfx_text(ox + 14, oy + 49, "Selected", t->highlight_text, COL_NONE);
            int bx = ox + ww - 80, by = oy + wh - 30;
            gfx_fill(bx, by, 70, 22, t->face);
            gfx_rect(bx, by, 70, 22, COL_BLACK);
            gfx_text_center(bx, by + 3, 70, "OK", COL_BLACK, COL_NONE);
        }
    }
}

static void preview_pattern(int x, int y, int pw, int ph, int index)
{
    int saved = pattern_index();
    pattern_apply(index);
    desktop_fill(x, y, pw, ph);
    pattern_apply(saved);
    gfx_rect(x, y, pw, ph, COL_BLACK);
}

static void setting_paint(window_t *w)
{
    setting_t *s = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    int bx, by;
    buttons_xy(w, &bx, &by);
    if (s->kind == ITEM_COLOR) {
        const char *names[16];
        for (int i = 0; i < theme_count; i++)
            names[i] = themes[i].name;
        gfx_text(16, 10, "Colour schemes:", COL_BLACK, COL_NONE);
        ui_list(16, 30, 170, w->ch - 80, names, theme_count, s->sel, 0);
        preview_scheme(200, 30, w->cw - 216, w->ch - 80, &themes[s->sel]);
    } else if (s->kind == ITEM_DESKTOP) {
        const char *names[16];
        for (int i = 0; i < pattern_count; i++)
            names[i] = patterns[i].name;
        gfx_text(16, 10, "Pattern:", COL_BLACK, COL_NONE);
        ui_list(16, 30, 150, w->ch - 80, names, pattern_count, s->sel, 0);
        preview_pattern(184, 30, w->cw - 200, w->ch - 80, s->sel);
    } else if (s->kind == ITEM_MOUSE) {
        ui_groupbox(16, 8, 200, 104, "Double-click speed");
        for (int i = 0; i < 3; i++)
            ui_radio(32, 30 + i * 24, speed_names[i], speed_ms[i] == (uint32_t)s->dbl_ms);
        ui_checkbox(16, 124, "Swap left and right buttons", s->swap);
        gfx_text(236, 16, "Test:", COL_BLACK, COL_NONE);
        ui_sunken(236, 36, w->cw - 252, 76, s->tested ? COL_YELLOW : COL_WHITE);
        gfx_text_center(236, 66, w->cw - 252, "Double-click here", COL_BLACK, COL_NONE);
    } else if (s->kind == ITEM_DATETIME) {
        rtc_time_t t;
        rtc_read(&t);
        char buf[48];
        ksnprintf(buf, sizeof buf, "%s %d %s %d", rtc_day_names[t.weekday], t.day, rtc_month_names[t.month - 1], t.year);
        ui_groupbox(16, 8, w->cw - 32, 50, "Date");
        gfx_text(32, 30, buf, COL_BLACK, COL_NONE);
        ksnprintf(buf, sizeof buf, "%02d:%02d:%02d", t.hour, t.min, t.sec);
        ui_groupbox(16, 66, w->cw - 32, 50, "Time");
        gfx_text(32, 88, buf, COL_BLACK, COL_NONE);
        gfx_text(16, 126, "The time comes from your computer's clock.", COL_DARKGRAY, COL_NONE);
    }
    ui_button(bx, by, 88, 26, "OK", s->pressed == 0, true);
    if (s->kind != ITEM_DATETIME)
        ui_button(bx + 96, by, 88, 26, "Cancel", s->pressed == 1, false);
}

static void apply(setting_t *s)
{
    if (s->kind == ITEM_COLOR)
        theme_apply(s->sel);
    else if (s->kind == ITEM_DESKTOP)
        pattern_apply(s->sel);
    else if (s->kind == ITEM_MOUSE) {
        dblclick_ms = s->dbl_ms;
        mouse_swap_buttons = s->swap;
    }
    if (s->kind != ITEM_DATETIME)
        settings_save();
    wm_invalidate();
}

static void setting_mouse(window_t *w, int ev, int x, int y, int b)
{
    setting_t *s = w->data;
    int bx, by;
    buttons_xy(w, &bx, &by);
    if (ev == EV_UP) {
        int was = s->pressed;
        s->pressed = -1;
        if (was == 0 && ui_hit(x, y, bx, by, 88, 26)) {
            apply(s);
            wm_close(w);
        } else if (was == 1 && ui_hit(x, y, bx + 96, by, 88, 26)) {
            wm_close(w);
        }
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (ui_hit(x, y, bx, by, 88, 26)) { s->pressed = 0; return; }
    if (s->kind != ITEM_DATETIME && ui_hit(x, y, bx + 96, by, 88, 26)) { s->pressed = 1; return; }
    if (s->kind == ITEM_COLOR || s->kind == ITEM_DESKTOP) {
        int n = s->kind == ITEM_COLOR ? theme_count : pattern_count;
        int i = ui_list_hit(x, y, 16, 30, s->kind == ITEM_COLOR ? 170 : 150, w->ch - 80, n, 0);
        if (i >= 0)
            s->sel = i;
    } else if (s->kind == ITEM_MOUSE) {
        for (int i = 0; i < 3; i++)
            if (ui_hit(x, y, 28, 28 + i * 24, 120, 20))
                s->dbl_ms = speed_ms[i];
        if (ui_hit(x, y, 16, 122, 240, 20))
            s->swap = !s->swap;
        /* the test area uses the speed being tried, not the current one */
        static uint32_t last;
        if (ui_hit(x, y, 236, 36, w->cw - 252, 76)) {
            uint32_t now = timer_ms();
            if (now - last < (uint32_t)s->dbl_ms)
                s->tested = !s->tested;
            last = now;
        }
    }
}

static void setting_key(window_t *w, int k, int mods)
{
    setting_t *s = w->data;
    int n = s->kind == ITEM_COLOR ? theme_count : s->kind == ITEM_DESKTOP ? pattern_count : 0;
    if (k == KEY_UP && n) s->sel = MAX(s->sel - 1, 0);
    if (k == KEY_DOWN && n) s->sel = MIN(s->sel + 1, n - 1);
    if (k == KEY_ENTER) {
        apply(s);
        wm_close(w);
    }
    if (k == KEY_ESC)
        wm_close(w);
}

static void setting_tick(window_t *w)
{
    setting_t *s = w->data;
    if (s->kind == ITEM_DATETIME)
        wm_invalidate();
}

static void setting_destroy(window_t *w) { kfree(w->data); }

static void open_setting(int kind)
{
    static const char *const titles[] = { "Color", "Desktop", "Mouse", "Date & Time" };
    for (int i = 0; i < wm_count(); i++) {     /* already open? */
        window_t *o = wm_get(i);
        if (o->on_paint == setting_paint && ((setting_t *)o->data)->kind == kind) {
            wm_restore(o);
            return;
        }
    }
    window_t *w = wm_create(titles[kind], item_icons[kind]);
    if (!w)
        return;
    setting_t *s = kzalloc(sizeof *s);
    s->kind = kind;
    s->pressed = -1;
    s->sel = kind == ITEM_COLOR ? theme_index() : kind == ITEM_DESKTOP ? pattern_index() : 0;
    s->dbl_ms = dblclick_ms;
    s->swap = mouse_swap_buttons;
    w->data = s;
    w->bg = theme.face;
    w->resizable = false;
    w->no_maximize = true;
    w->on_paint = setting_paint;
    w->on_mouse = setting_mouse;
    w->on_key = setting_key;
    w->on_tick = setting_tick;
    w->on_destroy = setting_destroy;
    wm_set_client_size(w, kind == ITEM_DATETIME ? 380 : 460, kind == ITEM_DATETIME ? 190 : 260);
    wm_move(w, 140 + kind * 20, 90 + kind * 20);
}

/* ---- the Control Panel window -------------------------------------------------- */

typedef struct { int sel; } control_t;

static int cols_of(window_t *w) { return MAX((w->cw - 8) / CELL_W, 1); }

static void paint(window_t *w)
{
    control_t *c = w->data;
    int cols = cols_of(w);
    for (int i = 0; i < NITEMS; i++) {
        int x = 4 + (i % cols) * CELL_W, y = 8 + (i / cols) * CELL_H;
        icon_draw(item_icons[i], x + (CELL_W - 32) / 2, y);
        ui_icon_label(x + CELL_W / 2, y + 36, CELL_W - 6, item_names[i], i == c->sel && w == wm_focused(),
                      COL_BLACK, COL_NONE);
    }
}

static void open_item(int i)
{
    if (i == ITEM_NETWORK)
        app_run("NETWORK.EXE", NULL);
    else if (i == ITEM_SYSTEM)
        app_run("SYSTEM.EXE", NULL);
    else
        open_setting(i);
}

static void mouse(window_t *w, int ev, int x, int y, int b)
{
    control_t *c = w->data;
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int cols = cols_of(w), col = (x - 4) / CELL_W, row = (y - 8) / CELL_H;
    if (x < 4 || y < 8 || col >= cols)
        return;
    int i = row * cols + col;
    if (i >= NITEMS)
        return;
    c->sel = i;
    if (ev == EV_DBLCLICK)
        open_item(i);
}

static void key(window_t *w, int k, int mods)
{
    control_t *c = w->data;
    int cols = cols_of(w);
    if (k == KEY_LEFT) c->sel--;
    if (k == KEY_RIGHT) c->sel++;
    if (k == KEY_UP) c->sel -= cols;
    if (k == KEY_DOWN) c->sel += cols;
    c->sel = CLAMP(c->sel, 0, NITEMS - 1);
    if (k == KEY_ENTER)
        open_item(c->sel);
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *control_launch(const char *arg)
{
    window_t *w = wm_create("Control Panel", ICON_CONTROL);
    if (!w)
        return NULL;
    w->data = kzalloc(sizeof(control_t));
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 3 * CELL_W + 16, 2 * CELL_H + 20);
    wm_move(w, 120, 70);
    return w;
}
