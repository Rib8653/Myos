/* RibOS - Desktop Gadgets: a clock, a CPU and memory meter and a calendar,
 * on glass, at the side of the desktop. They sit under all the windows,
 * have no taskbar button, and can be dragged anywhere. Right-click them to
 * close them. */
#include "apps.h"

#define GW 150
#define CLOCK_H 150
#define METER_H 104
#define CAL_H 130
#define GAP 10

enum { CMD_CLOSE = 1 };
static const menu_item_t menu_items[] = { { "Close Gadgets", CMD_CLOSE } };
static const menu_t gadget_menu = MENU("", menu_items);

typedef struct {
    uint32_t last_idle, last_ms;
    int cpu, mem;
    int last_sec;
} gadgets_t;

static void panel(int x, int y, int w, int h)
{
    gfx_glass_round(x, y, w, h, 0x1C2A40, 120, 8, 8);
    gfx_gradient_alpha(x + 2, y + 2, w - 4, h / 3, COL_WHITE, COL_WHITE, 50, 0);
    gfx_round_outline_alpha(x, y, w, h, 8, COL_BLACK, 140);
    gfx_round_outline_alpha(x + 1, y + 1, w - 2, h - 2, 7, COL_WHITE, 80);
}

static void hand(int cx, int cy, double angle, int len, int width, uint32_t c)
{
    int x = cx + (int)(len * k_sin(angle)), y = cy - (int)(len * k_cos(angle));
    gfx_thick_line(cx, cy, x, y, width, c);
}

static void clock_gadget(int x, int y)
{
    panel(x, y, GW, CLOCK_H);
    int cx = x + GW / 2, cy = y + CLOCK_H / 2, r = 62;
    /* a white face with a soft rim */
    for (int k = 0; k < 4; k++)
        gfx_circle(cx, cy, r - k, color_mix(0x8A96A8, COL_WHITE, k * 60));
    gfx_fill_circle(cx, cy, r - 4, 0xF8F9FB);
    gfx_round_alpha(cx - r + 10, cy - r + 8, 2 * r - 20, r - 10, r - 12, 0xDDE6F2, 160);
    for (int i = 0; i < 60; i++) {
        double a = i * K_PI / 30;
        int len = i % 5 ? 3 : 7;
        int x0 = cx + (int)((r - 8) * k_sin(a)), y0 = cy - (int)((r - 8) * k_cos(a));
        int x1 = cx + (int)((r - 8 - len) * k_sin(a)), y1 = cy - (int)((r - 8 - len) * k_cos(a));
        gfx_thick_line(x0, y0, x1, y1, i % 5 ? 1 : 2, i % 5 ? 0x9098A8 : 0x303848);
    }
    rtc_time_t t;
    local_time(&t);
    gfx_text_center(cx - 30, cy + 16, 60, "RibOS", 0x8090A8, COL_NONE);
    hand(cx, cy, (t.hour % 12 + t.min / 60.0) * K_PI / 6, 30, 4, 0x202838);
    hand(cx, cy, (t.min + t.sec / 60.0) * K_PI / 30, 44, 3, 0x202838);
    hand(cx, cy, t.sec * K_PI / 30, 50, 1, 0xD02020);
    gfx_fill_circle(cx, cy, 4, 0xD02020);
}

static void dial(int cx, int cy, int r, int percent, const char *label, uint32_t needle)
{
    gfx_fill_circle(cx, cy, r, 0x101820);
    gfx_circle(cx, cy, r, 0x8090A8);
    for (int i = 0; i <= 10; i++) {                 /* a scale from -120 to +120 degrees */
        double a = (-120 + i * 24) * K_PI / 180;
        gfx_line(cx + (int)((r - 2) * k_sin(a)), cy - (int)((r - 2) * k_cos(a)), cx + (int)((r - 7) * k_sin(a)),
                 cy - (int)((r - 7) * k_cos(a)), i >= 8 ? 0xE04040 : COL_WHITE);
    }
    double a = (-120 + CLAMP(percent, 0, 100) * 240 / 100) * K_PI / 180;
    hand(cx, cy, a, r - 6, 2, needle);
    gfx_fill_circle(cx, cy, 3, 0xC0C8D4);
    char buf[16];
    ksnprintf(buf, sizeof buf, "%d%%", percent);
    gfx_text_center(cx - r, cy + r / 3, 2 * r, buf, COL_WHITE, COL_NONE);
    gfx_text_center(cx - r, cy + r + 2, 2 * r, label, 0xDDE6F2, COL_NONE);
}

