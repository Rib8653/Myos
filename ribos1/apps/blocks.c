/* RibOS - Blocks: shapes of four squares fall; steer them (Left, Right),
 * turn them (Up), drop them (Space, or Down to hurry). A full row clears.
 * Clearing rows scores and speeds the game up; P pauses, F2 starts again. */
#include "apps.h"

#define COLS 10
#define ROWS 20
#define SQ 22
#define BX 14                               /* the well's left edge */
#define BY 14

enum { CMD_NEW = 1, CMD_PAUSE, CMD_EXIT };
static const menu_item_t game_items[] = {
    { "New\tF2", CMD_NEW }, { "Pause\tP", CMD_PAUSE }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_t menus[] = { MENU("Game", game_items) };

/* the seven shapes, each as four (x, y) squares in a 4x4 box, in their first turn */
static const int8_t shapes[7][4][2] = {
    { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } },     /* bar */
    { { 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 } },     /* square */
    { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },     /* tee */
    { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },     /* hook left */
    { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },     /* hook right */
    { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } },     /* step up */
    { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } },     /* step down */
};
static const uint32_t colours[7] = { 0x00B4D8, 0xF4C430, 0x9B5DE5, 0x3A86FF, 0xFF8C00, 0x2DC653, 0xE63946 };

typedef struct {
    uint8_t well[ROWS][COLS];               /* 0 empty, else colour + 1 */
    int shape, turn, x, y, next;
    int score, lines, level;
    bool over, paused;
    uint32_t last_fall;
    int flash;                              /* ticks left showing cleared rows */
} game_t;

static void cell(int shape, int turn, int i, int *cx, int *cy)
{
    int x = shapes[shape][i][0], y = shapes[shape][i][1];
    if (shape == 1)                         /* the square doesn't turn */
        turn = 0;
    for (int t = 0; t < turn; t++) {        /* a quarter turn clockwise in the 4x4 box */
        int nx = 3 - y, ny = x;
        x = nx;
        y = ny;
    }
    if (shape != 0 && turn) {               /* keep three-wide shapes near the box's corner */
        int minx = 4, miny = 4;
        for (int k = 0; k < 4; k++) {
            int ax = shapes[shape][k][0], ay = shapes[shape][k][1];
            for (int tt = 0; tt < turn; tt++) {
                int nx = 3 - ay, ny = ax;
                ax = nx;
                ay = ny;
            }
            minx = MIN(minx, ax);
            miny = MIN(miny, ay);
        }
        x -= minx;
        y -= miny;
    }
    *cx = x;
    *cy = y;
}

static bool fits(game_t *g, int shape, int turn, int x, int y)
{
    for (int i = 0; i < 4; i++) {
        int cx, cy;
        cell(shape, turn, i, &cx, &cy);
        int px = x + cx, py = y + cy;
        if (px < 0 || px >= COLS || py >= ROWS)
            return false;
        if (py >= 0 && g->well[py][px])
            return false;
    }
    return true;
}

static void spawn(game_t *g)
{
    g->shape = g->next;
    g->next = (int)(rand32() % 7);
    g->turn = 0;
    g->x = COLS / 2 - 2;
    g->y = -1;
    if (!fits(g, g->shape, g->turn, g->x, g->y))
        g->over = true;
}

static void new_game(game_t *g)
{
    memset(g, 0, sizeof *g);
    g->level = 1;
    g->next = (int)(rand32() % 7);
    spawn(g);
    g->last_fall = timer_ms();
}

static void land(game_t *g)
{
    for (int i = 0; i < 4; i++) {
        int cx, cy;
        cell(g->shape, g->turn, i, &cx, &cy);
        if (g->y + cy >= 0)
            g->well[g->y + cy][g->x + cx] = (uint8_t)(g->shape + 1);
    }
    int cleared = 0;
    for (int r = ROWS - 1; r >= 0; r--) {
        bool full = true;
        for (int c = 0; c < COLS; c++)
            full &= g->well[r][c] != 0;
        if (!full)
            continue;
        memmove(&g->well[1], &g->well[0], r * COLS);
        memset(g->well[0], 0, COLS);
        cleared++;
        r++;                                /* look at this row again */
    }
    static const int points[5] = { 0, 100, 300, 500, 800 };
    g->score += points[cleared] * g->level;
    g->lines += cleared;
    g->level = 1 + g->lines / 10;
    if (cleared)
        g->flash = 2;
    spawn(g);
}

static void step_down(game_t *g)
{
    if (fits(g, g->shape, g->turn, g->x, g->y + 1))
        g->y++;
    else
        land(g);
}

