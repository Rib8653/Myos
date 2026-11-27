/* RibOS - Clock. Its icon keeps ticking while it is minimized. */
#include "apps.h"

typedef struct { int last_sec; } clock_t_;

static void hand(int cx, int cy, double frac, int len, int thick, uint32_t c)
{
    double a = frac * 2 * K_PI;
    gfx_thick_line(cx, cy, cx + (int)(len * k_sin(a)), cy - (int)(len * k_cos(a)), thick, c);
}

static void face(int cx, int cy, int r, const rtc_time_t *t, bool small)
{
    gfx_fill_circle(cx, cy, r, COL_WHITE);
    gfx_circle(cx, cy, r, COL_BLACK);
    gfx_circle(cx, cy, r - 1, COL_BLACK);
    for (int i = 0; i < 60; i++) {
        double a = i * K_PI / 30;
        int px = cx + (int)((r - (small ? 3 : 8)) * k_sin(a)), py = cy - (int)((r - (small ? 3 : 8)) * k_cos(a));
        if (i % 5 == 0)
            gfx_fill(px - (small ? 0 : 2), py - (small ? 0 : 2), small ? 1 : 5, small ? 1 : 5, COL_BLACK);
        else if (!small)
            gfx_pixel(px, py, COL_DARKGRAY);
    }
    double h = ((t->hour % 12) + t->min / 60.0) / 12.0, m = (t->min + t->sec / 60.0) / 60.0;
    hand(cx, cy, h, r * 50 / 100, small ? 2 : 6, COL_BLACK);
    hand(cx, cy, m, r * 75 / 100, small ? 1 : 4, COL_BLACK);
    if (!small)
        hand(cx, cy, t->sec / 60.0, r * 85 / 100, 1, COL_RED);
    gfx_fill_circle(cx, cy, small ? 1 : 4, COL_BLACK);
}

static void paint(window_t *w)
{
    rtc_time_t t;
    rtc_read(&t);
    int r = MIN(w->cw, w->ch - 48) / 2 - 10;
    if (r > 12)
        face(w->cw / 2, (w->ch - 40) / 2, r, &t, false);
    char buf[48];
    ksnprintf(buf, sizeof buf, "%02d:%02d:%02d", t.hour, t.min, t.sec);
    gfx_text_center(0, w->ch - 40, w->cw, buf, COL_BLACK, COL_NONE);
    ksnprintf(buf, sizeof buf, "%s %d %s %d", rtc_day_names[t.weekday], t.day, rtc_month_names[t.month - 1], t.year);
    gfx_text_center(0, w->ch - 22, w->cw, buf, COL_DARKGRAY, COL_NONE);
}

static void icon_paint(window_t *w, int x, int y)
{
    rtc_time_t t;
    rtc_read(&t);
    face(x + 16, y + 16, 15, &t, true);
}

static void tick(window_t *w)
{
    clock_t_ *c = w->data;
    rtc_time_t t;
    rtc_read(&t);
    if (t.sec != c->last_sec) {
        c->last_sec = t.sec;
        wm_invalidate();
    }
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *clock_launch(const char *arg)
{
    window_t *w = wm_create("Clock", ICON_CLOCK);
    if (!w)
        return NULL;
    w->data = kzalloc(sizeof(clock_t_));
    w->on_paint = paint;
    w->on_tick = tick;
    w->on_icon_paint = icon_paint;
    w->on_destroy = destroy;
    wm_set_client_size(w, 240, 270);
    wm_move(w, scr_w - 280, 40);
    return w;
}
