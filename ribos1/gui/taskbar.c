/* RibOS - the taskbar: the Start button, a button for every window, and
 * the tray with the network light and the clock. */
#include "wm_internal.h"
#include "apps.h"
#include "net.h"

extern const menu_t bar_menu_ref;
static void build_items(void);
static int aero_x0(void);

#define START_W  (theme.ten ? 48 : theme.aero ? 54 : theme.xp ? 100 : 56)
#define AB_W     (theme.ten ? 48 : 56)  /* the Aero look: a program's button */
#define SEARCH_W (theme.ten && scr_w >= 700 ? 240 : 0)  /* RibOS 10's search box */
#define BTN_GAP  3
#define MAX_BTNS 32

static window_t *order[MAX_BTNS];          /* windows in the order they opened */
typedef struct { const app_t *app; window_t *w; int count; } tb_item_t;
static tb_item_t items[40];                /* the Aero look's buttons */
static int nitems;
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
        if (w->no_taskbar)
            continue;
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
    if (theme.aero) {
        build_items();
        int i = 0;
        while (i < nitems && items[i].w != w && !(items[i].app && items[i].app == w->app))
            i++;
        *x = aero_x0() + MIN(i, MAX(nitems - 1, 0)) * AB_W;
        *y = bar_y() + 3;
        *bw = AB_W;
        *bh = TASKBAR_H - 6;
        return;
    }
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


/* ---- the Aero look's taskbar ("superbar"): a glass bar, the round Start
 * button, a big icon for each pinned or running program, the notification
 * area with a two-line clock, and Show desktop at the far right. Resting the
 * pointer on a program shows a picture of its window; resting it on Show
 * desktop makes every window see-through ("Peek"). */


#define SHOWDESK_W 14
#define MAX_ITEMS 40


static int thumb_item = -1;             /* the button whose window picture shows */
static bool peeking;
static uint32_t *thumb_buf;
static int thumb_cap;

static void build_items(void)
{
    nitems = 0;
    for (const char *p = taskbar_pins; *p && nitems < MAX_ITEMS;) {
        char name[32];
        int len = 0;
        while (*p && *p != ',') {
            if (len < (int)sizeof name - 1)
                name[len++] = *p;
            p++;
        }
        name[len] = 0;
        if (*p == ',')
            p++;
        const app_t *a = app_find(name);
        if (!a)
            continue;
        tb_item_t it = { a, NULL, 0 };
        for (int i = 0; i < norder; i++)
            if (order[i]->app == a) {
                if (!it.w)
                    it.w = order[i];
                it.count++;
            }
        items[nitems++] = it;
    }
    for (int i = 0; i < norder && nitems < MAX_ITEMS; i++) {
        bool is_pinned = false;
        for (int k = 0; k < nitems; k++)
            is_pinned |= items[k].app && items[k].app == order[i]->app;
        if (!is_pinned)
            items[nitems++] = (tb_item_t){ NULL, order[i], 1 };
    }
}

static int aero_tray_w(void) { return 22 + (net_if ? 24 : 0) + (taskbar_clock ? 74 : 0) + (theme.ten ? 6 : SHOWDESK_W); }
static int aero_x0(void) { return theme.ten ? START_W + SEARCH_W : START_W + 6; }

static int aero_item_at(int x, int y)
{
    if (y < bar_y())
        return -1;
    int i = (x - aero_x0()) / AB_W;
    if (x < aero_x0() || i >= nitems || aero_x0() + (i + 1) * AB_W > scr_w - aero_tray_w())
        return -1;
    return i;
}

static bool on_showdesk(int x, int y) { return y >= bar_y() && x >= scr_w - (theme.ten ? 6 : SHOWDESK_W); }

bool wm_peeking(void) { return peeking && theme.aero; }

