/* RibOS - Calendar: a month at a time, today marked, and events kept in
 * Documents\Calendar.txt (one per line: "2026-11-29<tab>Dentist at 3").
 * Click a day to see its events; Add event, or Delete the one selected.
 * Page Up and Page Down change the month; Home goes back to today. */
#include "apps.h"
#include "fs.h"

#define CAL_FILE "Documents/Calendar.txt"
#define MAX_EVENTS 256
#define SIDE_W 210
#define CELL_W 58
#define CELL_H 52
#define HEAD_H 64

typedef struct { int y, m, d; char text[80]; } event_t;

typedef struct {
    int year, month;                /* the month shown */
    int sel_d;                      /* the day chosen in it */
    int sel_ev;                     /* an event in the side panel, or -1 */
    event_t ev[MAX_EVENTS];
    int nev;
    int pressed;
} cal_t;

static const char *const day_short[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

static int days_in(int y, int m)
{
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : d[m - 1];
}

/* 0 = Sunday */
static int weekday(int y, int m, int d)
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3)
        y--;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static void load(cal_t *c)
{
    c->nev = 0;
    file_t *f = fs_find(CAL_FILE);
    if (!f || !f->data)
        return;
    const char *p = (const char *)f->data, *end = p + f->size;
    while (p < end && c->nev < MAX_EVENTS) {
        const char *nl = memchr(p, '\n', end - p);
        if (!nl)
            nl = end;
        char line[128];
        int n = MIN((int)(nl - p), (int)sizeof line - 1);
        memcpy(line, p, n);
        line[n] = 0;
        p = nl + 1;
        if (n < 12 || line[4] != '-' || line[7] != '-' || line[10] != '\t')
            continue;
        event_t *e = &c->ev[c->nev++];
        e->y = atoi(line);
        e->m = atoi(line + 5);
        e->d = atoi(line + 8);
        strlcpy(e->text, line + 11, sizeof e->text);
    }
}

static void save(cal_t *c)
{
    char *buf = kmalloc(MAX_EVENTS * 100 + 1);
    if (!buf)
        return;
    int n = 0;
    for (int i = 0; i < c->nev; i++)
        n += ksnprintf(buf + n, MAX_EVENTS * 100 - n, "%04d-%02d-%02d\t%s\n", c->ev[i].y, c->ev[i].m, c->ev[i].d,
                       c->ev[i].text);
    if (!fs_is_dir("Documents"))
        fs_mkdir("Documents");
    fs_write(CAL_FILE, buf, n);
    kfree(buf);
}

static int events_on(cal_t *c, int y, int m, int d, int *idx, int max)
{
    int n = 0;
    for (int i = 0; i < c->nev; i++)
        if (c->ev[i].y == y && c->ev[i].m == m && c->ev[i].d == d) {
            if (idx && n < max)
                idx[n] = i;
            n++;
        }
    return n;
}

static void grid_origin(window_t *w, int *gx, int *gy) { *gx = 12; *gy = HEAD_H + 22; }

