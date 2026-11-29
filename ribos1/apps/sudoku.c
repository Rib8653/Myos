/* RibOS - Sudoku: fill the grid so every row, column and 3x3 box has 1 to 9.
 * Each puzzle is made fresh: a full grid at random, then numbers taken out
 * while the puzzle still has only one answer. Click a square and type a
 * number (Delete clears it); wrong numbers show red if Show mistakes is on. */
#include "apps.h"

#define CELLSZ 40
#define GX 14
#define GY 14

enum { CMD_EASY = 1, CMD_MEDIUM, CMD_HARD, CMD_MISTAKES, CMD_SOLVE, CMD_EXIT };
static const menu_item_t game_items[] = {
    { "New easy game", CMD_EASY }, { "New medium game", CMD_MEDIUM }, { "New hard game", CMD_HARD }, { "-", 0 },
    { "Show mistakes", CMD_MISTAKES }, { "Show the answer", CMD_SOLVE }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_t menus[] = { MENU("Game", game_items) };

typedef struct {
    uint8_t answer[81], given[81], board[81];
    int sel;
    bool mistakes, won, solved_shown;
    uint32_t started, finished;
} sudoku_t;

static bool can_place(const uint8_t *b, int pos, int v)
{
    int r = pos / 9, c = pos % 9, br = r / 3 * 3, bc = c / 3 * 3;
    for (int i = 0; i < 9; i++) {
        if (b[r * 9 + i] == v || b[i * 9 + c] == v)
            return false;
        if (b[(br + i / 3) * 9 + bc + i % 3] == v)
            return false;
    }
    return true;
}

/* fill b at random (b starts empty) */
static bool fill(uint8_t *b, int pos)
{
    if (pos == 81)
        return true;
    if (b[pos])
        return fill(b, pos + 1);
    int order[9];
    for (int i = 0; i < 9; i++)
        order[i] = i + 1;
    for (int i = 8; i > 0; i--) {
        int j = (int)(rand32() % (uint32_t)(i + 1)), t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    for (int i = 0; i < 9; i++)
        if (can_place(b, pos, order[i])) {
            b[pos] = (uint8_t)order[i];
            if (fill(b, pos + 1))
                return true;
            b[pos] = 0;
        }
    return false;
}

/* how many answers b has, stopping at two */
static int count(uint8_t *b, int pos, int found)
{
    while (pos < 81 && b[pos])
        pos++;
    if (pos == 81)
        return found + 1;
    for (int v = 1; v <= 9 && found < 2; v++)
        if (can_place(b, pos, v)) {
            b[pos] = (uint8_t)v;
            found = count(b, pos + 1, found);
            b[pos] = 0;
        }
    return found;
}

static void new_game(sudoku_t *s, int holes)
{
    memset(s->answer, 0, sizeof s->answer);
    fill(s->answer, 0);
    memcpy(s->given, s->answer, 81);
    int order[81];
    for (int i = 0; i < 81; i++)
        order[i] = i;
    for (int i = 80; i > 0; i--) {
        int j = (int)(rand32() % (uint32_t)(i + 1)), t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    int removed = 0;
    for (int k = 0; k < 81 && removed < holes; k++) {
        int p = order[k];
        uint8_t keep = s->given[p];
        s->given[p] = 0;
        uint8_t copy[81];
        memcpy(copy, s->given, 81);
        if (count(copy, 0, 0) != 1)
            s->given[p] = keep;             /* that would make two answers */
        else
            removed++;
    }
    memcpy(s->board, s->given, 81);
    s->sel = 40;
    s->won = s->solved_shown = false;
    s->started = timer_ms();
}

static void check_won(sudoku_t *s)
{
    if (!memcmp(s->board, s->answer, 81) && !s->solved_shown && !s->won) {
        s->won = true;
        s->finished = timer_ms();
    }
}

static void paint(window_t *w)
{
    sudoku_t *s = w->data;
    gfx_fill(0, 0, w->cw, w->ch, COL_WHITE);
    int sr = s->sel / 9, sc = s->sel % 9;
    for (int p = 0; p < 81; p++) {
        int r = p / 9, c = p % 9, x = GX + c * CELLSZ, y = GY + r * CELLSZ;
        uint32_t bg = COL_WHITE;
        if (r == sr || c == sc || (r / 3 == sr / 3 && c / 3 == sc / 3))
            bg = 0xEEF4FB;
        if (s->board[p] && s->board[s->sel] == s->board[p])
            bg = 0xD7E7F8;
        if (p == s->sel)
            bg = 0xBBDEFB;
        gfx_fill(x, y, CELLSZ, CELLSZ, bg);
        if (s->board[p]) {
            char d[2] = { (char)('0' + s->board[p]), 0 };
            bool wrong = s->mistakes && !s->given[p] && s->board[p] != s->answer[p];
            uint32_t fg = s->given[p] ? COL_BLACK : wrong ? 0xD32F2F : theme.highlight;
            int tw = gfx_font_width(&font_large_bold, d);
            gfx_text_font(&font_large_bold, x + (CELLSZ - tw) / 2, y + 9, d, fg);
        }
    }
    for (int i = 0; i <= 9; i++) {
        uint32_t c = i % 3 ? 0xC0C0C0 : 0x303030;
        int t = i % 3 ? 1 : 2;
        gfx_fill(GX + i * CELLSZ - (t == 2), GY, t, 9 * CELLSZ, c);
        gfx_fill(GX, GY + i * CELLSZ - (t == 2), 9 * CELLSZ, t, c);
    }
    char buf[80];
    int filled = 0;
    for (int p = 0; p < 81; p++)
        filled += s->board[p] != 0;
    uint32_t secs = ((s->won ? s->finished : timer_ms()) - s->started) / 1000;
    if (s->won)
        ksnprintf(buf, sizeof buf, "Solved in %u:%02u. Well done!", secs / 60, secs % 60);
    else
        ksnprintf(buf, sizeof buf, "%d of 81 filled   %u:%02u", filled, secs / 60, secs % 60);
    gfx_text(GX, GY + 9 * CELLSZ + 10, buf, s->won ? 0x107C10 : 0x606060, COL_NONE);
}

static void tick(window_t *w)
{
    static uint32_t last;
    sudoku_t *s = w->data;
    if (!s->won && timer_ms() / 1000 != last && wm_focused() == w) {
        last = timer_ms() / 1000;
        wm_invalidate();
    }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    sudoku_t *s = w->data;
    if (ev != EV_DOWN)
        return;
    int c = (x - GX) / CELLSZ, r = (y - GY) / CELLSZ;
    if (x >= GX && y >= GY && c < 9 && r < 9) {
        s->sel = r * 9 + c;
        wm_invalidate();
    }
}

static void key(window_t *w, int k, int mods)
{
    sudoku_t *s = w->data;
    int r = s->sel / 9, c = s->sel % 9;
    if (k == KEY_LEFT) c = (c + 8) % 9;
    else if (k == KEY_RIGHT) c = (c + 1) % 9;
    else if (k == KEY_UP) r = (r + 8) % 9;
    else if (k == KEY_DOWN) r = (r + 1) % 9;
    else if (k >= '1' && k <= '9' && !s->given[s->sel] && !s->won) {
        s->board[s->sel] = (uint8_t)(k - '0');
        check_won(s);
    } else if ((k == KEY_DELETE || k == KEY_BACKSPACE || k == '0') && !s->given[s->sel] && !s->won) {
        s->board[s->sel] = 0;
    } else {
        return;
    }
    s->sel = r * 9 + c;
    wm_invalidate();
}

static void command(window_t *w, int cmd)
{
    sudoku_t *s = w->data;
    switch (cmd) {
    case CMD_EASY:     new_game(s, 36); break;
    case CMD_MEDIUM:   new_game(s, 46); break;
    case CMD_HARD:     new_game(s, 54); break;
    case CMD_MISTAKES: s->mistakes = !s->mistakes; break;
    case CMD_SOLVE:    memcpy(s->board, s->answer, 81); s->solved_shown = true; break;
    case CMD_EXIT:     wm_close(w); return;
    }
    wm_invalidate();
}

static int menu_flags(window_t *w, int cmd)
{
    sudoku_t *s = w->data;
    return cmd == CMD_MISTAKES && s->mistakes ? MI_CHECKED : 0;
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *sudoku_launch(const char *arg)
{
    window_t *w = wm_create("Sudoku", ICON_GAMES);
    if (!w)
        return NULL;
    sudoku_t *s = kzalloc(sizeof *s);
    if (!s) {
        wm_close(w);
        return NULL;
    }
    w->data = s;
    s->mistakes = true;
    new_game(s, 40);
    w->bg = COL_WHITE;
    w->resizable = false;
    w->no_maximize = true;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_command = command;
    w->on_menu_flags = menu_flags;
    w->on_destroy = destroy;
    wm_set_client_size(w, GX * 2 + 9 * CELLSZ, GY + 9 * CELLSZ + 40);
    wm_center(w);
    return w;
}