/* the round Start button: a glowing glass sphere with the logo */
static void orb(int cx, int cy, bool hover, bool down)
{
    int r = 17;
    for (int j = -r - 4; j <= r + 4; j++)          /* a glow around it */
        for (int i = -r - 4; i <= r + 4; i++) {
            int d2 = i * i + j * j;
            if (d2 > r * r && d2 < (r + 4) * (r + 4))
                gfx_fill_alpha(cx + i, cy + j, 1, 1, hover ? 0x80D0FF : 0x5090D0, (hover ? 120 : 60) * ((r + 4) * (r + 4) - d2) / (8 * r + 16));
        }
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            int d2 = i * i + j * j;
            if (d2 > r * r)
                continue;
            /* lit from above: light blue at the top, deep blue at the bottom, brighter at the rim */
            int t = (j + r) * 256 / (2 * r);
            uint32_t c = color_mix(down ? 0x1A4F8C : 0x3B86D0, down ? 0x05203F : 0x0A2C5C, t);
            int rim = d2 * 256 / (r * r);
            if (rim > 180)
                c = color_mix(c, 0x8CC8F8, (rim - 180) * 2);
            if (hover)
                c = color_mix(c, 0x6FC0FF, 50);
            gfx_pixel(cx + i, cy + j, c);
        }
    gfx_round_alpha(cx - r + 4, cy - r + 2, 2 * r - 8, r - 2, r - 4, COL_WHITE, down ? 40 : 80);
    logo_draw(cx - 9, cy - 8, 18);
}

static void aero_thumb(void)
{
    if (thumb_item < 0 || thumb_item >= nitems || !items[thumb_item].w)
        return;
    window_t *w = items[thumb_item].w;
    int tw = 180, th = MAX(40, MIN(130, tw * w->h / MAX(w->w, 1)));
    int pw = tw + 16, ph = th + 36;
    int x = CLAMP(aero_x0() + thumb_item * AB_W + AB_W / 2 - pw / 2, 4, scr_w - pw - 4), y = bar_y() - ph - 6;
    if (theme.ten) {
        gfx_shadow(x, y, pw, ph, 8, 120);
        gfx_fill(x, y, pw, ph, 0x2B2B2B);
    } else {
        gfx_glass_round(x, y, pw, ph, theme.bar_glass, 150, 5, 5);
        gfx_round_outline_alpha(x, y, pw, ph, 5, COL_BLACK, 200);
        gfx_round_outline_alpha(x + 1, y + 1, pw - 2, ph - 2, 4, COL_WHITE, 70);
    }
    icon_draw_small(w->icon, x + 8, y + 6);
    gfx_set_view(x + 28, y + 6, pw - 36, FONT_H);
    gfx_text_ellipsis(0, 0, pw - 36, w->title, false, COL_WHITE);
    gfx_reset_view();
    /* a picture of the window, drawn off-screen and shrunk */
    int need = w->w * w->h;
    if (need > thumb_cap) {
        kfree(thumb_buf);
        thumb_buf = kmalloc(need * 4);
        thumb_cap = thumb_buf ? need : 0;
    }
    if (thumb_buf && wm_render_window(w, thumb_buf))
        gfx_blit_scaled(x + 8 + (tw - tw) / 2, y + 28, tw, th, thumb_buf, w->w, w->h);
    else
        gfx_fill(x + 8, y + 28, tw, th, theme.face);
    gfx_rect(x + 7, y + 27, tw + 2, th + 2, 0x101820);
}