static void meter_gadget(int x, int y, gadgets_t *g)
{
    panel(x, y, GW, METER_H);
    dial(x + 40, y + 44, 30, g->cpu, "CPU", 0x40E040);
    dial(x + 110, y + 50, 24, g->mem, "Memory", 0x40C0F0);
}

static void calendar_gadget(int x, int y)
{
    panel(x, y, GW, CAL_H);
    rtc_time_t t;
    local_time(&t);
    /* a page torn from a pad */
    gfx_round_alpha(x + 22, y + 12, GW - 44, CAL_H - 24, 4, COL_WHITE, 235);
    gfx_fill(x + 22, y + 12, GW - 44, 22, 0xC83A3A);
    gfx_text_center(x + 22, y + 15, GW - 44, rtc_month_names[(t.month - 1) % 12], COL_WHITE, COL_NONE);
    char day[4];
    ksnprintf(day, sizeof day, "%d", t.day);
    int dw = gfx_font_width(&font_huge, day);
    gfx_text_font(&font_huge, x + (GW - dw) / 2, y + 44, day, 0x202838);
    gfx_text_center(x + 22, y + 88, GW - 44, rtc_day_names[t.weekday % 7], 0x505868, COL_NONE);
}

static void paint(window_t *w)
{
    gadgets_t *g = w->data;
    clock_gadget(0, 0);
    meter_gadget(0, CLOCK_H + GAP, g);
    calendar_gadget(0, CLOCK_H + GAP + METER_H + GAP);
}

static void tick(window_t *w)
{
    gadgets_t *g = w->data;
    uint32_t now = timer_ms();
    if (now - g->last_ms >= 1000) {
        uint32_t idle = idle_ms - g->last_idle, span = now - g->last_ms;
        g->cpu = g->last_ms ? CLAMP(100 - (int)(idle * 100 / MAX(span, 1u)), 0, 100) : 0;
        g->last_idle = idle_ms;
        g->last_ms = now;
        size_t total, used;
        mm_stats(&total, &used, NULL);
        g->mem = total ? (int)(used * 100 / total) : 0;
    }
    rtc_time_t t;
    local_time(&t);
    if (t.sec != g->last_sec) {
        g->last_sec = t.sec;
        wm_invalidate();
    }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    if (ev == EV_DOWN && (buttons & MOUSE_RIGHT))
        wm_popup_menu(w, &gadget_menu, w->cx + x, w->cy + y);
    else if (ev == EV_DOWN)
        wm_drag_window(w);
}

static void command(window_t *w, int cmd)
{
    if (cmd == CMD_CLOSE)
        wm_close(w);
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *gadgets_launch(const char *arg)
{
    for (int i = 0; i < wm_count(); i++)            /* only one set */
        if (wm_get(i)->app && !strcmp(wm_get(i)->app->file, "GADGETS.EXE"))
            return wm_get(i);
    window_t *w = wm_create("Desktop Gadgets", ICON_GADGETS);
    if (!w)
        return NULL;
    gadgets_t *g = kzalloc(sizeof *g);
    w->data = g;
    w->frameless = true;
    w->on_desktop = true;
    w->no_taskbar = true;
    w->resizable = false;
    w->bg = COL_NONE;
    w->on_paint = paint;
    w->on_tick = tick;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_destroy = destroy;
    g->last_sec = -1;
    wm_set_client_size(w, GW, CLOCK_H + METER_H + CAL_H + 2 * GAP);
    wm_move(w, scr_w - GW - 16, 16);
    return w;
}
