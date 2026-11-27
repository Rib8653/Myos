/* RibOS - Reversi: you (black) against the computer (white). */
#include "apps.h"

enum { EMPTY, BLACK, WHITE };
enum { CMD_NEW = 1, CMD_HINT, CMD_PASS };
static const menu_item_t game_items[] = { { "New game", CMD_NEW }, { "Hint", CMD_HINT }, { "Pass", CMD_PASS } };
static const menu_t menus[] = { MENU("Game", game_items) };

/* corners are gold, the squares next to them are dangerous */
static const int8_t weight[8][8] = {
    { 100, -20, 10,  5,  5, 10, -20, 100 },
    { -20, -50, -2, -2, -2, -2, -50, -20 },
    {  10,  -2,  1,  1,  1,  1,  -2,  10 },
    {   5,  -2,  1,  0,  0,  1,  -2,   5 },
    {   5,  -2,  1,  0,  0,  1,  -2,   5 },
    {  10,  -2,  1,  1,  1,  1,  -2,  10 },
    { -20, -50, -2, -2, -2, -2, -50, -20 },
    { 100, -20, 10,  5,  5, 10, -20, 100 },
};

typedef struct {
    uint8_t b[8][8];
    int turn;
    bool over;
    uint32_t think_until;
    int cur_r, cur_c, hint_r, hint_c;
    char msg[64];
} reversi_t;

static int flips(reversi_t *g, int r, int c, int who, bool apply)
{
    if (g->b[r][c] != EMPTY)
        return 0;
    int other = who == BLACK ? WHITE : BLACK, total = 0;
    for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++) {
            if (!dr && !dc)
                continue;
            int n = 0, rr = r + dr, cc = c + dc;
            while (rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && g->b[rr][cc] == other)
                rr += dr, cc += dc, n++;
            if (n && rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && g->b[rr][cc] == who) {
                total += n;
                if (apply)
                    for (int k = 1; k <= n; k++)
                        g->b[r + dr * k][c + dc * k] = who;
            }
        }
    if (apply && total)
        g->b[r][c] = who;
    return total;
}

static bool has_move(reversi_t *g, int who)
{
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            if (flips(g, r, c, who, false))
                return true;
    return false;
}

static void count(reversi_t *g, int *black, int *white)
{
    *black = *white = 0;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            if (g->b[r][c] == BLACK) (*black)++;
            if (g->b[r][c] == WHITE) (*white)++;
        }
}

static bool best_move(reversi_t *g, int who, int *br, int *bc)
{
    int best = -100000;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            int f = flips(g, r, c, who, false);
            if (!f)
                continue;
            int score = weight[r][c] * 4 + f + (int)(rand32() % 3);
            if (score > best) {
                best = score;
                *br = r;
                *bc = c;
            }
        }
    return best > -100000;
}

static void next_turn(reversi_t *g)
{
    int other = g->turn == BLACK ? WHITE : BLACK;
    g->hint_r = -1;
    if (has_move(g, other)) {
        g->turn = other;
    } else if (!has_move(g, g->turn)) {
        g->over = true;
        int b, w;
        count(g, &b, &w);
        ksnprintf(g->msg, sizeof g->msg, b > w ? "You win, %d to %d!" : b < w ? "The computer wins, %d to %d." :
                  "A draw, %d all.", b > w ? b : w, b > w ? w : b);
        return;
    } else {
        strlcpy(g->msg, other == WHITE ? "The computer has to pass." : "You have no move: you pass.", sizeof g->msg);
    }
    if (g->turn == WHITE)
        g->think_until = timer_ms() + 600;
    else if (!strstr(g->msg, "pass"))
        strlcpy(g->msg, "Your move (black).", sizeof g->msg);
}

static void new_game(reversi_t *g)
{
    memset(g->b, 0, sizeof g->b);
    g->b[3][3] = g->b[4][4] = WHITE;
    g->b[3][4] = g->b[4][3] = BLACK;
    g->turn = BLACK;
    g->over = false;
    g->cur_r = g->cur_c = 2;
    g->hint_r = -1;
    strlcpy(g->msg, "Your move (black).", sizeof g->msg);
}

static void geometry(window_t *w, int *x0, int *y0, int *cell)
{
    int size = MIN(w->cw - 16, w->ch - 48);
    *cell = MAX(size / 8, 8);
    *x0 = (w->cw - *cell * 8) / 2;
    *y0 = 8;
}

