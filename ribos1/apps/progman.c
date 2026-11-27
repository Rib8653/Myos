/* RibOS - Program Manager: program groups you start things from.
 * The groups are small windows inside Program Manager's own window: you can
 * move them by their title bars, shrink them to group icons and enlarge
 * them. Closing Program Manager ends the RibOS session. */
#include "apps.h"
#include "fs.h"

enum { CMD_OPEN = 1, CMD_RUN, CMD_EXIT, CMD_CASCADE, CMD_TILE, CMD_ARRANGE, CMD_ABOUT, CMD_GROUP0 };

static const menu_item_t file_items[] = {
    { "Open", CMD_OPEN }, { "Run...", CMD_RUN }, { "-", 0 }, { "Exit RibOS...", CMD_EXIT },
};
static const menu_item_t window_items[] = {
    { "Cascade", CMD_CASCADE }, { "Tile", CMD_TILE }, { "Arrange Icons", CMD_ARRANGE }, { "-", 0 },
    { "Main", CMD_GROUP0 }, { "Accessories", CMD_GROUP0 + 1 }, { "Games", CMD_GROUP0 + 2 },
};
static const menu_item_t help_items[] = { { "About RibOS...", CMD_ABOUT } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Window", window_items), MENU("Help", help_items) };

typedef struct { const char *name; const char *const *items; int count; } group_def_t;
static const char *const main_items[] = {
    "FILEMAN.EXE", "CONTROL.EXE", "TERMINAL.EXE", "NETWORK.EXE", "SYSTEM.EXE", "README.TXT",
};
static const char *const acc_items[] = { "NOTEPAD.EXE", "PAINT.EXE", "CALC.EXE", "CLOCK.EXE" };
static const char *const game_items[] = { "PATIENCE.EXE", "MINES.EXE", "REVERSI.EXE" };
static const group_def_t group_defs[] = {
    { "Main", main_items, ARRAY_SIZE(main_items) },
    { "Accessories", acc_items, ARRAY_SIZE(acc_items) },
    { "Games", game_items, ARRAY_SIZE(game_items) },
};
#define NGROUPS 3

#define GT 18           /* group title height */
#define CELL_W 88
#define CELL_H 72

typedef struct {
    int x, y, w, h;     /* inside Program Manager's client area */
    bool minimized, maximized;
    int sel, slot;
} group_t;

typedef struct {
    group_t g[NGROUPS];
    int order[NGROUPS];         /* bottom to top */
    int drag, dsx, dsy, dox, doy;
} progman_t;

static int top_group(progman_t *p) { return p->order[NGROUPS - 1]; }

static void raise_group(progman_t *p, int gi)
{
    int k = 0;
    while (p->order[k] != gi)
        k++;
    for (; k < NGROUPS - 1; k++)
        p->order[k] = p->order[k + 1];
    p->order[NGROUPS - 1] = gi;
}

static void item_info(const char *file, const char **label, int *icon)
{
    const app_t *a = app_find(file);
    if (a) {
        *label = a->name;
        *icon = a->icon;
    } else {
        *label = "Read Me";
        *icon = ICON_README;
    }
}

static void group_rect(window_t *w, group_t *g, int *x, int *y, int *gw, int *gh)
{
    if (g->maximized) {
        *x = 0;
        *y = 0;
        *gw = w->cw;
        *gh = w->ch;
    } else {
        *x = g->x;
        *y = g->y;
        *gw = g->w;
        *gh = g->h;
    }
}

static void icon_slot_xy(window_t *w, int slot, int *x, int *y)
{
    *x = 4 + slot * CELL_W;
    *y = w->ch - CELL_H;
}

static int cols_of(int gw) { return MAX((gw - 8) / CELL_W, 1); }

static void draw_group(window_t *w, progman_t *p, int gi)
{
    group_t *g = &p->g[gi];
    const group_def_t *d = &group_defs[gi];
    bool active = gi == top_group(p) && w == wm_focused();
    int x, y, gw, gh;
    group_rect(w, g, &x, &y, &gw, &gh);
    gfx_fill(x, y, gw, gh, COL_WHITE);
    gfx_rect(x, y, gw, gh, COL_BLACK);
    gfx_rect(x + 1, y + 1, gw - 2, gh - 2, theme.border_active);
    gfx_fill(x + 2, y + 2, gw - 4, GT, active ? theme.title_active : theme.title_inactive);
    gfx_text_center(x + 2, y + 3, gw - 4 - 2 * GT, d->name, active ? theme.title_active_text : theme.title_inactive_text,
                    COL_NONE);
    /* minimize and maximize buttons */
    for (int b = 0; b < 2; b++) {
        int bx = x + gw - 2 - (2 - b) * GT;
        gfx_fill(bx, y + 2, GT, GT, theme.face);
        gfx_vline(bx, y + 2, GT, COL_BLACK);
        ui_bevel(bx + 1, y + 2, GT - 1, GT, true);
        int cx = bx + GT / 2, cy = y + 2 + GT / 2;
        for (int i = 0; i < 4; i++)
            gfx_hline(cx - i, b == 0 ? cy + 1 - i : cy - 2 + i, 2 * i + 1, COL_BLACK);
    }
    gfx_hline(x + 2, y + 2 + GT, gw - 4, COL_BLACK);

    int cols = cols_of(gw);
    gfx_set_view(w->cx + x + 3, w->cy + y + GT + 3, gw - 6, gh - GT - 5);
    for (int i = 0; i < d->count; i++) {
        const char *label;
        int icon;
        item_info(d->items[i], &label, &icon);
        int ix = 4 + (i % cols) * CELL_W, iy = 4 + (i / cols) * CELL_H;
        icon_draw(icon, ix + (CELL_W - 32) / 2, iy);
        ui_icon_label(ix + CELL_W / 2, iy + 35, CELL_W - 6, label, i == g->sel && active, COL_BLACK, COL_NONE);
    }
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
}

static void paint(window_t *w)
{
    progman_t *p = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.workspace);
    for (int k = 0; k < NGROUPS; k++) {
        int gi = p->order[k];
        group_t *g = &p->g[gi];
        if (!g->minimized)
            continue;
        int x, y;
        icon_slot_xy(w, g->slot, &x, &y);
        icon_draw(ICON_GROUP, x + (CELL_W - 32) / 2, y + 4);
        ui_icon_label(x + CELL_W / 2, y + 38, CELL_W - 6, group_defs[gi].name, false, COL_BLACK, COL_NONE);
    }
    for (int k = 0; k < NGROUPS; k++)
        if (!p->g[p->order[k]].minimized)
            draw_group(w, p, p->order[k]);
}