static void paint(window_t *w)
{
    game_t *g = w->data;
    gfx_fill(0, 0, w->cw, w->ch, 0x1B1F2A);
    gfx_fill(BX - 2, BY - 2, COLS * SQ + 4, ROWS * SQ + 4, 0x3A4050);
    gfx_fill(BX, BY, COLS * SQ, ROWS * SQ, g->flash ? 0x2A3348 : 0x0F121A);
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (!g->well[r][c])
                continue;
            uint32_t col = colours[g->well[r][c] - 1];
            gfx_fill(BX + c * SQ + 1, BY + r * SQ + 1, SQ - 2, SQ - 2, col);
            gfx_fill(BX + c * SQ + 1, BY + r * SQ + 1, SQ - 2, 3, color_mix(col, COL_WHITE, 90));
        }
    if (!g->over) {
        /* where it would land, faintly */
        int gy = g->y;
        while (fits(g, g->shape, g->turn, g->x, gy + 1))
            gy++;
        for (int i = 0; i < 4; i++) {
            int cx, cy;
            cell(g->shape, g->turn, i, &cx, &cy);
            if (gy + cy >= 0)
                gfx_rect(BX + (g->x + cx) * SQ + 1, BY + (gy + cy) * SQ + 1, SQ - 2, SQ - 2, 0x505870);
        }
        for (int i = 0; i < 4; i++) {
            int cx, cy;
            cell(g->shape, g->turn, i, &cx, &cy);
            if (g->y + cy < 0)
                continue;
            uint32_t col = colours[g->shape];
            gfx_fill(BX + (g->x + cx) * SQ + 1, BY + (g->y + cy) * SQ + 1, SQ - 2, SQ - 2, col);
            gfx_fill(BX + (g->x + cx) * SQ + 1, BY + (g->y + cy) * SQ + 1, SQ - 2, 3, color_mix(col, COL_WHITE, 90));
        }
    }
    /* the side: next, score, lines, level */
    int sx = BX + COLS * SQ + 20;
    gfx_text_bold(sx, BY, "Next", 0xC8D0E0);
    gfx_fill(sx, BY + 22, 4 * 18 + 8, 2 * 18 + 16, 0x0F121A);
    for (int i = 0; i < 4; i++) {
        int cx, cy;
        cell(g->next, 0, i, &cx, &cy);
        gfx_fill(sx + 4 + cx * 18 + 1, BY + 30 + cy * 18 + 1, 16, 16, colours[g->next]);
    }
    char buf[32];
    const char *labels[3] = { "Score", "Lines", "Level" };
    int vals[3] = { g->score, g->lines, g->level };
    for (int i = 0; i < 3; i++) {
        gfx_text(sx, BY + 100 + i * 50, labels[i], 0x8A94A8, COL_NONE);
        ksnprintf(buf, sizeof buf, "%d", vals[i]);
        gfx_text_font(&font_large_bold, sx, BY + 118 + i * 50, buf, COL_WHITE);
    }
    gfx_text(sx, BY + ROWS * SQ - 70, "Left/Right: move", 0x8A94A8, COL_NONE);
    gfx_text(sx, BY + ROWS * SQ - 54, "Up: turn", 0x8A94A8, COL_NONE);
    gfx_text(sx, BY + ROWS * SQ - 38, "Space: drop", 0x8A94A8, COL_NONE);
    gfx_text(sx, BY + ROWS * SQ - 22, "P: pause", 0x8A94A8, COL_NONE);
    if (g->over || g->paused) {
        const char *m = g->over ? "Game over" : "Paused";
        gfx_fill_alpha(BX, BY + ROWS * SQ / 2 - 30, COLS * SQ, 60, COL_BLACK, 170);
        gfx_text_center(BX, BY + ROWS * SQ / 2 - 18, COLS * SQ, m, COL_WHITE, COL_NONE);
        gfx_text_center(BX, BY + ROWS * SQ / 2 + 2, COLS * SQ, g->over ? "F2 for a new game" : "P to go on",
                        0xC8D0E0, COL_NONE);
    }
}

static void tick(window_t *w)
{
    game_t *g = w->data;
    if (g->flash) {
        g->flash--;
        wm_invalidate();
    }
    if (g->over || g->paused || wm_focused() != w)
        return;
    uint32_t speed = (uint32_t)MAX(80, 800 - (g->level - 1) * 70);
    if (timer_ms() - g->last_fall >= speed) {
        g->last_fall = timer_ms();
        step_down(g);
        wm_invalidate();
    }
}

static void command(window_t *w, int cmd)
{
    game_t *g = w->data;
    if (cmd == CMD_NEW) new_game(g);
    if (cmd == CMD_PAUSE && !g->over) g->paused = !g->paused;
    if (cmd == CMD_EXIT) wm_close(w);
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    game_t *g = w->data;
    if (k == KEY_F2) { command(w, CMD_NEW); return; }
    if (k == 'p' || k == 'P') { command(w, CMD_PAUSE); return; }
    if (g->over || g->paused)
        return;
    switch (k) {
    case KEY_LEFT:  if (fits(g, g->shape, g->turn, g->x - 1, g->y)) g->x--; break;
    case KEY_RIGHT: if (fits(g, g->shape, g->turn, g->x + 1, g->y)) g->x++; break;
    case KEY_DOWN:  step_down(g); g->score += 1; break;
    case KEY_UP: {
        int t = (g->turn + 1) % 4;
        static const int kicks[5] = { 0, -1, 1, -2, 2 };   /* nudge it off a wall if it must */
        for (int i = 0; i < 5; i++)
            if (fits(g, g->shape, t, g->x + kicks[i], g->y)) {
                g->turn = t;
                g->x += kicks[i];
                break;
            }
        break;
    }
    case ' ':
        while (fits(g, g->shape, g->turn, g->x, g->y + 1)) {
            g->y++;
            g->score += 2;
        }
        land(g);
        break;
    default:
        return;
    }
    wm_invalidate();
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *blocks_launch(const char *arg)
{
    window_t *w = wm_create("Blocks", ICON_GAMES);
    if (!w)
        return NULL;
    game_t *g = kzalloc(sizeof *g);
    if (!g) {
        wm_close(w);
        return NULL;
    }
    w->data = g;
    new_game(g);
    w->bg = 0x1B1F2A;
    w->resizable = false;
    w->no_maximize = true;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_key = key;
    w->on_tick = tick;
    w->on_command = command;
    w->on_destroy = destroy;
    wm_set_client_size(w, BX + COLS * SQ + 20 + 130, BY * 2 + ROWS * SQ);
    wm_center(w);
    return w;
}
