/* RibOS - Patience: the classic "Klondike" card game.
 * Build the four foundations up from Ace to King by suit. On the seven
 * table piles, cards go down in alternating colours; only a King may start
 * an empty pile. Click the pack to turn up a card; double-click a card to
 * send it to a foundation. */
#include "apps.h"

enum { CMD_DEAL = 1, CMD_EXIT };
static const menu_item_t game_items[] = { { "Deal", CMD_DEAL }, { "-", 0 }, { "Exit", CMD_EXIT } };
static const menu_t menus[] = { MENU("Game", game_items) };

#define CW 64
#define CH 88
#define GAP 12
#define MARGIN 12
#define TOP 10
#define TABLE_Y (TOP + CH + 16)
#define DOWN_OFF 6
#define UP_OFF 18
#define FELT 0x007A33

enum { STOCK, WASTE, FOUND0, TABLE0 = 6, NPILES = 13 };

typedef struct { uint8_t rank, suit; bool up; } card_t;     /* rank 1-13, suit: spades, hearts, diamonds, clubs */
typedef struct { card_t c[52]; int n; } pile_t;

typedef struct {
    pile_t p[NPILES];
    bool dragging, won;
    int from, index;            /* dragged cards: p[from].c[index..] */
    int grab_x, grab_y, mx, my;
} game_t;

