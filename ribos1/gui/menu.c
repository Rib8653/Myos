/* RibOS - menus: a window's menu bar, pop-up (context) menus, submenus that
 * open to the side, and the Start menu with its banner and large icons. */
#include "wm_internal.h"

#define MAX_LEVELS 6
#define SEP_H      8
#define START_ROW  36
#define BANNER_W   24

typedef struct {
    const menu_t *m;
    int x, y, w, h;
    int hover;
    bool start;                 /* the Start menu's first level */
    bool xpstart;               /* ... in the XP look (startmenu.c) */
} popup_t;

static popup_t pop[MAX_LEVELS];
static int npop;
static window_t *target;        /* NULL: the shell (Start menu, desktop, taskbar) */
static window_t *bar_win;
static int bar_idx = -1;
static int press_x, press_y;
static uint32_t opened_at;

bool menu_is_open(void) { return npop > 0; }
bool menu_start_is_open(void) { return npop > 0 && pop[0].start; }

window_t *menu_bar_window(int *idx)
{
    if (!npop || !bar_win)
        return NULL;
    *idx = bar_idx;
    return bar_win;
}

/* ---- items -------------------------------------------------------------------- */

static bool is_sep(const menu_item_t *it) { return !strcmp(it->label, "-"); }

static int item_flags(const menu_item_t *it)
{
    int f = it->flags;
    if (target && target->on_menu_flags && it->cmd)
        f |= target->on_menu_flags(target, it->cmd);
    return f;
}

static bool has_icons(const menu_t *m)
{
    for (int i = 0; i < m->count; i++)
        if (m->items[i].icon != ICON_NONE)
            return true;
    return false;
}

static int row_h(const popup_t *p, int i)
{
    if (is_sep(&p->m->items[i]))
        return SEP_H;
    if (p->start)
        return START_ROW;
    return has_icons(p->m) ? 22 : 18;
}

static void item_rect(const popup_t *p, int i, int *x, int *y, int *w, int *h);

static int text_left(const popup_t *p)
{
    if (p->start)
        return BANNER_W + 4 + 32 + 10;
    return has_icons(p->m) ? 28 : 20;
}

/* label and shortcut ("Close\tAlt+F4") */
static void split_label(const char *label, char *main, char *key)
{
    const char *tab = strchr(label, '\t');
    size_t n = tab ? (size_t)(tab - label) : strlen(label);
    n = MIN(n, (size_t)79);
    memcpy(main, label, n);
    main[n] = 0;
    strlcpy(key, tab ? tab + 1 : "", 32);
}

static void layout(popup_t *p, int ax, int ay, int style)
{
    const menu_t *m = p->m;
    int text_w = 0, key_w = 0, h = 6;
    for (int i = 0; i < m->count; i++) {
        char main[80], key[32];
        split_label(m->items[i].label, main, key);
        int tw = (m->items[i].flags & MI_DEFAULT) ? gfx_bold_width(main) : gfx_text_width(main);
        text_w = MAX(text_w, tw);
        key_w = MAX(key_w, gfx_text_width(key));
        h += row_h(p, i);
    }
    p->w = text_left(p) + text_w + (key_w ? key_w + 24 : 0) + 26;
    p->w = MAX(p->w, p->start ? 170 : 120);
    p->h = h;
    if (p->xpstart)
        startxp_size(m, &p->w, &p->h);
    int x = ax, y = ay;
    if (style == POP_ABOVE || style == POP_START)
        y = ay - p->h;
    if (x + p->w > scr_w)
        x = scr_w - p->w;
    if (y + p->h > scr_h)
        y = scr_h - p->h;
    p->x = MAX(x, 0);
    p->y = MAX(y, 0);
}

static int item_y(const popup_t *p, int i)
{
    int y = p->y + 3;
    for (int k = 0; k < i; k++)
        y += row_h(p, k);
    return y;
}

static void item_rect(const popup_t *p, int i, int *x, int *y, int *w, int *h)
{
    if (p->xpstart) {
        startxp_item_rect(p->m, i, x, y, w, h);
        *x += p->x;
        *y += p->y;
        return;
    }
    *x = p->x;
    *y = item_y(p, i);
    *w = p->w;
    *h = row_h(p, i);
}

static int item_at(const popup_t *p, int x, int y)
{
    if (p->xpstart)
        return ui_hit(x, y, p->x, p->y, p->w, p->h) ? startxp_hit(p->m, x - p->x, y - p->y) : -1;
    if (x < p->x + 3 || x >= p->x + p->w - 3 || y < p->y + 3 || y >= p->y + p->h - 3)
        return -1;
    int iy = p->y + 3;
    for (int i = 0; i < p->m->count; i++) {
        int h = row_h(p, i);
        if (y >= iy && y < iy + h)
            return i;
        iy += h;
    }
    return -1;
}

