/* RibOS - the taskbar: the Start button, a button for every window, and
 * the tray with the network light and the clock. */
#include "wm_internal.h"
#include "apps.h"
#include "net.h"

#define START_W  (theme.xp ? 100 : 56)
#define BTN_GAP  3
#define MAX_BTNS 32

static window_t *order[MAX_BTNS];          /* windows in the order they opened */
static int norder;
static int last_minute = -1;
static bool net_was_up;

/* a balloon from the notification area */
static struct { bool on; char title[64], text[200]; uint32_t at; void (*click)(void); int x, y, w, h; } balloon;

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

/* "start" in bold italic: the large bold font, leaning right */
static void italic_text(int x, int y, const char *s, uint32_t c)
{
    const big_font_t *f = &font_large_bold;
    for (; *s; s++) {
        const big_glyph_t *g = &f->glyphs[(unsigned char)*s - 32];
        for (int row = 0; row < 32; row++) {
            uint32_t bits = g->rows[row];
            int lean = (20 - row) / 4;
            for (int col = 0; bits; col++, bits <<= 1)
                if (bits & 0x80000000u)
                    gfx_pixel(x + g->xoff + col + lean, y + row, c);
        }
        x += g->adv;
    }
}

static void xp_taskbar(void)
{
    int y0 = bar_y(), h = TASKBAR_H;
    gfx_gradient(0, y0, scr_w, h, theme.bar_top, theme.bar_bottom);
    gfx_hline(0, y0, scr_w, theme.bar_light);
    gfx_hline(0, y0 + 1, scr_w, color_mix(theme.bar_light, theme.bar_top, 128));

    /* Start: green, with a rounded right end */
    bool down = menu_start_is_open();
    int sw = START_W;
    uint32_t top = down ? theme.start_bottom : theme.start_top, bottom = down ? 0x1F6A1C : theme.start_bottom;
    for (int j = 0; j < h; j++) {
        int dy = j < h / 2 ? h / 2 - j : j - h / 2;
        int r = 12, round = dy > h / 2 - r ? r - (int)k_sqrt((double)(r * r - (dy - (h / 2 - r)) * (dy - (h / 2 - r)))) : 0;
        uint32_t c = color_mix(top, bottom, j * 256 / h);
        if (j < 3)
            c = color_mix(c, COL_WHITE, 80 - j * 25);
        gfx_hline(0, y0 + j, sw - round, c);
    }
    logo_draw(8, y0 + (h - 20) / 2, 20);
    italic_text(33, y0 + (h - 24) / 2 - 1, "start", 0x1A4E18);
    italic_text(32, y0 + (h - 24) / 2 - 2, "start", COL_WHITE);

    /* window buttons */
    int x0, bw;
    task_layout(&x0, &bw, norder);
    window_t *focus = wm_focused();
    int by = y0 + 3, bh = h - 5;
    for (int i = 0; i < norder; i++) {
        window_t *w = order[i];
        int x = x0 + i * (bw + BTN_GAP);
        bool active = w == focus && !w->minimized;
        uint32_t c = active ? theme.task_btn_down : theme.task_btn;
        gfx_gradient(x + 1, by + 1, bw - 2, bh - 2, color_mix(c, COL_WHITE, active ? 10 : 50), c);
        ui_round_outline(x, by, bw, bh, color_mix(c, COL_BLACK, 60));
        if (!active)
            gfx_hline(x + 2, by + 1, bw - 4, color_mix(c, COL_WHITE, 110));
        uint32_t fg = theme.title_active_text;
        icon_draw_small(w->icon, x + 6, by + (bh - 16) / 2);
        if (bw > 40) {
            gfx_set_view(x + 26, by, bw - 30, bh);
            gfx_text_ellipsis(0, (bh - FONT_H) / 2, bw - 32, w->title, active, fg);
            gfx_reset_view();
        }
    }

    /* the tray */
    int tx = tray_x() - 4, tw = scr_w - tx;
    gfx_gradient(tx, y0 + 1, tw, h - 1, theme.tray_top, theme.tray_bottom);
    gfx_vline(tx, y0 + 1, h - 1, color_mix(theme.tray_bottom, COL_BLACK, 80));
    gfx_vline(tx + 1, y0 + 1, h - 1, color_mix(theme.tray_top, COL_WHITE, 90));
    int ix = tx + 10;
    if (net_if) {
        icon_draw_small(ICON_NETHOOD, ix, y0 + (h - 16) / 2);
        if (!net_up())
            gfx_line(ix + 1, y0 + (h - 16) / 2 + 14, ix + 14, y0 + (h - 16) / 2 + 1, COL_RED);
    }
    if (taskbar_clock) {
        char buf[16];
        clock_text(buf, sizeof buf);
        gfx_text(scr_w - 10 - gfx_text_width(buf), y0 + (h - FONT_H) / 2, buf, theme.title_active_text, COL_NONE);
    }
}

