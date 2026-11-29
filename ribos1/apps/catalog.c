/* RibOS - App Catalog: every program on the computer in one place, in the
 * RibOS 10 style. Categories down the left, a card for each program on the
 * right, and a page for each with Open and Pin to taskbar. It lists the
 * built-in programs and the .exe files kept in Program Files. Typing filters
 * the list by name. */
#include "apps.h"
#include "fs.h"

#define NAV_W 190
#define CARD_W 220
#define CARD_H 72
#define GAP 12
#define MAX_ENTRIES 96

enum { C_ALL, C_WORK, C_GAMES, C_NET, C_MEDIA, C_SYSTEM, C_WINDOWS, C_COUNT };
static const char *const cat_names[C_COUNT] = {
    "All apps", "Productivity", "Games", "Internet", "Photos & media", "System tools", "Windows programs",
};

/* which category each built-in program goes in */
static const struct { const char *file; int cat; } cats[] = {
    { "NOTEPAD.EXE", C_WORK }, { "WORDPAD.EXE", C_WORK }, { "CALC.EXE", C_WORK }, { "CALENDAR.EXE", C_WORK },
    { "STICKY.EXE", C_WORK }, { "CLOCK.EXE", C_WORK }, { "PATIENCE.EXE", C_GAMES }, { "MINES.EXE", C_GAMES },
    { "REVERSI.EXE", C_GAMES }, { "BLOCKS.EXE", C_GAMES }, { "SUDOKU.EXE", C_GAMES }, { "IEXPLORE.EXE", C_NET },
    { "NETWORK.EXE", C_NET }, { "PAINT.EXE", C_MEDIA }, { "PHOTOS.EXE", C_MEDIA }, { "SNIP.EXE", C_MEDIA },
    { "MEDIAPLAYER.EXE", C_MEDIA },
};

typedef struct {
    char name[48];
    char desc[96];
    char path[FS_PATH_MAX];     /* a program file, or "" for a built-in */
    const app_t *app;
    int icon, cat;
} entry_t;

typedef struct {
    entry_t *e;
    int n;
    int cat;
    int shown[MAX_ENTRIES], nshown;
    int top;                    /* first visible row of cards */
    int detail;                 /* the entry whose page is open, or -1 */
    char filter[32];
    int pressed;
} cat_t;

static int category_of(const app_t *a)
{
    for (unsigned i = 0; i < ARRAY_SIZE(cats); i++)
        if (!strcasecmp(cats[i].file, a->file))
            return cats[i].cat;
    return C_SYSTEM;
}

static void add_programs(cat_t *c, const char *dir, const char *what, const char *suffix)
{
    file_t *list[48];
    int n = fs_list(dir, list, ARRAY_SIZE(list), false);
    for (int i = 0; i < n && c->n < MAX_ENTRIES; i++) {
        const char *base = fs_basename(list[i]->name);
        const char *dot = strrchr(base, '.');
        if (list[i]->dir || !dot || strcasecmp(dot, ".exe"))
            continue;
        entry_t *e = &c->e[c->n++];
        int len = MIN((int)(dot - base), (int)sizeof e->name - 1);
        memcpy(e->name, base, len);
        e->name[len] = 0;
        strlcat(e->name, suffix, sizeof e->name);
        strlcpy(e->path, list[i]->name, sizeof e->path);
        ksnprintf(e->desc, sizeof e->desc, "%s, %u KB", what, (unsigned)((list[i]->size + 1023) / 1024));
        e->icon = app_file_icon(e->path);
        e->cat = C_WINDOWS;
    }
}