static void paint(window_t *w)
{
    cal_t *c = w->data;
    rtc_time_t now;
    local_time(&now);
    gfx_fill(0, 0, w->cw, w->ch, COL_WHITE);
    char buf[64];
    ksnprintf(buf, sizeof buf, "%s %d", rtc_month_names[c->month - 1], c->year);
    gfx_text_font(&font_large, 16, 18, buf, COL_BLACK);
    /* the arrows and Today */
    int bx = 7 * CELL_W + 12 - 150;
    ui_button(bx, 18, 32, 26, "<", c->pressed == 1, false);
    ui_button(bx + 36, 18, 32, 26, ">", c->pressed == 2, false);
    ui_button(bx + 72, 18, 66, 26, "Today", c->pressed == 3, false);
    int gx, gy;
    grid_origin(w, &gx, &gy);
    for (int i = 0; i < 7; i++)
        gfx_text(gx + i * CELL_W + 6, gy - 18, day_short[i], 0x606060, COL_NONE);
    int first = weekday(c->year, c->month, 1), dim = days_in(c->year, c->month);
    for (int cell = 0; cell < 42; cell++) {
        int r = cell / 7, col = cell % 7, d = cell - first + 1;
        int x = gx + col * CELL_W, y = gy + r * CELL_H;
        gfx_rect(x, y, CELL_W + 1, CELL_H + 1, 0xE0E0E0);
        if (d < 1 || d > dim)
            continue;
        bool today = d == now.day && c->month == now.month && c->year == now.year;
        if (d == c->sel_d)
            gfx_fill(x + 1, y + 1, CELL_W - 1, CELL_H - 1, 0xCCE4F7);
        if (today) {
            gfx_fill(x + 1, y + 1, CELL_W - 1, 4, theme.highlight);
        }
        ksnprintf(buf, sizeof buf, "%d", d);
        if (today)
            gfx_text_bold(x + 6, y + 8, buf, theme.highlight);
        else
            gfx_text(x + 6, y + 8, buf, col == 0 || col == 6 ? 0x707070 : COL_BLACK, COL_NONE);
        int idx[3], n = events_on(c, c->year, c->month, d, idx, 3);
        for (int k = 0; k < MIN(n, 2); k++) {
            gfx_fill(x + 4, y + 26 + k * 12, CELL_W - 8, 11, k == 0 ? 0x0078D7 : 0x8764B8);
            gfx_set_view(w->cx + x + 6, w->cy + y + 25 + k * 12, CELL_W - 12, 12);
            gfx_text(0, -2, c->ev[idx[k]].text, COL_WHITE, COL_NONE);
            gfx_set_view(w->cx, w->cy, w->cw, w->ch);
        }
        if (n > 2) {
            ksnprintf(buf, sizeof buf, "+%d", n - 2);
            gfx_text(x + CELL_W - 22, y + 6, buf, 0x606060, COL_NONE);
        }
    }
    /* the side panel: the chosen day */
    int sx = gx + 7 * CELL_W + 14, sw = w->cw - sx - 10;
    gfx_fill(sx - 6, 0, 1, w->ch, 0xE0E0E0);
    int wd = weekday(c->year, c->month, c->sel_d);
    ksnprintf(buf, sizeof buf, "%s, %s %d", rtc_day_names[wd], rtc_month_names[c->month - 1], c->sel_d);
    gfx_text_bold(sx, 22, buf, COL_BLACK);
    int idx[16], n = events_on(c, c->year, c->month, c->sel_d, idx, 16);
    if (!n)
        gfx_text(sx, 50, "No events", 0x808080, COL_NONE);
    for (int k = 0; k < MIN(n, 12); k++) {
        int y = 46 + k * 26;
        if (idx[k] == c->sel_ev)
            gfx_fill(sx - 2, y - 3, sw + 4, 24, 0xCCE4F7);
        gfx_fill(sx, y, 4, 18, 0x0078D7);
        gfx_set_view(w->cx + sx + 10, w->cy + y, sw - 10, 18);
        gfx_text_ellipsis(0, 1, sw - 10, c->ev[idx[k]].text, false, COL_BLACK);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
    ui_button(sx, w->ch - 70, sw, 28, "Add event...", c->pressed == 4, true);
    if (c->sel_ev >= 0)
        ui_button(sx, w->ch - 36, sw, 28, "Delete event", c->pressed == 5, false);
    else
        ui_button_disabled(sx, w->ch - 36, sw, 28, "Delete event");
}

static void move_month(cal_t *c, int delta)
{
    c->month += delta;
    while (c->month < 1) c->month += 12, c->year--;
    while (c->month > 12) c->month -= 12, c->year++;
    c->sel_d = MIN(c->sel_d, days_in(c->year, c->month));
    c->sel_ev = -1;
}

static void today(cal_t *c)
{
    rtc_time_t now;
    local_time(&now);
    c->year = now.year;
    c->month = now.month;
    c->sel_d = now.day;
    c->sel_ev = -1;
}

static void added(void *ctx, bool ok, const char *text)
{
    window_t *w = ctx;
    if (!wm_is_window(w))
        return;
    cal_t *c = w->data;
    if (!ok || !text[0] || c->nev >= MAX_EVENTS)
        return;
    event_t *e = &c->ev[c->nev++];
    e->y = c->year;
    e->m = c->month;
    e->d = c->sel_d;
    strlcpy(e->text, text, sizeof e->text);
    for (char *p = e->text; *p; p++)
        if (*p == '\t' || *p == '\n')
            *p = ' ';
    save(c);
    wm_invalidate();
}

static void delete_sel(cal_t *c)
{
    if (c->sel_ev < 0 || c->sel_ev >= c->nev)
        return;
    memmove(&c->ev[c->sel_ev], &c->ev[c->sel_ev + 1], (c->nev - c->sel_ev - 1) * sizeof(event_t));
    c->nev--;
    c->sel_ev = -1;
    save(c);
}

static int button_at(window_t *w, int x, int y)
{
    int bx = 7 * CELL_W + 12 - 150, gx, gy;
    grid_origin(w, &gx, &gy);
    int sx = gx + 7 * CELL_W + 14, sw = w->cw - sx - 10;
    if (ui_hit(x, y, bx, 18, 32, 26)) return 1;
    if (ui_hit(x, y, bx + 36, 18, 32, 26)) return 2;
    if (ui_hit(x, y, bx + 72, 18, 66, 26)) return 3;
    if (ui_hit(x, y, sx, w->ch - 70, sw, 28)) return 4;
    if (ui_hit(x, y, sx, w->ch - 36, sw, 28)) return 5;
    return 0;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    cal_t *c = w->data;
    if (ev == EV_DOWN || ev == EV_DBLCLICK) {
        c->pressed = button_at(w, x, y);
        int gx, gy;
        grid_origin(w, &gx, &gy);
        int col = (x - gx) / CELL_W, row = (y - gy) / CELL_H;
        if (!c->pressed && x >= gx && y >= gy && col < 7 && row < 6) {
            int d = row * 7 + col - weekday(c->year, c->month, 1) + 1;
            if (d >= 1 && d <= days_in(c->year, c->month)) {
                c->sel_d = d;
                c->sel_ev = -1;
                if (ev == EV_DBLCLICK)
                    wm_prompt("Add Event", "What's happening?", "", added, w);
            }
        }
        int sx = gx + 7 * CELL_W + 14;
        if (!c->pressed && x >= sx && y >= 43) {
            int idx[16], n = events_on(c, c->year, c->month, c->sel_d, idx, 16), k = (y - 43) / 26;
            c->sel_ev = k < n && k < 12 ? idx[k] : -1;
        }
        wm_invalidate();
    } else if (ev == EV_UP) {
        int was = c->pressed;
        c->pressed = 0;
        if (was && button_at(w, x, y) == was) {
            if (was == 1) move_month(c, -1);
            if (was == 2) move_month(c, 1);
            if (was == 3) today(c);
            if (was == 4) wm_prompt("Add Event", "What's happening?", "", added, w);
            if (was == 5) delete_sel(c);
        }
        wm_invalidate();
    }
}

static void key(window_t *w, int k, int mods)
{
    cal_t *c = w->data;
    int dim = days_in(c->year, c->month);
    switch (k) {
    case KEY_PGUP: move_month(c, -1); break;
    case KEY_PGDN: move_month(c, 1); break;
    case KEY_HOME: today(c); break;
    case KEY_LEFT: if (c->sel_d > 1) c->sel_d--; else { move_month(c, -1); c->sel_d = days_in(c->year, c->month); } break;
    case KEY_RIGHT: if (c->sel_d < dim) c->sel_d++; else { move_month(c, 1); c->sel_d = 1; } break;
    case KEY_UP: if (c->sel_d > 7) c->sel_d -= 7; break;
    case KEY_DOWN: if (c->sel_d + 7 <= dim) c->sel_d += 7; break;
    case KEY_DELETE: delete_sel(c); break;
    case KEY_ENTER: wm_prompt("Add Event", "What's happening?", "", added, w); break;
    default: return;
    }
    c->sel_ev = k == KEY_DELETE ? -1 : c->sel_ev;
    wm_invalidate();
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *calendar_launch(const char *arg)
{
    window_t *w = wm_create("Calendar", ICON_DATETIME);
    if (!w)
        return NULL;
    cal_t *c = kzalloc(sizeof *c);
    if (!c) {
        wm_close(w);
        return NULL;
    }
    w->data = c;
    c->sel_ev = -1;
    today(c);
    load(c);
    w->bg = COL_WHITE;
    w->resizable = false;
    w->no_maximize = true;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 12 + 7 * CELL_W + 14 + SIDE_W, HEAD_H + 22 + 6 * CELL_H + 12);
    wm_center(w);
    return w;
}