static int level_at(int x, int y)
{
    for (int l = npop - 1; l >= 0; l--)
        if (ui_hit(x, y, pop[l].x, pop[l].y, pop[l].w, pop[l].h))
            return l;
    return -1;
}

/* ---- opening and closing ---------------------------------------------------------- */

static void open_level(int level, const menu_t *m, int ax, int ay, int style)
{
    popup_t *p = &pop[level];
    memset(p, 0, sizeof *p);
    p->m = m;
    p->hover = -1;
    p->start = style == POP_START;
    p->xpstart = p->start && theme.xp;
    if (p->xpstart && theme.aero && level == 0)
        start_search_clear();
    layout(p, ax, ay, style);
    npop = level + 1;
    wm_invalidate();
}

void menu_popup(window_t *w, const menu_t *m, int x, int y, int style)
{
    if (!m || !m->count)
        return;
    tooltip_hide();
    target = w;
    bar_win = NULL;
    bar_idx = -1;
    press_x = ptr_x;
    press_y = ptr_y;
    opened_at = timer_ms();
    open_level(0, m, x, y, style);
}

int menu_bar_title_x(window_t *w, int i, int *width)
{
    int x = w->cx + 1;
    for (int k = 0; k < i; k++)
        x += gfx_text_width(w->menus[k].title) + 14;
    if (width)
        *width = gfx_text_width(w->menus[i].title) + 14;
    return x;
}

int menu_bar_hit(window_t *w, int x, int y)
{
    if (!w->nmenus || y < menubar_y(w) || y >= menubar_y(w) + MENU_H)
        return -1;
    for (int i = 0; i < w->nmenus; i++) {
        int tw, tx = menu_bar_title_x(w, i, &tw);
        if (x >= tx && x < tx + tw)
            return i;
    }
    return -1;
}

void menu_bar_open(window_t *w, int idx)
{
    menu_popup(w, &w->menus[idx], menu_bar_title_x(w, idx, NULL), menubar_y(w) + MENU_H, POP_BELOW);
    bar_win = w;
    bar_idx = idx;
}

void menu_close(void)
{
    if (npop)
        wm_invalidate();
    npop = 0;
    bar_win = NULL;
    bar_idx = -1;
    target = NULL;
}

void menu_forget(window_t *w)
{
    if (npop && (target == w || bar_win == w))
        menu_close();
}

static void open_sub(int level, int i)
{
    popup_t *p = &pop[level];
    const menu_item_t *it = &p->m->items[i];
    if (!it->sub || level + 1 >= MAX_LEVELS || (item_flags(it) & MI_DISABLED))
        return;
    int rx, ry, rw, rh;
    item_rect(p, i, &rx, &ry, &rw, &rh);
    int ax = rx + rw - 3, ay = ry - 3;
    open_level(level + 1, it->sub, ax, ay, POP_BELOW);
    popup_t *s = &pop[level + 1];
    if (ax + s->w > scr_w) {                     /* no room: open to the left */
        s->x = MAX(p->x - s->w + 3, 0);
    }
}

static void choose(int level, int i)
{
    const menu_item_t *it = &pop[level].m->items[i];
    int flags = item_flags(it);
    if (is_sep(it) || (flags & MI_DISABLED))
        return;
    if (it->sub) {
        if (npop <= level + 1 || pop[level + 1].m != it->sub)
            open_sub(level, i);
        return;
    }
    window_t *t = target;
    int cmd = it->cmd;
    menu_close();
    if (t) {
        if (cmd >= SC_RESTORE && cmd <= SC_CLOSE)
            wm_system_command(t, cmd);
        else if (t->on_command)
            t->on_command(t, cmd);
    } else {
        shell_command(cmd);
    }
    wm_invalidate();
}

/* ---- mouse ------------------------------------------------------------------------ */

void menu_move(void)
{
    int l = level_at(ptr_x, ptr_y);
    if (l < 0) {
        if (bar_win) {
            int t = menu_bar_hit(bar_win, ptr_x, ptr_y);
            if (t >= 0 && t != bar_idx)
                menu_bar_open(bar_win, t);
        }
        return;
    }
    popup_t *p = &pop[l];
    int i = item_at(p, ptr_x, ptr_y);
    if (i >= 0 && is_sep(&p->m->items[i]))
        i = -1;
    bool changed = i != p->hover;
    p->hover = i;
    if (i >= 0) {
        const menu_t *want = p->m->items[i].sub;
        if (npop > l + 1 && pop[l + 1].m != want) {
            npop = l + 1;
            changed = true;
        }
        if (want && npop == l + 1) {
            open_sub(l, i);
            changed = true;
        }
    }
    if (changed)
        wm_invalidate();
}