static void aero_taskbar(void)
{
    int y0 = bar_y(), h = TASKBAR_H;
    build_items();
    gfx_glass(0, y0, scr_w, h, theme.bar_glass, 165);
    gfx_gradient_alpha(0, y0 + 1, scr_w, h / 2, COL_WHITE, COL_WHITE, 46, 8);
    gfx_fill_alpha(0, y0, scr_w, 1, COL_BLACK, 200);
    gfx_fill_alpha(0, y0 + 1, scr_w, 1, COL_WHITE, 70);

    bool start_hover = ptr_y >= y0 && ptr_x < START_W && !menu_is_open();
    orb(START_W / 2, y0 + h / 2, start_hover, menu_start_is_open());

    window_t *focus = wm_focused();
    int limit = scr_w - aero_tray_w();
    for (int i = 0; i < nitems; i++) {
        tb_item_t *it = &items[i];
        int x = aero_x0() + i * AB_W;
        if (x + AB_W > limit)
            break;
        bool running = it->count > 0, active = running && it->w == focus && !focus->minimized;
        bool hover = aero_item_at(ptr_x, ptr_y) == i;
        if (it->app && it->count > 1) {                 /* a stack of windows */
            gfx_round_alpha(x + 6, y0 + 3, AB_W - 6, h - 6, 3, COL_WHITE, 25);
            gfx_round_outline_alpha(x + 6, y0 + 3, AB_W - 6, h - 6, 3, COL_WHITE, 60);
        }
        if (running || hover) {
            gfx_round_alpha(x + 2, y0 + 3, AB_W - 4, h - 6, 3, active ? 0xB8D8F8 : COL_WHITE, active ? 90 : hover ? 60 : 30);
            gfx_gradient_alpha(x + 3, y0 + 4, AB_W - 6, (h - 8) / 2, COL_WHITE, COL_WHITE, active ? 90 : 50, 10);
            gfx_round_outline_alpha(x + 2, y0 + 3, AB_W - 4, h - 6, 3, COL_BLACK, 150);
            gfx_round_outline_alpha(x + 3, y0 + 4, AB_W - 6, h - 8, 2, COL_WHITE, active ? 140 : 80);
        }
        int icon = it->app ? it->app->icon : it->w->icon;
        icon_draw(icon, x + (AB_W - 32) / 2, y0 + (h - 32) / 2);
    }

    /* the notification area */
    int tx = scr_w - aero_tray_w();
    int ix = tx + 10;
    ui_arrow(tx + 2, y0 + h / 2 - 1, 0, COL_WHITE);
    ix += 6;
    if (net_if) {
        icon_draw_small(ICON_NETHOOD, ix, y0 + (h - 16) / 2);
        if (!net_up())
            gfx_line(ix + 1, y0 + (h - 16) / 2 + 14, ix + 14, y0 + (h - 16) / 2 + 1, COL_RED);
        ix += 24;
    }
    if (taskbar_clock) {
        char t[16], d[16];
        clock_text(t, sizeof t);
        rtc_time_t now;
        local_time(&now);
        ksnprintf(d, sizeof d, "%d/%d/%04d", now.month, now.day, now.year);
        int cx = ix + 36;
        gfx_text(cx - gfx_text_width(t) / 2, y0 + 4, t, COL_WHITE, COL_NONE);
        gfx_text(cx - gfx_text_width(d) / 2, y0 + 20, d, COL_WHITE, COL_NONE);
    }
    /* Show desktop */
    int sx = scr_w - SHOWDESK_W;
    gfx_fill_alpha(sx, y0 + 1, 1, h - 1, COL_BLACK, 160);
    gfx_fill_alpha(sx + 1, y0 + 1, 1, h - 1, COL_WHITE, 70);
    if (on_showdesk(ptr_x, ptr_y) || peeking)
        gfx_gradient_alpha(sx + 2, y0 + 1, SHOWDESK_W - 2, h - 1, COL_WHITE, 0x9CC8F0, 110, 60);
    else
        gfx_gradient_alpha(sx + 2, y0 + 1, SHOWDESK_W - 2, h - 1, COL_WHITE, COL_WHITE, 40, 15);

    aero_thumb();
}

/* RibOS's mark in flat white: a rib cage of four bars, for the Start button */
static void ten_logo(int x, int y, uint32_t c)
{
    gfx_fill(x, y, 3, 16, c);
    gfx_fill(x + 4, y, 12, 3, c);
    gfx_fill(x + 4, y + 4, 9, 3, c);
    gfx_fill(x + 4, y + 9, 9, 3, c);
    gfx_fill(x + 4, y + 13, 12, 3, c);
}

/* the RibOS 10 taskbar: flat and dark, with a search box and an accent
 * line under each running program */
