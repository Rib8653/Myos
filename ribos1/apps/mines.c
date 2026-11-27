/* RibOS - Mines: uncover every square that doesn't hide a mine.
 * Left click uncovers, right click plants a flag, and double-clicking a
 * number uncovers its neighbours once enough flags surround it. */
#include "apps.h"

enum { CMD_NEW = 1, CMD_SMALL, CMD_LARGE, CMD_EXIT };
static const menu_item_t game_items[] = {
    { "New", CMD_NEW }, { "-", 0 }, { "Beginner (9x9, 10 mines)", CMD_SMALL },
    { "Expert (16x16, 40 mines)", CMD_LARGE }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_t menus[] = { MENU("Game", game_items) };

#define MAXN 16
#define CELL 20
#define TOP 44
#define PAD 10

typedef struct {
    int n, mines;
    bool mine[MAXN][MAXN], open[MAXN][MAXN], flag[MAXN][MAXN];
    bool started, over, won, new_pressed;
    int boom_r, boom_c;
    uint32_t start_ms, end_ms;
} mines_t;

static int around(mines_t *g, int r, int c)
{
    int n = 0;
    for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++) {
            int rr = r + dr, cc = c + dc;
            if ((dr || dc) && rr >= 0 && cc >= 0 && rr < g->n && cc < g->n && g->mine[rr][cc])
                n++;
        }
    return n;
}

static void new_game(window_t *w, int n, int mines)
{
    mines_t *g = w->data;
    memset(g, 0, sizeof *g);
    g->n = n;
    g->mines = mines;
    g->boom_r = -1;
    wm_set_client_size(w, 2 * PAD + n * CELL, TOP + PAD + n * CELL);
}

/* mines are laid after the first click, so it is always safe */
static void lay_mines(mines_t *g, int safe_r, int safe_c)
{
    for (int placed = 0; placed < g->mines;) {
        int r = rand32() % g->n, c = rand32() % g->n;
        if (g->mine[r][c] || (ABS_DIFF(r, safe_r) <= 1 && ABS_DIFF(c, safe_c) <= 1))
            continue;
        g->mine[r][c] = true;
        placed++;
    }
    g->started = true;
    g->start_ms = timer_ms();
}

static void uncover(mines_t *g, int r, int c)
{
    if (r < 0 || c < 0 || r >= g->n || c >= g->n || g->open[r][c] || g->flag[r][c])
        return;
    g->open[r][c] = true;
    if (g->mine[r][c]) {
        g->over = true;
        g->boom_r = r;
        g->boom_c = c;
        g->end_ms = timer_ms();
        return;
    }
    if (around(g, r, c) == 0)
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++)
                if (dr || dc)
                    uncover(g, r + dr, c + dc);
}

static void check_win(mines_t *g)
{
    if (g->over)
        return;
    for (int r = 0; r < g->n; r++)
        for (int c = 0; c < g->n; c++)
            if (!g->mine[r][c] && !g->open[r][c])
                return;
    g->over = g->won = true;
    g->end_ms = timer_ms();
    for (int r = 0; r < g->n; r++)
        for (int c = 0; c < g->n; c++)
            if (g->mine[r][c])
                g->flag[r][c] = true;
}

static void draw_flag(int x, int y)
{
    gfx_vline(x + 10, y + 4, 11, COL_BLACK);
    gfx_fill(x + 6, y + 14, 9, 2, COL_BLACK);
    for (int i = 0; i < 4; i++)
        gfx_hline(x + 10 - (4 - i), y + 4 + i, 4 - i, COL_RED), gfx_hline(x + 10 - (4 - i), y + 10 - i, 4 - i, COL_RED);
    gfx_fill(x + 6, y + 7, 4, 1, COL_RED);
}

static void draw_mine(int x, int y)
{
    gfx_fill_circle(x + 10, y + 10, 5, COL_BLACK);
    gfx_line(x + 3, y + 10, x + 17, y + 10, COL_BLACK);
    gfx_line(x + 10, y + 3, x + 10, y + 17, COL_BLACK);
    gfx_line(x + 5, y + 5, x + 15, y + 15, COL_BLACK);
    gfx_line(x + 15, y + 5, x + 5, y + 15, COL_BLACK);
    gfx_fill(x + 8, y + 8, 2, 2, COL_WHITE);
}

static void counter(int x, int y, int value)
{
    char buf[8];
    ksnprintf(buf, sizeof buf, "%03d", CLAMP(value, -99, 999));
    gfx_fill(x, y, 3 * FONT_W + 8, FONT_H + 6, COL_BLACK);
    gfx_mono(x + 4, y + 3, buf, COL_LIGHTRED, COL_NONE);
}