bool menu_press(void)
{
    int l = level_at(ptr_x, ptr_y);
    if (l >= 0) {
        int i = item_at(&pop[l], ptr_x, ptr_y);
        if (i >= 0)
            choose(l, i);
        return true;
    }
    if (bar_win) {
        int t = menu_bar_hit(bar_win, ptr_x, ptr_y);
        if (t >= 0) {
            if (t == bar_idx)
                menu_close();
            else
                menu_bar_open(bar_win, t);
            return true;
        }
    }
    bool was_start = menu_start_is_open();
    menu_close();
    /* a click on the Start button closes the Start menu rather than opening
     * it again */
    if (was_start && ptr_x < (theme.xp ? 102 : 60) && ptr_y >= scr_h - TASKBAR_H)
        return true;
    return false;
}

/* pressing on a menu title and letting go over an item chooses it */
void menu_release(void)
{
    if (ABS_DIFF(ptr_x, press_x) < 4 && ABS_DIFF(ptr_y, press_y) < 4 && timer_ms() - opened_at < 400)
        return;
    int l = level_at(ptr_x, ptr_y);
    if (l < 0)
        return;
    int i = item_at(&pop[l], ptr_x, ptr_y);
    if (i >= 0 && !pop[l].m->items[i].sub)
        choose(l, i);
}

/* ---- keyboard ----------------------------------------------------------------------- */

static void step(popup_t *p, int dir)
{
    int n = p->m->count, i = p->hover;
    if (i < 0)
        i = dir > 0 ? -1 : n;
    for (int k = 0; k < n; k++) {
        i = (i + dir + n) % n;
        if (!is_sep(&p->m->items[i]))
            break;
    }
    p->hover = i;
}

void menu_key(int key)
{
    if (!npop)
        return;
    int l = npop - 1;
    popup_t *p = &pop[l];
    if (npop == 1 && p->xpstart && theme.aero && start_search_key(key)) {
        /* the search box: the menu was rebuilt; select the first match */
        p->hover = -1;
        startxp_size(p->m, &p->w, &p->h);   /* RibOS 10's tiles go while searching */
        if (start_query()[0])
            for (int i = 0; i < p->m->count; i++)
                if (!(p->m->items[i].flags & (MI_RIGHT | MI_FOOTER | MI_ALLPROG | MI_DISABLED)) && !is_sep(&p->m->items[i])) {
                    p->hover = i;
                    break;
                }
        wm_invalidate();
        return;
    }
    switch (key) {
    case KEY_ESC:
        if (npop > 1)
            npop--;
        else
            menu_close();
        break;
    case KEY_UP:
    case KEY_DOWN:
        step(p, key == KEY_UP ? -1 : 1);
        break;
    case KEY_RIGHT:
        if (p->hover >= 0 && p->m->items[p->hover].sub) {
            open_sub(l, p->hover);
            if (npop > l + 1)
                step(&pop[l + 1], 1);
        } else if (bar_win && bar_win->nmenus) {
            menu_bar_open(bar_win, (bar_idx + 1) % bar_win->nmenus);
            step(&pop[0], 1);
        }
        break;
    case KEY_LEFT:
        if (npop > 1) {
            npop--;
        } else if (bar_win && bar_win->nmenus) {
            int n = bar_win->nmenus;
            menu_bar_open(bar_win, (bar_idx + n - 1) % n);
            step(&pop[0], 1);
        }
        break;
    case KEY_ENTER:
        if (p->hover >= 0) {
            choose(l, p->hover);
            if (npop > l + 1)
                step(&pop[l + 1], 1);
        }
        break;
    default:
        if (key < 127 && isalnum(key)) {        /* the first item starting with the letter */
            int matches = 0, first = -1, next = -1;
            for (int i = 0; i < p->m->count; i++) {
                if (tolower(p->m->items[i].label[0]) != tolower(key) || is_sep(&p->m->items[i]))
                    continue;
                matches++;
                if (first < 0)
                    first = i;
                if (next < 0 && i > p->hover)
                    next = i;
            }
            if (matches == 1) {
                p->hover = first;
                choose(l, first);
                if (npop > l + 1)
                    step(&pop[l + 1], 1);
            } else if (matches > 1) {
                p->hover = next >= 0 ? next : first;
            }
        }
        break;
    }
    wm_invalidate();
}