static void build(cat_t *c)
{
    c->n = 0;
    for (int i = 0; i < app_count && c->n < MAX_ENTRIES; i++) {
        entry_t *e = &c->e[c->n++];
        memset(e, 0, sizeof *e);
        strlcpy(e->name, app_table[i].name, sizeof e->name);
        strlcpy(e->desc, app_table[i].description, sizeof e->desc);
        e->app = &app_table[i];
        e->icon = app_table[i].icon;
        e->cat = category_of(e->app);
    }
    add_programs(c, "Program Files/Windows Samples", "An ARM64 Windows program", "");
    add_programs(c, "Program Files (x64)/Windows Samples", "An x64 Windows program, interpreted", " (x64)");
    add_programs(c, "Program Files/RibOS Samples", "A RibOS program", "");
}

static bool matches(const char *name, const char *filter)
{
    size_t n = strlen(filter);
    if (!n)
        return true;
    for (const char *p = name; *p; p++)
        if (!strncasecmp(p, filter, n))
            return true;
    return false;
}

static void refilter(cat_t *c)
{
    c->nshown = 0;
    for (int i = 0; i < c->n; i++)
        if ((c->cat == C_ALL || c->e[i].cat == c->cat) && matches(c->e[i].name, c->filter))
            c->shown[c->nshown++] = i;
    c->top = 0;
}

/* ---- layout ---------------------------------------------------------------------------- */

static int cols(window_t *w) { return MAX((w->cw - NAV_W - 2 * GAP) / (CARD_W + GAP), 1); }
static int grid_y(void) { return 84; }
static int vis_rows(window_t *w) { return MAX((w->ch - grid_y() - GAP) / (CARD_H + GAP), 1); }
static void card_pos(window_t *w, int slot, int *x, int *y)
{
    *x = NAV_W + GAP + (slot % cols(w)) * (CARD_W + GAP);
    *y = grid_y() + (slot / cols(w)) * (CARD_H + GAP);
}

static void flat_button(int x, int y, int bw, const char *label, bool down, bool accent)
{
    uint32_t bg = accent ? (down ? 0x005A9E : theme.accent) : (down ? 0xB0B0B0 : 0xCCCCCC);
    gfx_fill(x, y, bw, 32, bg);
    gfx_text_center(x, y + (32 - FONT_H) / 2, bw, label, accent ? COL_WHITE : COL_BLACK, COL_NONE);
}

static void paint_nav(window_t *w)
{
    cat_t *c = w->data;
    gfx_fill(0, 0, NAV_W, w->ch, 0xF2F2F2);
    gfx_text_bold(16, 18, "App Catalog", COL_BLACK);
    for (int i = 0; i < C_COUNT; i++) {
        int y = 56 + i * 34;
        if (i == c->cat && c->detail < 0) {
            gfx_fill(0, y, NAV_W, 34, 0xDADADA);
            gfx_fill(0, y + 7, 4, 20, theme.accent);
        }
        gfx_text(18, y + (34 - FONT_H) / 2, cat_names[i], COL_BLACK, COL_NONE);
    }
    char count[40];
    ksnprintf(count, sizeof count, "%d programs", c->n);
    gfx_text(18, w->ch - 30, count, COL_GRAY, COL_NONE);
}