static const char *const suit_art[4][9] = {
    { "....X....", "...XXX...", "..XXXXX..", ".XXXXXXX.", "XXXXXXXXX", "XXXXXXXXX", ".XX.X.XX.", "....X....", "...XXX..." },
    { ".XX...XX.", "XXXX.XXXX", "XXXXXXXXX", "XXXXXXXXX", ".XXXXXXX.", "..XXXXX..", "...XXX...", "....X....", "........." },
    { "....X....", "...XXX...", "..XXXXX..", ".XXXXXXX.", "XXXXXXXXX", ".XXXXXXX.", "..XXXXX..", "...XXX...", "....X...." },
    { "...XXX...", "...XXX...", ".XX.X.XX.", "XXXXXXXXX", "XXXXXXXXX", ".XX.X.XX.", "....X....", "...XXX...", "........." },
};
static const char *const rank_names[14] = { "", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" };

static bool red(card_t c) { return c.suit == 1 || c.suit == 2; }

static void suit(int x, int y, int s, int scale)
{
    uint32_t col = (s == 1 || s == 2) ? COL_RED : COL_BLACK;
    for (int r = 0; r < 9; r++)
        for (int c = 0; c < 9; c++)
            if (suit_art[s][r][c] == 'X')
                gfx_fill(x + c * scale, y + r * scale, scale, scale, col);
}

static void card_outline(int x, int y, uint32_t fill)
{
    gfx_fill(x + 1, y + 1, CW - 2, CH - 2, fill);
    gfx_hline(x + 2, y, CW - 4, COL_BLACK);
    gfx_hline(x + 2, y + CH - 1, CW - 4, COL_BLACK);
    gfx_vline(x, y + 2, CH - 4, COL_BLACK);
    gfx_vline(x + CW - 1, y + 2, CH - 4, COL_BLACK);
    gfx_pixel(x + 1, y + 1, COL_BLACK);
    gfx_pixel(x + CW - 2, y + 1, COL_BLACK);
    gfx_pixel(x + 1, y + CH - 2, COL_BLACK);
    gfx_pixel(x + CW - 2, y + CH - 2, COL_BLACK);
}

static void draw_card(int x, int y, card_t c)
{
    if (!c.up) {
        card_outline(x, y, COL_WHITE);
        gfx_fill(x + 4, y + 4, CW - 8, CH - 8, COL_NAVY);
        for (int yy = 0; yy < CH - 8; yy++)
            for (int xx = 0; xx < CW - 8; xx++)
                if ((xx + yy) % 6 == 0 || (xx - yy + 600) % 6 == 0)     /* a woven lattice */
                    gfx_pixel(x + 4 + xx, y + 4 + yy, COL_LIGHTBLUE);
        gfx_rect(x + 4, y + 4, CW - 8, CH - 8, COL_WHITE);
        return;
    }
    card_outline(x, y, COL_WHITE);
    uint32_t col = red(c) ? COL_RED : COL_BLACK;
    gfx_text_bold(x + 4, y + 3, rank_names[c.rank], col);
    suit(x + 4, y + 21, c.suit, 1);
    int rw = gfx_text_width(rank_names[c.rank]);
    gfx_text_bold(x + CW - 6 - rw, y + CH - 19, rank_names[c.rank], col);
    if (c.rank >= 11) {                                 /* a framed court card */
        gfx_rect(x + 16, y + 16, CW - 32, CH - 32, col);
        gfx_rect(x + 18, y + 18, CW - 36, CH - 36, col);
        suit(x + CW / 2 - 9, y + 24, c.suit, 2);
        gfx_text_bold(x + CW / 2 - 4, y + CH / 2 + 6, rank_names[c.rank], col);
    } else {
        suit(x + CW / 2 - 13, y + CH / 2 - 13, c.suit, 3);
    }
}

static void empty_slot(int x, int y, const char *mark)
{
    gfx_rect(x, y, CW, CH, 0x00A040);
    gfx_rect(x + 1, y + 1, CW - 2, CH - 2, 0x005020);
    if (mark)
        gfx_text_center(x, y + CH / 2 - 8, CW, mark, 0x00C050, COL_NONE);
}

static void pile_xy(int pi, int *x, int *y)
{
    int col = pi == STOCK ? 0 : pi == WASTE ? 1 : pi < TABLE0 ? 3 + pi - FOUND0 : pi - TABLE0;
    *x = MARGIN + col * (CW + GAP);
    *y = pi < TABLE0 ? TOP : TABLE_Y;
}

static int card_y(game_t *g, int pi, int k)
{
    int x, y;
    pile_xy(pi, &x, &y);
    if (pi < TABLE0)
        return y;
    for (int i = 0; i < k; i++)
        y += g->p[pi].c[i].up ? UP_OFF : DOWN_OFF;
    return y;
}

static void deal(game_t *g)
{
    card_t deck[52];
    for (int i = 0; i < 52; i++)
        deck[i] = (card_t){ i % 13 + 1, i / 13, false };
    for (int i = 51; i > 0; i--) {
        int j = rand32() % (i + 1);
        card_t t = deck[i];
        deck[i] = deck[j];
        deck[j] = t;
    }
    memset(g, 0, sizeof *g);
    int k = 0;
    for (int t = 0; t < 7; t++)
        for (int i = 0; i <= t; i++) {
            card_t c = deck[k++];
            c.up = i == t;
            g->p[TABLE0 + t].c[g->p[TABLE0 + t].n++] = c;
        }
    while (k < 52)
        g->p[STOCK].c[g->p[STOCK].n++] = deck[k++];
}

static void paint(window_t *w)
{
    game_t *g = w->data;
    gfx_fill(0, 0, w->cw, w->ch, FELT);
    static const char *const marks[NPILES] = { "", "", "A", "A", "A", "A" };
    for (int pi = 0; pi < NPILES; pi++) {
        pile_t *p = &g->p[pi];
        int x, y;
        pile_xy(pi, &x, &y);
        int n = (g->dragging && g->from == pi) ? g->index : p->n;
        if (n == 0) {
            empty_slot(x, y, pi == STOCK ? (g->p[WASTE].n ? "O" : NULL) : pi < TABLE0 ? marks[pi] : NULL);
            continue;
        }
        if (pi < TABLE0) {
            if (pi == STOCK && n > 1)
                draw_card(x + 2, y + 2, p->c[n - 2]);      /* a hint of thickness */
            draw_card(x, y, p->c[n - 1]);
        } else {
            for (int k = 0; k < n; k++)
                draw_card(x, card_y(g, pi, k), p->c[k]);
        }
    }
    if (g->dragging) {
        pile_t *p = &g->p[g->from];
        for (int k = g->index; k < p->n; k++)
            draw_card(g->mx - g->grab_x, g->my - g->grab_y + (k - g->index) * UP_OFF, p->c[k]);
    }
    if (g->won)
        gfx_text_center(0, w->ch - 26, w->cw, "You won! Choose Game > Deal to play again.", COL_YELLOW, COL_NONE);
}

static bool can_drop(game_t *g, int to, card_t c, int count)
{
    pile_t *p = &g->p[to];
    if (to >= FOUND0 && to < TABLE0) {
        if (count != 1)
            return false;
        return p->n == 0 ? c.rank == 1 : (p->c[p->n - 1].suit == c.suit && c.rank == p->c[p->n - 1].rank + 1);
    }
    if (to >= TABLE0) {
        if (p->n == 0)
            return c.rank == 13;
        card_t top = p->c[p->n - 1];
        return top.up && red(top) != red(c) && c.rank == top.rank - 1;
    }
    return false;
}

static void move_cards(game_t *g, int from, int index, int to)
{
    pile_t *s = &g->p[from], *d = &g->p[to];
    for (int k = index; k < s->n; k++)
        d->c[d->n++] = s->c[k];
    s->n = index;
    if (from >= TABLE0 && s->n && !s->c[s->n - 1].up)
        s->c[s->n - 1].up = true;                       /* turn up the newly exposed card */
    int done = 0;
    for (int f = FOUND0; f < TABLE0; f++)
        done += g->p[f].n == 13;
    g->won = done == 4;
}

static bool to_foundation(game_t *g, int from)
{
    pile_t *s = &g->p[from];
    if (!s->n || !s->c[s->n - 1].up)
        return false;
    for (int f = FOUND0; f < TABLE0; f++)
        if (can_drop(g, f, s->c[s->n - 1], 1)) {
            move_cards(g, from, s->n - 1, f);
            return true;
        }
    return false;
}

/* which pile and card is under (x, y)? */
static bool pick(game_t *g, int x, int y, int *pile, int *card)
{
    for (int pi = 0; pi < NPILES; pi++) {
        int px, py;
        pile_xy(pi, &px, &py);
        if (x < px || x >= px + CW)
            continue;
        pile_t *p = &g->p[pi];
        if (pi < TABLE0) {
            if (y >= py && y < py + CH) {
                *pile = pi;
                *card = p->n - 1;
                return true;
            }
            continue;
        }
        for (int k = p->n - 1; k >= 0; k--) {
            int cy = card_y(g, pi, k);
            if (y >= cy && y < cy + CH) {
                *pile = pi;
                *card = k;
                return true;
            }
        }
        if (p->n == 0 && y >= py && y < py + CH) {
            *pile = pi;
            *card = -1;
            return true;
        }
    }
    return false;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    game_t *g = w->data;
    if (ev == EV_MOVE) {
        if (g->dragging) {
            g->mx = x;
            g->my = y;
            wm_invalidate();
        }
        return;
    }
    if (ev == EV_UP) {
        if (!g->dragging)
            return;
        g->dragging = false;
        int pile, card;
        card_t c = g->p[g->from].c[g->index];
        int count = g->p[g->from].n - g->index;
        int cx = x - g->grab_x + CW / 2, cy = y - g->grab_y + CH / 3;
        if (pick(g, cx, cy, &pile, &card) && pile != g->from && can_drop(g, pile, c, count))
            move_cards(g, g->from, g->index, pile);
        else if (pick(g, x, y, &pile, &card) && pile != g->from && can_drop(g, pile, c, count))
            move_cards(g, g->from, g->index, pile);
        return;
    }
    int pile, card;
    if (!pick(g, x, y, &pile, &card))
        return;
    pile_t *p = &g->p[pile];
    if (pile == STOCK) {
        if (p->n) {
            card_t c = p->c[--p->n];
            c.up = true;
            g->p[WASTE].c[g->p[WASTE].n++] = c;
        } else {                                        /* turn the waste over */
            pile_t *wp = &g->p[WASTE];
            while (wp->n) {
                card_t c = wp->c[--wp->n];
                c.up = false;
                p->c[p->n++] = c;
            }
        }
        return;
    }
    if (card < 0)
        return;
    if (ev == EV_DBLCLICK && card == p->n - 1 && to_foundation(g, pile))
        return;
    if (!p->c[card].up) {
        if (card == p->n - 1)
            p->c[card].up = true;
        return;
    }
    if (pile < TABLE0 && card != p->n - 1)
        return;
    int px, py;
    pile_xy(pile, &px, &py);
    g->dragging = true;
    g->from = pile;
    g->index = card;
    g->grab_x = x - px;
    g->grab_y = y - card_y(g, pile, card);
    g->mx = x;
    g->my = y;
}

static void command(window_t *w, int cmd)
{
    if (cmd == CMD_DEAL)
        deal(w->data);
    if (cmd == CMD_EXIT)
        wm_close(w);
}

static void key(window_t *w, int k, int mods)
{
    if (k == KEY_F2)
        deal(w->data);
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *patience_launch(const char *arg)
{
    window_t *w = wm_create("Patience", ICON_PATIENCE);
    if (!w)
        return NULL;
    game_t *g = kzalloc(sizeof *g);
    deal(g);
    w->data = g;
    w->bg = FELT;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->min_w = 2 * MARGIN + 7 * CW + 6 * GAP;
    w->min_h = 400;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_command = command;
    w->on_destroy = destroy;
    wm_set_client_size(w, w->min_w, MIN(470, scr_h - 80));
    wm_move(w, 100, 40);
    return w;
}