static void ten_taskbar(void)
{
    int y0 = bar_y(), h = TASKBAR_H;
    build_items();
    gfx_fill(0, y0, scr_w, h, theme.bar);
    uint32_t fg = theme.bar_text, hover_bg = theme.bar_hover;

    bool start_hover = ptr_y >= y0 && ptr_x < START_W && !menu_is_open();
    if (start_hover || menu_start_is_open())
        gfx_fill(0, y0, START_W, h, hover_bg);
    ten_logo((START_W - 16) / 2, y0 + (h - 16) / 2, start_hover ? color_mix(theme.accent, COL_WHITE, 90) : fg);

    if (SEARCH_W) {
        bool dark_bar = theme.bar_text == COL_WHITE;
        int sx = START_W, sw = SEARCH_W;
        bool sh = ptr_y >= y0 && ptr_x >= sx && ptr_x < sx + sw && !menu_is_open();
        gfx_fill(sx, y0, sw, h, dark_bar ? (sh ? 0xFFFFFF : 0xF3F3F3) : (sh ? 0xFFFFFF : 0xFAFAFA));
        gfx_rect(sx, y0, sw, h, dark_bar ? 0x101010 : 0xC8C8C8);
        int gx = sx + 14, gy = y0 + h / 2 - 6;      /* a magnifying glass */
        gfx_round_outline_alpha(gx, gy, 10, 10, 5, 0x333333, 255);
        gfx_line(gx + 8, gy + 8, gx + 12, gy + 12, 0x333333);
        const char *q = menu_start_is_open() ? start_query() : "";
        if (q[0]) {
            gfx_text(sx + 36, y0 + (h - FONT_H) / 2, q, COL_BLACK, COL_NONE);
            gfx_vline(sx + 37 + gfx_text_width(q), y0 + (h - FONT_H) / 2, FONT_H, COL_BLACK);
        } else {
            gfx_text(sx + 36, y0 + (h - FONT_H) / 2, "Type here to search", 0x666666, COL_NONE);
        }
    }

    window_t *focus = wm_focused();
    int limit = scr_w - aero_tray_w();
    for (int i = 0; i < nitems; i++) {
        tb_item_t *it = &items[i];
        int x = aero_x0() + i * AB_W;
        if (x + AB_W > limit)
            break;
        bool running = it->count > 0, active = running && it->w == focus && !focus->minimized;
        bool hover = aero_item_at(ptr_x, ptr_y) == i;
        if (active)
            gfx_fill(x, y0, AB_W, h, color_mix(theme.bar, fg, hover ? 70 : 50));
        else if (hover)
            gfx_fill(x, y0, AB_W, h, hover_bg);
        uint32_t line = color_mix(theme.accent, COL_WHITE, 110);
        if (active || (running && hover))
            gfx_fill(x, y0 + h - 2, AB_W, 2, line);
        else if (running)
            gfx_fill(x + 6, y0 + h - 2, AB_W - 12, 2, line);
        if (it->count > 1)                          /* more than one window: a second line */
            gfx_fill(x + AB_W - 3, y0 + 4, 1, h - 10, color_mix(theme.bar, fg, 80));
        int icon = it->app ? it->app->icon : it->w->icon;
        icon_draw(icon, x + (AB_W - 32) / 2, y0 + (h - 32) / 2);
    }

    /* the notification area */
    int tx = scr_w - aero_tray_w();
    int ix = tx + 10;
    ui_arrow(tx + 2, y0 + h / 2 - 1, 0, fg);
    ix += 6;
    if (net_if) {
        icon_draw_small(ICON_NETHOOD, ix, y0 + (h - 16) / 2);
        if (!net_up())
            gfx_line(ix + 1, y0 + (h - 16) / 2 + 14, ix + 14, y0 + (h - 16) / 2 + 1, COL_RED);
        ix += 24;
    }
    if (taskbar_clock) {
        char t[16], d[16];
        clock_text(t, sizeof t);
        rtc_time_t now;
        local_time(&now);
        ksnprintf(d, sizeof d, "%d/%d/%04d", now.month, now.day, now.year);
        int cx = ix + 36;
        gfx_text(cx - gfx_text_width(t) / 2, y0 + 4, t, fg, COL_NONE);
        gfx_text(cx - gfx_text_width(d) / 2, y0 + 20, d, fg, COL_NONE);
    }
    /* Show desktop: a thin strip at the far right */
    int sx = scr_w - 5;
    gfx_vline(sx - 1, y0 + 4, h - 8, color_mix(theme.bar, fg, 90));
    if (on_showdesk(ptr_x, ptr_y) || peeking)
        gfx_fill(sx, y0, 5, h, hover_bg);

    aero_thumb();
}