static void paint_grid(window_t *w)
{
    cat_t *c = w->data;
    int x0 = NAV_W + GAP;
    gfx_text_font(&font_large, x0, 16, cat_names[c->cat], COL_BLACK);
    /* the search box */
    int sw = MIN(260, w->cw - x0 - GAP), sx = w->cw - GAP - sw;
    if (sx > x0 + 200) {
        gfx_rect(sx, 18, sw, 28, 0x999999);
        if (c->filter[0])
            gfx_text(sx + 8, 18 + (28 - FONT_H) / 2, c->filter, COL_BLACK, COL_NONE);
        else
            gfx_text(sx + 8, 18 + (28 - FONT_H) / 2, "Type to search", COL_GRAY, COL_NONE);
    }
    if (!c->nshown) {
        gfx_text(x0, grid_y(), "No programs match.", COL_GRAY, COL_NONE);
        return;
    }
    int per = cols(w);
    for (int slot = 0; slot < vis_rows(w) * per; slot++) {
        int k = c->top * per + slot;
        if (k >= c->nshown)
            break;
        entry_t *e = &c->e[c->shown[k]];
        int x, y;
        card_pos(w, slot, &x, &y);
        gfx_fill(x, y, CARD_W, CARD_H, 0xF4F4F4);
        gfx_rect(x, y, CARD_W, CARD_H, 0xDDDDDD);
        icon_draw(e->icon, x + 12, y + (CARD_H - 32) / 2);
        gfx_set_view(w->cx + x + 54, w->cy + y, CARD_W - 62, CARD_H);
        gfx_text_ellipsis(0, 14, CARD_W - 62, e->name, true, COL_BLACK);
        gfx_text_ellipsis(0, 14 + FONT_H + 4, CARD_W - 62, e->desc, false, COL_DARKGRAY);
        if (e->app && taskbar_is_pinned(e->app))
            gfx_text(0, 14 + 2 * (FONT_H + 4), "Pinned", theme.accent, COL_NONE);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
    int total_rows = (c->nshown + per - 1) / per;
    if (total_rows > vis_rows(w))
        ui_scrollbar(w->cw - SCROLLBAR_W, grid_y(), w->ch - grid_y(), total_rows, vis_rows(w), c->top);
}

static void paint_detail(window_t *w)
{
    cat_t *c = w->data;
    entry_t *e = &c->e[c->detail];
    int x0 = NAV_W + 28;
    gfx_text(x0, 16, "< Back", theme.accent, COL_NONE);
    gfx_fill(x0, 48, 96, 96, 0xF0F0F0);
    icon_draw(e->icon, x0 + 32, 80);
    gfx_text_font(&font_large, x0 + 116, 52, e->name, COL_BLACK);
    gfx_text(x0 + 116, 92, cat_names[e->cat], theme.accent, COL_NONE);
    gfx_set_view(w->cx + x0 + 116, w->cy + 116, w->cw - x0 - 140, FONT_H + 4);
    gfx_text_ellipsis(0, 0, w->cw - x0 - 140, e->desc, false, COL_DARKGRAY);
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    flat_button(x0, 168, 120, "Open", c->pressed == 1, true);
    if (e->app)
        flat_button(x0 + 132, 168, 170, taskbar_is_pinned(e->app) ? "Unpin from taskbar" : "Pin to taskbar",
                    c->pressed == 2, false);
    int y = 228;
    gfx_text_bold(x0, y, "Details", COL_BLACK);
    char line[FS_PATH_MAX + 32];
    y += FONT_H + 10;
    if (e->app) {
        ksnprintf(line, sizeof line, "Program file:  %s (built into RibOS)", e->app->file);
        gfx_text(x0, y, line, COL_BLACK, COL_NONE);
        y += FONT_H + 6;
        gfx_text(x0, y, e->app->single ? "Runs one copy at a time" : "Can run several copies at once", COL_BLACK,
                 COL_NONE);
    } else {
        ksnprintf(line, sizeof line, "Program file:  C:\\%s", e->path);
        for (char *p = line; *p; p++)
            if (*p == '/')
                *p = '\\';
        gfx_text(x0, y, line, COL_BLACK, COL_NONE);
        y += FONT_H + 6;
        gfx_text(x0, y, "Start it from here, from Explorer, or by typing its name in Command Prompt.", COL_BLACK,
                 COL_NONE);
    }
}

static void paint(window_t *w)
{
    cat_t *c = w->data;
    gfx_fill(0, 0, w->cw, w->ch, COL_WHITE);
    paint_nav(w);
    if (c->detail >= 0)
        paint_detail(w);
    else
        paint_grid(w);
}

/* ---- input ----------------------------------------------------------------------------- */

static void open_entry(entry_t *e)
{
    if (e->app)
        app_run(e->app->file, NULL);
    else
        app_open_file(e->path);
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    cat_t *c = w->data;
    int x0 = NAV_W + 28;
    if (ev == EV_UP) {
        int was = c->pressed;
        c->pressed = 0;
        if (c->detail < 0 || !was)
            return;
        entry_t *e = &c->e[c->detail];
        if (was == 1 && x >= x0 && x < x0 + 120 && y >= 168 && y < 200)
            open_entry(e);
        else if (was == 2 && e->app && x >= x0 + 132 && x < x0 + 302 && y >= 168 && y < 200)
            taskbar_pin(e->app, !taskbar_is_pinned(e->app));
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (x < NAV_W) {
        int i = (y - 56) / 34;
        if (y >= 56 && i < C_COUNT) {
            c->cat = i;
            c->detail = -1;
            refilter(c);
        }
        return;
    }
    if (c->detail >= 0) {
        if (y < 40 && x < x0 + 80)
            c->detail = -1;
        else if (y >= 168 && y < 200 && x >= x0 && x < x0 + 120)
            c->pressed = 1;
        else if (y >= 168 && y < 200 && x >= x0 + 132 && x < x0 + 302)
            c->pressed = 2;
        return;
    }
    int per = cols(w), total_rows = (c->nshown + per - 1) / per;
    if (total_rows > vis_rows(w)) {
        int s = ui_scrollbar_click(x, y, w->cw - SCROLLBAR_W, grid_y(), w->ch - grid_y(), total_rows, vis_rows(w),
                                   c->top);
        if (s >= 0) {
            c->top = s;
            return;
        }
    }
    for (int slot = 0; slot < vis_rows(w) * per; slot++) {
        int k = c->top * per + slot, cx, cy;
        if (k >= c->nshown)
            break;
        card_pos(w, slot, &cx, &cy);
        if (x >= cx && x < cx + CARD_W && y >= cy && y < cy + CARD_H) {
            if (ev == EV_DBLCLICK)
                open_entry(&c->e[c->shown[k]]);
            else
                c->detail = c->shown[k];
            return;
        }
    }
}

static void key(window_t *w, int k, int mods)
{
    cat_t *c = w->data;
    if (mods & (MOD_CTRL | MOD_ALT))
        return;
    if (c->detail >= 0) {
        if (k == KEY_ESC || k == KEY_BACKSPACE)
            c->detail = -1;
        else if (k == KEY_ENTER)
            open_entry(&c->e[c->detail]);
        return;
    }
    size_t len = strlen(c->filter);
    int per = cols(w), total_rows = (c->nshown + per - 1) / per;
    if (k == KEY_BACKSPACE && len) {
        c->filter[len - 1] = 0;
    } else if (k == KEY_ESC) {
        c->filter[0] = 0;
    } else if (k == KEY_DOWN || k == KEY_PGDN) {
        c->top = MIN(c->top + 1, MAX(total_rows - vis_rows(w), 0));
        return;
    } else if (k == KEY_UP || k == KEY_PGUP) {
        c->top = MAX(c->top - 1, 0);
        return;
    } else if (k == KEY_ENTER) {
        if (c->nshown)
            c->detail = c->shown[0];
        return;
    } else if (k >= 32 && k < 127 && len < sizeof c->filter - 1) {
        c->filter[len] = k;
        c->filter[len + 1] = 0;
    } else {
        return;
    }
    refilter(c);
}

static void destroy(window_t *w)
{
    cat_t *c = w->data;
    kfree(c->e);
    kfree(c);
}

window_t *catalog_launch(const char *arg)
{
    window_t *w = wm_create("App Catalog", ICON_PROGRAMS);
    if (!w)
        return NULL;
    cat_t *c = kzalloc(sizeof *c);
    c->e = kzalloc(sizeof(entry_t) * MAX_ENTRIES);
    c->detail = -1;
    build(c);
    refilter(c);
    w->data = c;
    w->bg = COL_WHITE;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, MIN(NAV_W + 3 * (CARD_W + GAP) + GAP, scr_w - 40), MIN(470, wm_work_h() - 60));
    return w;
}
