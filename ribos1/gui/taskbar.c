/* RibOS - the taskbar: the Start button, a button for every window, and
 * the tray with the network light and the clock. */
#include "wm_internal.h"
#include "apps.h"
#include "net.h"

#define START_W  56
#define BTN_GAP  3
#define MAX_BTNS 32

static window_t *order[MAX_BTNS];          /* windows in the order they opened */
static int norder;
static int last_minute = -1;
static bool net_was_up;

/* tooltips */
static struct { bool on; int x, y; char text[96]; } tip;
static int hover_what = -1;
static uint32_t hover_since;

static int bar_y(void) { return scr_h - TASKBAR_H; }

static void sync_order(void)
{
    int n = 0;
    for (int i = 0; i < norder; i++) {          /* drop closed windows */
        bool found = false;
        for (int k = 0; k < wm_count() && !found; k++)
            found = wm_get(k) == order[i];
        if (found)
            order[n++] = order[i];
    }
    norder = n;
    for (int k = 0; k < wm_count(); k++) {      /* add new ones at the end */
        window_t *w = wm_get(k);
        bool found = false;
        for (int i = 0; i < norder && !found; i++)
            found = order[i] == w;
        if (!found && norder < MAX_BTNS)
            order[norder++] = w;
    }
}

static void clock_text(char *buf, size_t n)
{
    rtc_time_t t;
    local_time(&t);
    int h = t.hour % 12;
    ksnprintf(buf, n, "%d:%02d %s", h ? h : 12, t.min, t.hour < 12 ? "AM" : "PM");
}

static bool net_up(void) { return net_if && net_if->ip; }

static int tray_w(void)
{
    int w = 8;
    if (taskbar_clock)
        w += gfx_text_width("12:00 PM") + 8;
    if (net_if)
        w += 20;
    return MAX(w, 24);
}

static int tray_x(void) { return scr_w - 2 - tray_w(); }

static void task_layout(int *x0, int *bw, int n)
{
    int left = 2 + START_W + 4, right = tray_x() - 4;
    *x0 = left;
    *bw = n ? MIN(160, (right - left - (n - 1) * BTN_GAP) / n) : 160;
    *bw = MAX(*bw, 24);
}

static int task_at(int x, int y)
{
    sync_order();
    int x0, bw, by = bar_y() + 3, bh = TASKBAR_H - 5;
    task_layout(&x0, &bw, norder);
    for (int i = 0; i < norder; i++)
        if (ui_hit(x, y, x0 + i * (bw + BTN_GAP), by, bw, bh))
            return i;
    return -1;
}

void taskbar_button_rect(window_t *w, int *x, int *y, int *bw, int *bh)
{
    sync_order();
    int i = 0;
    while (i < norder && order[i] != w)
        i++;
    int x0, width;
    task_layout(&x0, &width, MAX(norder, i + 1));
    *x = x0 + i * (width + BTN_GAP);
    *y = bar_y() + 3;
    *bw = width;
    *bh = TASKBAR_H - 5;
}

bool taskbar_hit(int x, int y)
{
    (void)x;
    return y >= bar_y();
}

/* ---- drawing ---------------------------------------------------------------------- */

static void pushed_face(int x, int y, int w, int h, bool dither)
{
    if (dither)
        gfx_dither(x, y, w, h, theme.face, theme.hilight);
    else
        gfx_fill(x, y, w, h, theme.face);
    gfx_hline(x, y, w, theme.dark);
    gfx_vline(x, y, h, theme.dark);
    gfx_hline(x + 1, y + 1, w - 2, theme.shadow);
    gfx_vline(x + 1, y + 1, h - 2, theme.shadow);
    gfx_hline(x, y + h - 1, w, theme.hilight);
    gfx_vline(x + w - 1, y, h, theme.hilight);
}

void taskbar_draw(void)
{
    sync_order();
    gfx_reset_view();
    int y0 = bar_y();
    gfx_fill(0, y0, scr_w, TASKBAR_H, theme.face);
    gfx_hline(0, y0, scr_w, theme.light);
    gfx_hline(0, y0 + 1, scr_w, theme.hilight);

    /* Start */
    int by = y0 + 3, bh = TASKBAR_H - 5;
    bool down = menu_start_is_open();
    if (down)
        pushed_face(2, by, START_W, bh, false);
    else {
        gfx_fill(2, by, START_W, bh, theme.face);
        ui_bevel(2, by, START_W, bh, true);
    }
    int off = down ? 1 : 0;
    logo_draw(6 + off, by + (bh - 16) / 2 + off, 16);
    gfx_text_bold(25 + off, by + (bh - FONT_H) / 2 + off, "Start", theme.button_text);
    if (down)
        ui_focus_rect(5, by + 3, START_W - 6, bh - 6);

    /* a button for each window */
    int x0, bw;
    task_layout(&x0, &bw, norder);
    window_t *focus = wm_focused();
    for (int i = 0; i < norder; i++) {
        window_t *w = order[i];
        int x = x0 + i * (bw + BTN_GAP);
        bool active = w == focus && !w->minimized;
        if (active) {
            pushed_face(x, by, bw, bh, true);
        } else {
            gfx_fill(x, by, bw, bh, theme.face);
            ui_bevel(x, by, bw, bh, true);
        }
        int o = active ? 1 : 0;
        icon_draw_small(w->icon, x + 4 + o, by + (bh - 16) / 2 + o);
        if (bw > 40) {
            gfx_set_view(x + 22 + o, by, bw - 26, bh);
            gfx_text_ellipsis(0, (bh - FONT_H) / 2 + o, bw - 28, w->title, active, theme.button_text);
            gfx_reset_view();
        }
    }

    /* the tray */
    int tx = tray_x(), tw = tray_w();
    ui_bevel_thin(tx, by, tw, bh, false);
    int ix = tx + 6;
    if (net_if) {
        icon_draw_small(ICON_NETHOOD, ix, by + (bh - 16) / 2);
        if (!net_up())
            gfx_line(ix + 1, by + (bh - 16) / 2 + 14, ix + 14, by + (bh - 16) / 2 + 1, COL_RED);
        ix += 20;
    }
    if (taskbar_clock) {
        char buf[16];
        clock_text(buf, sizeof buf);
        gfx_text(tx + tw - 8 - gfx_text_width(buf), by + (bh - FONT_H) / 2, buf, theme.button_text, COL_NONE);
    }
}