void taskbar_draw(void)
{
    sync_order();
    gfx_reset_view();
    if (theme.xp) {
        xp_taskbar();
        return;
    }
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
    { "Task Manager", CMD_TASKBAR_TASKMGR, NULL, ICON_NONE, 0 },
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
    if (ptr_x >= tray_x() - (theme.xp ? 4 : 0)) {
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
    if (balloon.on && timer_ms() - balloon.at > 15000) {
        balloon.on = false;
        wm_invalidate();
    }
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

/* ---- balloons -------------------------------------------------------------------------- */

void wm_balloon(const char *title, const char *text, void (*on_click)(void))
{
    strlcpy(balloon.title, title, sizeof balloon.title);
    strlcpy(balloon.text, text, sizeof balloon.text);
    balloon.click = on_click;
    balloon.at = timer_ms();
    balloon.on = true;
    wm_invalidate();
}

static int balloon_lines(int width, int *starts, int *lens)
{
    const char *t = balloon.text;
    int len = strlen(t), pos = 0, n = 0;
    while (pos < len && n < 6) {
        int end = pos, space = -1;
        while (end < len && gfx_text_width_n(t + pos, end - pos + 1) <= width) {
            if (t[end] == ' ')
                space = end;
            end++;
        }
        if (end < len && space > pos)
            end = space;
        starts[n] = pos;
        lens[n++] = end - pos;
        pos = end + (t[end] == ' ' ? 1 : 0);
    }
    return n;
}

void balloon_draw(void)
{
    if (!balloon.on)
        return;
    int starts[6], lens[6];
    int w = 290, n = balloon_lines(w - 24, starts, lens);
    int h = 34 + n * 15 + 8;
    int x = scr_w - w - 8, y = bar_y() - h - 14;
    balloon.x = x, balloon.y = y, balloon.w = w, balloon.h = h;
    gfx_reset_view();
    gfx_fill(x + 1, y + 1, w - 2, h - 2, theme.tooltip);
    ui_round_outline(x, y, w, h, COL_BLACK);
    int tip = scr_w - 60;                               /* the tail points at the tray */
    for (int i = 0; i < 14; i++) {
        gfx_hline(tip - 14 + i, y + h - 1 + i, 14 - i, theme.tooltip);
        gfx_pixel(tip - 14 + i, y + h - 1 + i, COL_BLACK);
        gfx_pixel(tip, y + h - 1 + i, COL_BLACK);
    }
    icon_draw_small(ICON_INFO, x + 8, y + 8);
    gfx_text_bold(x + 30, y + 8, balloon.title, COL_BLACK);
    gfx_rect(x + w - 20, y + 6, 14, 14, 0x9A9A9A);         /* close */
    gfx_line(x + w - 17, y + 9, x + w - 10, y + 16, COL_BLACK);
    gfx_line(x + w - 10, y + 9, x + w - 17, y + 16, COL_BLACK);
    for (int i = 0; i < n; i++)
        gfx_text_n(x + 12, y + 30 + i * 15, balloon.text + starts[i], lens[i], COL_BLACK, COL_NONE);
}

bool balloon_press(void)
{
    if (!balloon.on || !ui_hit(ptr_x, ptr_y, balloon.x, balloon.y, balloon.w, balloon.h + 14))
        return false;
    balloon.on = false;
    wm_invalidate();
    if (!ui_hit(ptr_x, ptr_y, balloon.x + balloon.w - 20, balloon.y + 6, 14, 14) && balloon.click)
        balloon.click();
    return true;
}