static int group_at(window_t *w, progman_t *p, int x, int y)
{
    for (int k = NGROUPS - 1; k >= 0; k--) {
        group_t *g = &p->g[p->order[k]];
        int gx, gy, gw, gh;
        group_rect(w, g, &gx, &gy, &gw, &gh);
        if (!g->minimized && ui_hit(x, y, gx, gy, gw, gh))
            return p->order[k];
    }
    return -1;
}

static void launch(int gi, int item)
{
    const char *f = group_defs[gi].items[item];
    if (app_find(f))
        app_run(f, NULL);
    else
        app_open_file(f);
}

static void restore_group(progman_t *p, int gi)
{
    p->g[gi].minimized = false;
    raise_group(p, gi);
}

static void minimize_group(progman_t *p, int gi)
{
    int slot = 0;
    for (bool used = true; used; slot++) {
        used = false;
        for (int k = 0; k < NGROUPS; k++)
            used |= p->g[k].minimized && p->g[k].slot == slot;
        if (!used)
            break;
    }
    p->g[gi].minimized = true;
    p->g[gi].maximized = false;
    p->g[gi].slot = slot;
    /* the next group up becomes the active one */
    for (int k = NGROUPS - 1; k >= 0; k--)
        if (!p->g[p->order[k]].minimized) {
            raise_group(p, p->order[k]);
            break;
        }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    progman_t *p = w->data;
    if (ev == EV_MOVE && p->drag >= 0) {
        group_t *g = &p->g[p->drag];
        g->x = CLAMP(p->dox + x - p->dsx, -g->w + 40, w->cw - 40);
        g->y = CLAMP(p->doy + y - p->dsy, 0, w->ch - GT);
        wm_invalidate();
        return;
    }
    if (ev == EV_UP) {
        p->drag = -1;
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int gi = group_at(w, p, x, y);
    if (gi < 0) {
        for (int k = 0; k < NGROUPS; k++) {
            int ix, iy;
            icon_slot_xy(w, p->g[k].slot, &ix, &iy);
            if (p->g[k].minimized && ui_hit(x, y, ix, iy, CELL_W, CELL_H) && ev == EV_DBLCLICK)
                restore_group(p, k);
        }
        return;
    }
    raise_group(p, gi);
    group_t *g = &p->g[gi];
    int gx, gy, gw, gh;
    group_rect(w, g, &gx, &gy, &gw, &gh);
    if (y < gy + 2 + GT) {
        int bx = gx + gw - 2 - 2 * GT;
        if (x >= bx && x < bx + GT) {
            minimize_group(p, gi);
        } else if (x >= bx + GT && x < bx + 2 * GT) {
            g->maximized = !g->maximized;
        } else if (ev == EV_DBLCLICK) {
            g->maximized = !g->maximized;
        } else if (!g->maximized) {
            p->drag = gi;
            p->dsx = x;
            p->dsy = y;
            p->dox = g->x;
            p->doy = g->y;
        }
        return;
    }
    int cols = cols_of(gw);
    int lx = x - gx - 3 - 4, ly = y - gy - GT - 3 - 4;
    if (lx < 0 || ly < 0 || lx >= cols * CELL_W)
        return;
    int i = (ly / CELL_H) * cols + lx / CELL_W;
    if (i >= group_defs[gi].count)
        return;
    g->sel = i;
    if (ev == EV_DBLCLICK)
        launch(gi, i);
}

static void key(window_t *w, int k, int mods)
{
    progman_t *p = w->data;
    int gi = top_group(p);
    group_t *g = &p->g[gi];
    if (g->minimized)
        return;
    int gx, gy, gw, gh, n = group_defs[gi].count;
    group_rect(w, g, &gx, &gy, &gw, &gh);
    int cols = cols_of(gw);
    switch (k) {
    case KEY_LEFT:  g->sel--; break;
    case KEY_RIGHT: g->sel++; break;
    case KEY_UP:    g->sel -= cols; break;
    case KEY_DOWN:  g->sel += cols; break;
    case KEY_TAB:   raise_group(p, p->order[0]); return;    /* next group */
    case KEY_ENTER: launch(gi, g->sel); return;
    }
    g->sel = CLAMP(g->sel, 0, n - 1);
}

static void run_cb(void *ctx, bool ok, const char *text)
{
    if (!ok || !text[0])
        return;
    char name[40];
    strlcpy(name, text, sizeof name);
    char *space = strchr(name, ' ');
    const char *arg = NULL;
    if (space) {
        *space = 0;
        arg = space + 1;
    }
    if (app_find(name))
        app_run(name, arg);
    else if (fs_find(name))
        app_open_file(name);
    else
        wm_message("Run", "Cannot find that program or file.");
}

static void end_cb(void *ctx, bool ok)
{
    if (ok)
        wm_end_session(false);
}

static void arrange(window_t *w, progman_t *p, bool tile)
{
    int n = 0, k = 0;
    for (int i = 0; i < NGROUPS; i++)
        n += !p->g[i].minimized;
    int area_h = w->ch - (n < NGROUPS ? CELL_H : 0);
    for (int i = 0; i < NGROUPS; i++) {
        group_t *g = &p->g[i];
        if (g->minimized)
            continue;
        g->maximized = false;
        if (tile) {
            g->x = w->cw * k / n;
            g->w = w->cw * (k + 1) / n - g->x;
            g->y = 0;
            g->h = area_h;
        } else {
            g->x = g->y = k * (GT + 4);
            g->w = w->cw * 2 / 3;
            g->h = area_h * 2 / 3;
        }
        k++;
    }
}

static void command(window_t *w, int cmd)
{
    progman_t *p = w->data;
    char msg[240];
    switch (cmd) {
    case CMD_OPEN: {
        group_t *g = &p->g[top_group(p)];
        if (!g->minimized)
            launch(top_group(p), g->sel);
        break;
    }
    case CMD_RUN:
        wm_prompt("Run", "Program or file name:", "", run_cb, NULL);
        break;
    case CMD_EXIT:
        wm_confirm("Exit RibOS", "This will end your RibOS session.", end_cb, NULL);
        break;
    case CMD_CASCADE: arrange(w, p, false); break;
    case CMD_TILE:    arrange(w, p, true); break;
    case CMD_ARRANGE: {
        int slot = 0;
        for (int i = 0; i < NGROUPS; i++)
            if (p->g[i].minimized)
                p->g[i].slot = slot++;
        break;
    }
    case CMD_ABOUT: {
        size_t total, used;
        mm_stats(&total, &used, NULL);
        ksnprintf(msg, sizeof msg,
                  "RibOS " RIBOS_VERSION " for %s\nA graphical operating system written from scratch.\n\n"
                  "Memory free: %u KB\nDisk: %s",
                  arch_name(), (unsigned)((total - used) / 1024), fs_disk_status());
        wm_message("About RibOS", msg);
        break;
    }
    default:
        if (cmd >= CMD_GROUP0 && cmd < CMD_GROUP0 + NGROUPS)
            restore_group(p, cmd - CMD_GROUP0);
    }
}

static bool on_close(window_t *w)
{
    wm_confirm("Exit RibOS", "This will end your RibOS session.", end_cb, NULL);
    return false;
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *progman_launch(const char *arg)
{
    window_t *w = wm_create("Program Manager", ICON_PROGMAN);
    if (!w)
        return NULL;
    progman_t *p = kzalloc(sizeof *p);
    p->drag = -1;
    for (int i = 0; i < NGROUPS; i++)
        p->order[i] = i;
    w->data = p;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->min_w = 300;
    w->min_h = 160;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_command = command;
    w->on_close = on_close;
    w->on_destroy = destroy;
    wm_move(w, 40, 24);
    wm_set_client_size(w, MIN(620, scr_w - 80), MIN(380, scr_h - 140));
    /* Main and Accessories open side by side, Games as an icon */
    int half = w->cw / 2;
    p->g[0] = (group_t){ 8, 8, half - 12, 2 * CELL_H + GT + 14, false, false, 0, 0 };
    p->g[1] = (group_t){ half + 4, 8, w->cw - half - 12, 2 * CELL_H + GT + 14, false, false, 0, 0 };
    p->g[2] = (group_t){ 40, 60, half, 2 * CELL_H, false, false, 0, 0 };
    minimize_group(p, 2);
    raise_group(p, 0);
    return w;
}