static void paint(window_t *w)
{
    reversi_t *g = w->data;
    int x0, y0, cell;
    geometry(w, &x0, &y0, &cell);
    gfx_fill(x0, y0, cell * 8, cell * 8, COL_GREEN);
    for (int i = 0; i <= 8; i++) {
        gfx_hline(x0, y0 + i * cell, cell * 8 + 1, COL_BLACK);
        gfx_vline(x0 + i * cell, y0, cell * 8 + 1, COL_BLACK);
    }
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            int cx = x0 + c * cell + cell / 2, cy = y0 + r * cell + cell / 2, rad = cell / 2 - 3;
            if (g->b[r][c] == BLACK) {
                gfx_fill_circle(cx, cy, rad, COL_BLACK);
            } else if (g->b[r][c] == WHITE) {
                gfx_fill_circle(cx, cy, rad, COL_WHITE);
                gfx_circle(cx, cy, rad, COL_BLACK);
            } else if (r == g->hint_r && c == g->hint_c) {
                gfx_circle(cx, cy, rad, COL_YELLOW);
                gfx_circle(cx, cy, rad - 1, COL_YELLOW);
            }
        }
    if (w == wm_focused() && !g->over) {
        gfx_rect(x0 + g->cur_c * cell + 1, y0 + g->cur_r * cell + 1, cell - 1, cell - 1, COL_YELLOW);
    }
    int b, wh;
    count(g, &b, &wh);
    char buf[64];
    int ty = y0 + cell * 8 + 8;
    ksnprintf(buf, sizeof buf, "Black %d  -  White %d", b, wh);
    gfx_text_center(0, ty, w->cw, buf, COL_BLACK, COL_NONE);
    gfx_text_center(0, ty + 18, w->cw, g->msg, g->over ? COL_RED : COL_BLUE, COL_NONE);
}

static void play(window_t *w, int r, int c)
{
    reversi_t *g = w->data;
    if (g->over || g->turn != BLACK)
        return;
    if (!flips(g, r, c, BLACK, true)) {
        strlcpy(g->msg, "You can't play there.", sizeof g->msg);
        return;
    }
    strlcpy(g->msg, "", sizeof g->msg);
    next_turn(g);
    if (g->turn == WHITE && !g->over)
        strlcpy(g->msg, "The computer is thinking...", sizeof g->msg);
}

static void tick(window_t *w)
{
    reversi_t *g = w->data;
    if (g->over || g->turn != WHITE || timer_ms() < g->think_until)
        return;
    int r, c;
    if (best_move(g, WHITE, &r, &c))
        flips(g, r, c, WHITE, true);
    strlcpy(g->msg, "", sizeof g->msg);
    next_turn(g);
    wm_invalidate();
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int x0, y0, cell;
    geometry(w, &x0, &y0, &cell);
    if (x < x0 || y < y0 || x >= x0 + cell * 8 || y >= y0 + cell * 8)
        return;
    reversi_t *g = w->data;
    g->cur_r = (y - y0) / cell;
    g->cur_c = (x - x0) / cell;
    play(w, g->cur_r, g->cur_c);
}

static void key(window_t *w, int k, int mods)
{
    reversi_t *g = w->data;
    switch (k) {
    case KEY_UP: g->cur_r = (g->cur_r + 7) % 8; break;
    case KEY_DOWN: g->cur_r = (g->cur_r + 1) % 8; break;
    case KEY_LEFT: g->cur_c = (g->cur_c + 7) % 8; break;
    case KEY_RIGHT: g->cur_c = (g->cur_c + 1) % 8; break;
    case KEY_ENTER: case ' ': play(w, g->cur_r, g->cur_c); break;
    }
}

static void command(window_t *w, int cmd)
{
    reversi_t *g = w->data;
    if (cmd == CMD_NEW) {
        new_game(g);
    } else if (cmd == CMD_HINT && g->turn == BLACK && !g->over) {
        if (best_move(g, BLACK, &g->hint_r, &g->hint_c))
            strlcpy(g->msg, "Try the square marked in yellow.", sizeof g->msg);
    } else if (cmd == CMD_PASS && g->turn == BLACK && !g->over) {
        if (has_move(g, BLACK)) {
            strlcpy(g->msg, "You can still move, so you can't pass.", sizeof g->msg);
        } else {
            next_turn(g);
        }
    }
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *reversi_launch(const char *arg)
{
    window_t *w = wm_create("Reversi", ICON_REVERSI);
    if (!w)
        return NULL;
    reversi_t *g = kzalloc(sizeof *g);
    new_game(g);
    w->data = g;
    w->bg = COL_LIGHTGRAY;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_command = command;
    w->on_destroy = destroy;
    wm_set_client_size(w, 400, 460);
    return w;
}