/* ---- drawing -------------------------------------------------------------------------- */

static void check_mark(int x, int y, uint32_t c, bool radio)
{
    if (radio) {
        gfx_fill_circle(x + 3, y + 3, 3, c);
        return;
    }
    for (int i = 0; i < 7; i++) {
        int cy = y + (i < 3 ? 2 + i : 6 - (i - 2));
        gfx_vline(x + i, cy, 3, c);
    }
}

static void draw_banner(popup_t *p)
{
    int x = p->x + 3, y = p->y + 3, h = p->h - 6;
    for (int j = 0; j < h; j++)
        gfx_hline(x, y + j, BANNER_W - 3, color_mix(theme.title_active2, theme.title_active, j * 256 / MAX(h, 1)));
    if (theme.title_active == theme.title_active2)
        gfx_fill(x, y, BANNER_W - 3, h, color_mix(theme.title_active, COL_BLACK, 64));
    int by = y + h - 6;
    gfx_text_up(x + 2, by, "RibOS", true, 1, COL_WHITE);
    int rw = gfx_bold_width("RibOS ");
    gfx_text_up(x + 2, by - rw, "95", false, 1, theme.face);
}

static void draw_popup(int level)
{
    popup_t *p = &pop[level];
    gfx_reset_view();
    if (p->xpstart) {
        startxp_draw(p->m, p->x, p->y, p->hover);
        return;
    }
    if (theme.ten)
        gfx_shadow(p->x, p->y, p->w, p->h, 6, 90);
    gfx_fill(p->x, p->y, p->w, p->h, theme.menu);
    if (theme.ten) {
        gfx_rect(p->x, p->y, p->w, p->h, 0xCCCCCC);
    } else if (theme.xp) {
        gfx_rect(p->x, p->y, p->w, p->h, 0xACA899);
        gfx_vline(p->x + p->w, p->y + 3, p->h - 2, 0xB0B0B0);
        gfx_hline(p->x + 3, p->y + p->h, p->w - 2, 0xB0B0B0);
    } else {
        ui_window_frame(p->x, p->y, p->w, p->h);
    }
    if (p->start)
        draw_banner(p);
    int left = p->start ? p->x + BANNER_W : p->x + 3;
    int right = p->x + p->w - 3;
    bool icons = has_icons(p->m);
    for (int i = 0; i < p->m->count; i++) {
        const menu_item_t *it = &p->m->items[i];
        int y = item_y(p, i), h = row_h(p, i);
        if (is_sep(it)) {
            if (theme.xp)
                gfx_hline(left + 2, y + SEP_H / 2 - 1, right - left - 4, 0xACA899);
            else
                ui_etched_hline(left + 1, y + SEP_H / 2 - 1, right - left - 2);
            continue;
        }
        int flags = item_flags(it);
        bool hot = i == p->hover, off = flags & MI_DISABLED;
        uint32_t fg = hot && !theme.ten ? theme.highlight_text : theme.menu_text;
        if (hot)
            gfx_fill(left, y, right - left, h, theme.ten ? 0x91C9F7 : theme.highlight);
        if (p->start) {
            icon_draw(it->icon, left + 4, y + (h - 32) / 2);
        } else if (icons && it->icon != ICON_NONE) {
            icon_draw_small(it->icon, left + 3, y + (h - 16) / 2);
        } else if (flags & (MI_CHECKED | MI_RADIO)) {
            if (flags & MI_CHECKED)
                check_mark(left + 6, y + h / 2 - 4, fg, flags & MI_RADIO);
        }
        char main[80], key[32];
        split_label(it->label, main, key);
        int tx = p->x + text_left(p), ty = y + (h - FONT_H) / 2;
        if (off) {
            if (!hot)
                gfx_text(tx + 1, ty + 1, main, theme.hilight, COL_NONE);
            gfx_text(tx, ty, main, theme.shadow, COL_NONE);
        } else if (flags & MI_DEFAULT) {
            gfx_text_bold(tx, ty, main, fg);
        } else {
            gfx_text(tx, ty, main, fg, COL_NONE);
        }
        if (key[0])
            gfx_text(right - 20 - gfx_text_width(key), ty, key, off ? theme.shadow : fg, COL_NONE);
        if (it->sub)
            ui_arrow(right - 9, y + h / 2 - 1, 3, fg);
    }
}

void menu_draw(void)
{
    for (int l = 0; l < npop; l++)
        draw_popup(l);
}