static void aero_press(bool right)
{
    if (ptr_x < START_W + SEARCH_W) {       /* the search box opens Start, ready to type */
        start_menu_open();
        return;
    }
    if (on_showdesk(ptr_x, ptr_y)) {
        peeking = false;
        bool any = false;
        for (int i = 0; i < wm_count(); i++)
            any |= !wm_get(i)->minimized;
        if (any)
            wm_minimize_all();
        else
            for (int i = 0; i < wm_count(); i++)
                wm_restore(wm_get(i));
        wm_invalidate();
        return;
    }
    int i = aero_item_at(ptr_x, ptr_y);
    thumb_item = -1;
    if (i >= 0) {
        tb_item_t *it = &items[i];
        if (right) {
            if (it->w) {
                if (!it->w->minimized)
                    wm_focus(it->w);
                wm_window_menu(it->w);
            }
        } else if (!it->w) {
            app_run(it->app->file, NULL);
        } else if (it->count > 1 && it->w == wm_focused()) {
            /* the next window of the stack */
            window_t *next = NULL;
            bool after = false;
            for (int k = 0; k < norder; k++) {
                if (order[k] == it->w) { after = true; continue; }
                if (order[k]->app == it->app && (after || !next)) {
                    next = order[k];
                    if (after)
                        break;
                }
            }
            if (next)
                wm_switch_to(next);
        } else if (it->w == wm_focused() && !it->w->minimized) {
            wm_minimize(it->w);
        } else {
            wm_switch_to(it->w);
        }
        wm_invalidate();
        return;
    }
    if (ptr_x >= scr_w - aero_tray_w()) {
        if (wm_is_double() && taskbar_clock)
            app_run("CONTROL.EXE", "Date/Time");
        return;
    }
    if (right)
        menu_popup(NULL, &bar_menu_ref, ptr_x, ptr_y, POP_ABOVE);
}

/* hovering: window pictures and Peek */
static void aero_hover(uint32_t now)
{
    static int last_item = -2;
    static uint32_t since;
    static bool was_on_desk;
    int i = menu_is_open() || dlg_is_open() ? -1 : aero_item_at(ptr_x, ptr_y);
    if (i != last_item) {
        last_item = i;
        since = now;
        if (thumb_item != -1 && thumb_item != i) {
            thumb_item = -1;
            wm_invalidate();
        }
    }
    if (i >= 0 && thumb_item != i && now - since > 450 && items[i].w) {
        thumb_item = i;
        wm_invalidate();
    }
    bool desk = on_showdesk(ptr_x, ptr_y) && !menu_is_open();
    if (desk != was_on_desk) {
        was_on_desk = desk;
        since = now;
        wm_invalidate();
    }
    if (desk && !peeking && now - since > 500) {
        peeking = true;
        wm_invalidate();
    }
    if (!desk && peeking) {
        peeking = false;
        wm_invalidate();
    }
    static int last_px = -1, last_py = -1;
    bool on_bar = ptr_y >= bar_y();
    if (on_bar && (ptr_x != last_px || ptr_y != last_py))
        wm_invalidate();                    /* hover glows follow the pointer */
    last_px = ptr_x;
    last_py = on_bar ? ptr_y : -1;
}

void taskbar_draw(void)
{
    sync_order();
    gfx_reset_view();
    if (theme.ten) {
        ten_taskbar();
        return;
    }
    if (theme.aero) {
        aero_taskbar();
        return;
    }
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
const menu_t bar_menu_ref = MENU("", bar_items);

void taskbar_press(bool right)
{
    tooltip_hide();
    if (theme.aero) {
        aero_press(right);
        return;
    }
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
    if (theme.aero) {
        aero_hover(now);
        return;
    }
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