static void paint(window_t *w)
{
    mines_t *g = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    static const uint32_t colors[9] = { 0, COL_BLUE, COL_GREEN, COL_RED, COL_NAVY, COL_MAROON, COL_TEAL, COL_BLACK, COL_GRAY };
    int flags = 0;
    for (int r = 0; r < g->n; r++)
        for (int c = 0; c < g->n; c++)
            flags += g->flag[r][c];
    ui_bevel(PAD - 4, 6, g->n * CELL + 8, TOP - 12, false);
    counter(PAD + 2, 12, g->mines - flags);
    uint32_t secs = !g->started ? 0 : ((g->over ? g->end_ms : timer_ms()) - g->start_ms) / 1000;
    counter(PAD + g->n * CELL - 3 * FONT_W - 10, 12, secs);
    int bw = 56, bx = PAD + (g->n * CELL - bw) / 2;
    ui_button(bx, 10, bw, 24, g->over ? (g->won ? "Won!" : "Again") : "New", g->new_pressed, false);

    for (int r = 0; r < g->n; r++)
        for (int c = 0; c < g->n; c++) {
            int x = PAD + c * CELL, y = TOP + r * CELL;
            if (!g->open[r][c] && !(g->over && g->mine[r][c] && !g->flag[r][c])) {
                gfx_fill(x, y, CELL, CELL, theme.face);
                ui_bevel(x, y, CELL, CELL, true);
                if (g->flag[r][c])
                    draw_flag(x, y);
                if (g->over && g->flag[r][c] && !g->mine[r][c]) {
                    gfx_line(x + 3, y + 3, x + 16, y + 16, COL_RED);
                    gfx_line(x + 16, y + 3, x + 3, y + 16, COL_RED);
                }
                continue;
            }
            gfx_fill(x, y, CELL, CELL, r == g->boom_r && c == g->boom_c ? COL_RED : COL_SILVER);
            gfx_rect(x, y, CELL + 1, CELL + 1, COL_GRAY);
            if (g->mine[r][c]) {
                draw_mine(x, y);
            } else {
                int n = around(g, r, c);
                if (n) {
                    char s[2] = { '0' + n, 0 };
                    gfx_text_bold(x + (CELL - gfx_bold_width(s)) / 2, y + 2, s, colors[n]);
                }
            }
        }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    mines_t *g = w->data;
    int bw = 56, bx = PAD + (g->n * CELL - bw) / 2;
    if (ev == EV_UP) {
        if (g->new_pressed && ui_hit(x, y, bx, 10, bw, 24))
            new_game(w, g->n, g->mines);
        g->new_pressed = false;
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (ui_hit(x, y, bx, 10, bw, 24)) {
        g->new_pressed = true;
        return;
    }
    int c = (x - PAD) / CELL, r = (y - TOP) / CELL;
    if (x < PAD || y < TOP || r >= g->n || c >= g->n || g->over)
        return;
    if (buttons & MOUSE_RIGHT) {
        if (!g->open[r][c])
            g->flag[r][c] = !g->flag[r][c];
        return;
    }
    if (!g->started)
        lay_mines(g, r, c);
    if (g->open[r][c] && ev == EV_DBLCLICK) {
        int flags = 0;
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
                int rr = r + dr, cc = c + dc;
                if (rr >= 0 && cc >= 0 && rr < g->n && cc < g->n)
                    flags += g->flag[rr][cc];
            }
        if (flags == around(g, r, c))
            for (int dr = -1; dr <= 1; dr++)
                for (int dc = -1; dc <= 1; dc++)
                    uncover(g, r + dr, c + dc);
    } else {
        uncover(g, r, c);
    }
    check_win(g);
}

static void tick(window_t *w)
{
    mines_t *g = w->data;
    static uint32_t last;
    uint32_t sec = timer_ms() / 1000;
    if (g->started && !g->over && sec != last && !w->minimized) {
        last = sec;
        wm_invalidate();
    }
}

static void command(window_t *w, int cmd)
{
    mines_t *g = w->data;
    if (cmd == CMD_NEW) new_game(w, g->n, g->mines);
    if (cmd == CMD_SMALL) new_game(w, 9, 10);
    if (cmd == CMD_LARGE) new_game(w, 16, 40);
    if (cmd == CMD_EXIT) wm_close(w);
}

static void key(window_t *w, int k, int mods)
{
    if (k == KEY_F2)
        command(w, CMD_NEW);
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *mines_launch(const char *arg)
{
    window_t *w = wm_create("Mines", ICON_MINES);
    if (!w)
        return NULL;
    w->data = kzalloc(sizeof(mines_t));
    w->bg = COL_FACE;
    w->resizable = false;
    w->no_maximize = true;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_tick = tick;
    w->on_key = key;
    w->on_command = command;
    w->on_destroy = destroy;
    new_game(w, 9, 10);
    wm_move(w, 300, 120);
    return w;
}