void tooltip_draw(void)
{
    if (!tip.on)
        return;
    gfx_reset_view();
    int w = gfx_text_width(tip.text) + 8, h = FONT_H + 2;
    int x = CLAMP(tip.x, 0, scr_w - w), y = CLAMP(tip.y, 0, scr_h - h);
    gfx_fill(x, y, w, h, theme.tooltip);
    gfx_rect(x, y, w, h, COL_BLACK);
    gfx_text(x + 4, y + 1, tip.text, COL_BLACK, COL_NONE);
}

void tooltip_hide(void)
{
    if (tip.on)
        wm_invalidate();
    tip.on = false;
    hover_since = timer_ms();
}

/* ---- behaviour ------------------------------------------------------------------------ */

void start_menu_open(void)
{
    if (menu_start_is_open()) {
        menu_close();
        return;
    }
    menu_popup(NULL, shell_start_menu(), 2, bar_y() + 2, POP_START);
}

static const menu_item_t bar_items[] = {
    { "Cascade", CMD_TASKBAR_CASCADE, NULL, ICON_NONE, 0 },
    { "Tile Horizontally", CMD_TASKBAR_TILE_H, NULL, ICON_NONE, 0 },
    { "Tile Vertically", CMD_TASKBAR_TILE_V, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Minimize All Windows", CMD_TASKBAR_MINALL, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Properties", CMD_TASKBAR_PROPS, NULL, ICON_NONE, 0 },
};
static const menu_t bar_menu = MENU("", bar_items);

void taskbar_press(bool right)
{
    tooltip_hide();
    int by = bar_y() + 3;
    if (ptr_x < 2 + START_W && ptr_y >= by) {
        start_menu_open();
        return;
    }
    int i = task_at(ptr_x, ptr_y);
    if (i >= 0) {
        window_t *w = order[i];
        if (right) {
            if (!w->minimized)
                wm_focus(w);
            wm_window_menu(w);
        } else if (w == wm_focused() && !w->minimized) {
            wm_minimize(w);
        } else {
            wm_switch_to(w);
        }
        wm_invalidate();
        return;
    }
    if (ptr_x >= tray_x()) {
        if (wm_is_double() && taskbar_clock)
            app_run("CONTROL.EXE", "Date/Time");
        return;
    }
    if (right)
        menu_popup(NULL, &bar_menu, ptr_x, ptr_y, POP_ABOVE);
}

void taskbar_release(void) {}

void taskbar_tick(void)
{
    rtc_time_t t;
    local_time(&t);
    if (t.min != last_minute || net_up() != net_was_up) {
        last_minute = t.min;
        net_was_up = net_up();
        wm_invalidate();
    }
}

/* tooltips appear when the pointer rests on something for a moment */
void taskbar_hover(uint32_t now)
{
    int what = -1;
    char text[96] = "";
    if (ptr_y >= bar_y() && !menu_is_open() && !dlg_is_open()) {
        int i = task_at(ptr_x, ptr_y);
        int tx = tray_x();
        if (ptr_x < 2 + START_W) {
            what = 1000;
            strlcpy(text, "Click here to begin.", sizeof text);
        } else if (i >= 0) {
            what = i;
            strlcpy(text, order[i]->title, sizeof text);
        } else if (net_if && ptr_x >= tx + 4 && ptr_x < tx + 24) {
            what = 1001;
            if (net_up()) {
                char ip[16];
                ip_to_str(net_if->ip, ip);
                ksnprintf(text, sizeof text, "Network: connected, %s", ip);
            } else {
                strlcpy(text, "Network: not connected", sizeof text);
            }
        } else if (taskbar_clock && ptr_x >= tx + 24) {
            what = 1002;
            rtc_time_t t;
            local_time(&t);
            ksnprintf(text, sizeof text, "%s, %s %d, %d", rtc_day_names[t.weekday], rtc_month_names[t.month - 1],
                      t.day, t.year);
        }
    }
    if (what != hover_what) {
        hover_what = what;
        hover_since = now;
        if (tip.on) {
            tip.on = false;
            wm_invalidate();
        }
        return;
    }
    if (what >= 0 && !tip.on && now - hover_since >= 600) {
        tip.on = true;
        strlcpy(tip.text, text, sizeof tip.text);
        tip.x = ptr_x - 10;
        tip.y = bar_y() - FONT_H - 6;
        wm_invalidate();
    }
}
