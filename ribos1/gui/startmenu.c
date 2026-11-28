/* RibOS - the Start menu in the XP look: a header with the user's picture
 * and name, pinned and often-used programs on the left (with All Programs at
 * the bottom), places and tools on a blue column on the right, and Log Off
 * and Turn Off Computer along the bottom.
 *
 * It is an ordinary menu_t: the items' flags say where each one goes
 * (MI_PINNED, MI_RIGHT, MI_FOOTER, MI_ALLPROG); menu.c asks this file where
 * the items are and how to draw them. */
#include "wm_internal.h"

#define SM_W       380
#define LEFT_W     190
#define HEADER_H   60
#define FOOTER_H   42
#define PIN_H      44
#define MFU_H      36
#define RIGHT_H    28
#define ALL_H      36
#define SEP_H      9

static bool is_sep(const menu_item_t *it) { return !strcmp(it->label, "-"); }

static int item_h(const menu_item_t *it)
{
    if (it->flags & MI_FOOTER)
        return FOOTER_H - 8;
    if (is_sep(it))
        return SEP_H;
    if (it->flags & MI_RIGHT)
        return RIGHT_H;
    if (it->flags & MI_PINNED)
        return PIN_H;
    if (it->flags & MI_ALLPROG)
        return ALL_H;
    return MFU_H;
}

static int column_h(const menu_t *m, bool right)
{
    int h = 6;
    for (int i = 0; i < m->count; i++) {
        const menu_item_t *it = &m->items[i];
        if (!(it->flags & MI_FOOTER) && !!(it->flags & MI_RIGHT) == right)
            h += item_h(it);
    }
    return h;
}

static void st_size(int *w, int *h);
static void st_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h);
static int st_hit(const menu_t *m, int px, int py);
static void st_draw(const menu_t *m, int px, int py, int hover);
static void sa_size(int *w, int *h);
static void sa_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h);
static int sa_hit(const menu_t *m, int px, int py);
static void sa_draw(const menu_t *m, int px, int py, int hover);

void startxp_size(const menu_t *m, int *w, int *h)
{
    if (theme.ten) {
        st_size(w, h);
        return;
    }
    if (theme.aero) {
        sa_size(w, h);
        return;
    }
    *w = SM_W;
    *h = HEADER_H + MAX(column_h(m, false), column_h(m, true)) + FOOTER_H;
}

/* where item i is, relative to the menu's top-left corner */
void startxp_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h)
{
    if (theme.ten) {
        st_item_rect(m, i, x, y, w, h);
        return;
    }
    if (theme.aero) {
        sa_item_rect(m, i, x, y, w, h);
        return;
    }
    const menu_item_t *it = &m->items[i];
    int body = HEADER_H + MAX(column_h(m, false), column_h(m, true));
    if (it->flags & MI_FOOTER) {
        int right = SM_W - 8;
        for (int k = m->count - 1; k >= 0; k--) {
            if (!(m->items[k].flags & MI_FOOTER))
                continue;
            int iw = gfx_text_width(m->items[k].label) + 40;
            right -= iw;
            if (k == i) {
                *x = right;
                *y = body + 4;
                *w = iw;
                *h = FOOTER_H - 8;
                return;
            }
            right -= 4;
        }
    }
    bool right_col = it->flags & MI_RIGHT;
    int yy = HEADER_H + 3;
    if (!right_col && (it->flags & MI_ALLPROG)) {        /* pinned to the bottom of the column */
        *x = 0;
        *y = body - ALL_H - 3;
        *w = LEFT_W;
        *h = ALL_H;
        return;
    }
    for (int k = 0; k < m->count; k++) {
        const menu_item_t *o = &m->items[k];
        if ((o->flags & MI_FOOTER) || !!(o->flags & MI_RIGHT) != right_col)
            continue;
        if (k == i)
            break;
        yy += item_h(o);
    }
    *x = right_col ? LEFT_W : 0;
    *y = yy;
    *w = right_col ? SM_W - LEFT_W : LEFT_W;
    *h = item_h(it);
}

int startxp_hit(const menu_t *m, int px, int py)
{
    if (theme.ten)
        return st_hit(m, px, py);
    if (theme.aero)
        return sa_hit(m, px, py);
    for (int i = 0; i < m->count; i++) {
        if (is_sep(&m->items[i]))
            continue;
        int x, y, w, h;
        startxp_item_rect(m, i, &x, &y, &w, &h);
        if (px >= x && px < x + w && py >= y && py < y + h)
            return i;
    }
    return -1;
}

static void split(const char *label, char *a, char *b)
{
    const char *nl = strchr(label, '\n');
    size_t n = nl ? (size_t)(nl - label) : strlen(label);
    n = MIN(n, (size_t)63);
    memcpy(a, label, n);
    a[n] = 0;
    strlcpy(b, nl ? nl + 1 : "", 64);
}

/* the user's picture: drawn from a few simple scenes */
void user_picture(int x, int y, int size, int which)
{
    int s = size;
    switch (which % 6) {
    case 0:                                         /* a flower */
        gfx_gradient(x, y, s, s, 0x9BD3F7, 0xDDF2FF);
        for (int i = 0; i < 6; i++) {
            double a = i * K_PI / 3;
            gfx_fill_circle(x + s / 2 + (int)(s / 5 * k_cos(a)), y + s / 2 - 2 + (int)(s / 5 * k_sin(a)), s / 6, 0xF26FA8);
        }
        gfx_fill_circle(x + s / 2, y + s / 2 - 2, s / 8, 0xFFD23C);
        gfx_fill(x + s / 2 - 1, y + s / 2 + s / 6, 3, s / 3, 0x3F8F2A);
        break;
    case 1:                                         /* a sunset over the sea */
        gfx_gradient(x, y, s, s * 2 / 3, 0xF5A341, 0xF7D27A);
        gfx_fill_circle(x + s / 2, y + s * 2 / 3, s / 5, 0xFFF0A0);
        gfx_gradient(x, y + s * 2 / 3, s, s - s * 2 / 3, 0x2C6FB8, 0x123E7A);
        break;
    case 2:                                         /* a football */
        gfx_gradient(x, y, s, s, 0x4CA64C, 0x2A7A2A);
        gfx_fill_circle(x + s / 2, y + s / 2, s / 3, COL_WHITE);
        gfx_fill_circle(x + s / 2, y + s / 2, s / 9, COL_BLACK);
        for (int i = 0; i < 5; i++) {
            double a = i * 2 * K_PI / 5;
            gfx_fill_circle(x + s / 2 + (int)(s / 4 * k_cos(a)), y + s / 2 + (int)(s / 4 * k_sin(a)), s / 14, COL_BLACK);
        }
        break;
    case 3:                                         /* a planet */
        gfx_fill(x, y, s, s, 0x0A0A30);
        gfx_fill_circle(x + s / 2, y + s / 2, s / 4, 0xE0A050);
        gfx_line(x + 4, y + s / 2 + 6, x + s - 4, y + s / 2 - 6, 0xF0E0B0);
        gfx_line(x + 4, y + s / 2 + 7, x + s - 4, y + s / 2 - 5, 0xF0E0B0);
        gfx_pixel(x + 6, y + 6, COL_WHITE);
        gfx_pixel(x + s - 9, y + 12, COL_WHITE);
        break;
    case 4:                                         /* a fish */
        gfx_gradient(x, y, s, s, 0x2FA3D6, 0x0C5C9A);
        gfx_fill_circle(x + s / 2 - 2, y + s / 2, s / 5, 0xFF8A20);
        for (int i = 0; i < s / 5; i++)
            gfx_vline(x + s / 2 + s / 6 + i, y + s / 2 - i, 2 * i + 1, 0xFF8A20);
        gfx_fill(x + s / 2 - s / 8, y + s / 2 - 3, 3, 3, COL_BLACK);
        break;
    default:                                        /* mountains */
        gfx_gradient(x, y, s, s, 0x6FB0F0, 0xC8E4FF);
        for (int i = 0; i < s; i++) {
            int h1 = s / 2 - ABS_DIFF(i, s / 3) * 2 / 3, h2 = s / 3 - ABS_DIFF(i, s * 3 / 4) / 2;
            int top = s - MAX(h1, h2);
            gfx_vline(x + i, y + top, s - top, h1 >= h2 ? 0x55606C : 0x3E4852);
            if (h1 >= h2 && h1 > s / 2 - 6)
                gfx_vline(x + i, y + top, 3, COL_WHITE);
        }
        break;
    }
}

static void all_programs_arrow(int x, int y)
{
    gfx_fill(x, y, 16, 16, 0x2E9A2E);
    ui_round_outline(x, y, 16, 16, 0x1E6A1E);
    for (int i = 0; i < 5; i++)
        gfx_vline(x + 6 + i, y + 3 + i, 10 - 2 * i, COL_WHITE);
}

void startxp_draw(const menu_t *m, int px, int py, int hover)
{
    if (theme.ten) {
        st_draw(m, px, py, hover);
        return;
    }
    if (theme.aero) {
        sa_draw(m, px, py, hover);
        return;
    }
    int w, h;
    startxp_size(m, &w, &h);
    int body_y = py + HEADER_H, body_h = h - HEADER_H - FOOTER_H;
    /* header, rounded at the top */
    static const int inset[5] = { 5, 3, 2, 1, 1 };
    for (int j = 0; j < HEADER_H; j++) {
        int in = j < 5 ? inset[j] : 0;
        gfx_hline(px + in, py + j, w - 2 * in,
                  j < 2 ? theme.cap_top : color_mix(theme.cap_mid, theme.cap_bottom, j * 256 / HEADER_H));
    }
    gfx_fill(px + 8, py + 6, 48, 48, COL_WHITE);
    ui_round_outline(px + 7, py + 5, 50, 50, color_mix(theme.cap_mid, COL_WHITE, 100));
    user_picture(px + 10, py + 8, 44, current_user_picture());
    gfx_text_font(&font_large_bold, px + 67, py + 19, current_user_name(), theme.cap_text_shadow);
    gfx_text_font(&font_large_bold, px + 66, py + 18, current_user_name(), theme.title_active_text);
    /* the orange line under the header */
    gfx_hline(px, body_y, w, 0xE79A3C);
    gfx_hline(px, body_y + 1, w, 0xF7C873);
    /* columns */
    gfx_fill(px, body_y + 2, LEFT_W, body_h - 2, COL_WHITE);
    uint32_t right_bg = theme.title_active_text == COL_BLACK ? 0xEDEDF2 : color_mix(theme.pane_top, COL_WHITE, 150);
    gfx_fill(px + LEFT_W, body_y + 2, w - LEFT_W, body_h - 2, right_bg);
    gfx_vline(px + LEFT_W, body_y + 2, body_h - 2, color_mix(theme.pane_top, COL_WHITE, 60));
    /* footer */
    gfx_gradient(px, body_y + body_h, w, FOOTER_H, theme.cap_mid, theme.cap_bottom);
    gfx_rect(px, py + 5, w, h - 5, color_mix(theme.frame, COL_BLACK, 50));

    for (int i = 0; i < m->count; i++) {
        const menu_item_t *it = &m->items[i];
        int x, y, iw, ih;
        startxp_item_rect(m, i, &x, &y, &iw, &ih);
        x += px;
        y += py;
        if (is_sep(it)) {
            int sx = x + 10, sw = iw - 20;
            for (int k = 0; k < sw; k++)
                gfx_pixel(sx + k, y + SEP_H / 2, color_mix(COL_WHITE, 0xC5C2B8, 256 - ABS_DIFF(k * 2, sw) * 256 / MAX(sw, 1)));
            continue;
        }
        bool hot = i == hover, footer = it->flags & MI_FOOTER;
        uint32_t fg = footer ? theme.title_active_text : hot ? theme.highlight_text : COL_BLACK;
        if (hot && !footer)
            gfx_fill(x + 2, y + 1, iw - 4, ih - 2, theme.highlight);
        if (hot && footer)
            gfx_fill(x, y, iw, ih, color_mix(theme.cap_mid, COL_WHITE, 60));
        char a[64], b[64];
        split(it->label, a, b);
        if (footer) {
            icon_draw(it->icon == ICON_NONE ? ICON_SHUTDOWN : it->icon, x + 2, y + 1);
            gfx_text(x + 36, y + (ih - FONT_H) / 2, a, fg, COL_NONE);
        } else if (it->flags & MI_RIGHT) {
            icon_draw_small(it->icon, x + 8, y + (ih - 16) / 2);
            if (it->flags & MI_DEFAULT)
                gfx_text_bold(x + 30, y + (ih - FONT_H) / 2, a, hot ? fg : 0x0A246A);
            else
                gfx_text(x + 30, y + (ih - FONT_H) / 2, a, hot ? fg : 0x0A246A, COL_NONE);
            if (it->sub)
                ui_arrow(x + iw - 12, y + ih / 2 - 1, 3, fg);
        } else if (it->flags & MI_ALLPROG) {
            gfx_text_bold(x + iw / 2 - gfx_bold_width(a) / 2 - 10, y + (ih - FONT_H) / 2, a, fg);
            all_programs_arrow(x + iw / 2 + gfx_bold_width(a) / 2, y + (ih - 16) / 2);
        } else {
            icon_draw(it->icon, x + 6, y + (ih - 32) / 2);
            if (b[0]) {
                gfx_text_bold(x + 44, y + ih / 2 - FONT_H + 2, a, fg);
                gfx_text(x + 44, y + ih / 2 + 1, b, hot ? fg : 0x7F7F7F, COL_NONE);
            } else if (it->flags & MI_DEFAULT) {
                gfx_text_bold(x + 44, y + (ih - FONT_H) / 2, a, fg);
            } else {
                gfx_text(x + 44, y + (ih - FONT_H) / 2, a, fg, COL_NONE);
            }
        }
    }
}

/* ---- the Aero look's Start menu ------------------------------------------------------
 * Programs on a white panel on the left with All Programs and the search box
 * under it; the user's picture, places and tools on the glass on the right,
 * with Shut down at the bottom. Typing searches: the left panel then lists
 * what matches (shell_start_search builds it), and Enter starts the first. */

#define SA_W      410
#define SA_LEFT   250
#define SA_M      7
#define SA_ROW    34
#define SA_RROW   29
#define SA_SEARCH 26

static char query[40];
static int qlen;

const char *start_query(void) { return query; }

static int sa_h(void) { return MIN(470, scr_h - TASKBAR_H - 4); }

static void sa_size(int *w, int *h)
{
    *w = SA_W;
    *h = sa_h();
}

static int left_bottom(void) { return sa_h() - SA_M - SA_SEARCH - 14; }    /* where the white panel ends */

static void sa_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h)
{
    const menu_item_t *it = &m->items[i];
    int rx = SA_M + SA_LEFT + 8, rw = SA_W - rx - SA_M;
    if (it->flags & MI_FOOTER) {
        int k = 0;
        for (int j = 0; j < i; j++)
            k += (m->items[j].flags & MI_FOOTER) != 0;
        *y = sa_h() - SA_M - 26;
        *h = 24;
        *w = k == 0 ? 90 : 26;
        *x = k == 0 ? rx + 2 : rx + 2 + 90 + 2 + (k - 1) * 28;
        return;
    }
    if (it->flags & MI_RIGHT) {
        int yy = SA_M + 66;
        for (int j = 0; j < i; j++) {
            const menu_item_t *o = &m->items[j];
            if ((o->flags & MI_RIGHT) && !(o->flags & MI_FOOTER))
                yy += is_sep(o) ? 8 : SA_RROW;
        }
        *x = rx;
        *y = yy;
        *w = rw;
        *h = is_sep(it) ? 8 : SA_RROW;
        return;
    }
    if (it->flags & MI_ALLPROG) {
        *x = SA_M + 4;
        *y = left_bottom() - 30;
        *w = SA_LEFT - 8;
        *h = 28;
        return;
    }
    int yy = SA_M + 6;
    for (int j = 0; j < i; j++) {
        const menu_item_t *o = &m->items[j];
        if (!(o->flags & (MI_RIGHT | MI_FOOTER | MI_ALLPROG)))
            yy += is_sep(o) ? 9 : SA_ROW;
    }
    *x = SA_M + 4;
    *y = yy;
    *w = SA_LEFT - 8;
    *h = is_sep(it) ? 9 : SA_ROW;
}

static int sa_hit(const menu_t *m, int px, int py)
{
    for (int i = 0; i < m->count; i++) {
        if (is_sep(&m->items[i]) || (m->items[i].flags & MI_DISABLED))
            continue;
        int x, y, w, h;
        sa_item_rect(m, i, &x, &y, &w, &h);
        if (!(m->items[i].flags & (MI_RIGHT | MI_FOOTER | MI_ALLPROG)) && y + h > left_bottom() - 34)
            continue;                       /* hidden under All Programs */
        if (px >= x && px < x + w && py >= y && py < y + h)
            return i;
    }
    return -1;
}

static void sa_draw(const menu_t *m, int px, int py, int hover)
{
    int w, h;
    sa_size(&w, &h);
    /* glass all round, then the white panel */
    gfx_shadow(px, py, w, h, 10, 150);
    gfx_glass_round(px, py, w, h, theme.glass, 150, 6, 6);
    gfx_gradient_alpha(px + 1, py + 1, w - 2, 30, COL_WHITE, COL_WHITE, 70, 0);
    gfx_round_outline_alpha(px, py, w, h, 6, 0x0A1420, 210);
    gfx_round_outline_alpha(px + 1, py + 1, w - 2, h - 2, 5, COL_WHITE, 90);
    int lb = left_bottom();
    gfx_fill(px + SA_M, py + SA_M, SA_LEFT, lb - SA_M, COL_WHITE);
    gfx_rect(px + SA_M - 1, py + SA_M - 1, SA_LEFT + 2, lb - SA_M + 2, 0x52637A);
    /* the search box */
    int sx = px + SA_M + 6, sy = py + lb + 10, sw = SA_LEFT - 12;
    gfx_fill(sx, sy, sw, SA_SEARCH - 4, COL_WHITE);
    gfx_rect(sx - 1, sy - 1, sw + 2, SA_SEARCH - 2, 0x8A9AB0);
    if (qlen) {
        gfx_text(sx + 6, sy + 3, query, COL_BLACK, COL_NONE);
        gfx_vline(sx + 7 + gfx_text_width(query), sy + 3, FONT_H - 2, COL_BLACK);
    } else {
        gfx_text(sx + 6, sy + 3, "Search programs and files", 0x6D6D6D, COL_NONE);
    }
    icon_draw_small(ICON_FIND, sx + sw - 20, sy + 3);
    /* the user's picture, framed, at the top right */
    int rx = px + SA_M + SA_LEFT + 8, rw = w - (rx - px) - SA_M;
    int pic = 48, pxx = rx + (rw - pic) / 2;
    gfx_round_alpha(pxx - 5, py + 6, pic + 10, pic + 10, 5, COL_WHITE, 120);
    gfx_round_outline_alpha(pxx - 5, py + 6, pic + 10, pic + 10, 5, 0x0A1420, 180);
    user_picture(pxx, py + 11, pic, current_user_picture());

    for (int i = 0; i < m->count; i++) {
        const menu_item_t *it = &m->items[i];
        int x, y, iw, ih;
        sa_item_rect(m, i, &x, &y, &iw, &ih);
        x += px;
        y += py;
        bool hot = i == hover;
        bool right = it->flags & MI_RIGHT, footer = it->flags & MI_FOOTER;
        if (!right && !footer && !(it->flags & MI_ALLPROG) && y + ih > py + lb - 34)
            continue;
        if (is_sep(it)) {
            if (right)
                gfx_fill_alpha(x + 6, y + 4, iw - 12, 1, COL_WHITE, 90);
            else
                gfx_hline(x + 8, y + 4, iw - 16, 0xD6E0EC);
            continue;
        }
        char a[64], b[64];
        split(it->label, a, b);
        if (footer) {
            /* Shut down, and a small button with an arrow */
            gfx_round_alpha(x, y, iw, ih, 3, hot ? 0x7FC4FF : COL_WHITE, hot ? 120 : 50);
            gfx_gradient_alpha(x + 1, y + 1, iw - 2, ih / 2, COL_WHITE, COL_WHITE, 80, 20);
            gfx_round_outline_alpha(x, y, iw, ih, 3, 0x0A1420, 200);
            gfx_round_outline_alpha(x + 1, y + 1, iw - 2, ih - 2, 2, COL_WHITE, 90);
            if (iw > 40)
                gfx_text_glow(x + (iw - gfx_text_width(a)) / 2, y + (ih - FONT_H) / 2, a, false, COL_WHITE, 0x10203A, 120);
            else
                ui_arrow(x + iw / 2, y + ih / 2 - 1, 3, COL_WHITE);
            continue;
        }
        if (right) {
            if (hot) {
                gfx_round_alpha(x + 2, y + 1, iw - 4, ih - 2, 3, COL_WHITE, 60);
                gfx_round_outline_alpha(x + 2, y + 1, iw - 4, ih - 2, 3, COL_WHITE, 120);
            }
            gfx_text_glow(x + 12, y + (ih - FONT_H) / 2, a, false, COL_WHITE, 0x10203A, 140);
            if (it->sub)
                ui_arrow(x + iw - 12, y + ih / 2 - 1, 3, COL_WHITE);
            continue;
        }
        if (hot && !(it->flags & MI_DISABLED)) {
            gfx_round_alpha(x + 2, y + 1, iw - 4, ih - 2, 3, 0xDCEBFC, 255);
            gfx_round_outline_alpha(x + 2, y + 1, iw - 4, ih - 2, 3, 0x7DA2CE, 255);
        }
        if (it->flags & MI_ALLPROG) {
            ui_arrow(x + 16, y + ih / 2 - 1, 3, COL_BLACK);
            gfx_text(x + 30, y + (ih - FONT_H) / 2, a, COL_BLACK, COL_NONE);
            continue;
        }
        if (it->flags & MI_DISABLED) {
            gfx_text(x + 12, y + (ih - FONT_H) / 2, a, 0x6D6D6D, COL_NONE);
            continue;
        }
        if (it->icon != ICON_NONE)
            icon_draw(it->icon, x + 6, y + (ih - 32) / 2);
        if (b[0]) {
            gfx_text(x + 46, y + ih / 2 - FONT_H + 1, a, COL_BLACK, COL_NONE);
            gfx_text(x + 46, y + ih / 2, b, 0x6D6D6D, COL_NONE);
        } else {
            gfx_text(x + 46, y + (ih - FONT_H) / 2, a, COL_BLACK, COL_NONE);
        }
        if (it->sub)
            ui_arrow(x + iw - 12, y + ih / 2 - 1, 3, COL_BLACK);
    }
}

/* typing in the Start menu: true if the key was the search box's */
bool start_search_key(int key)
{
    if (key == KEY_BACKSPACE) {
        if (!qlen)
            return true;
        query[--qlen] = 0;
    } else if (key == KEY_ESC) {
        if (!qlen)
            return false;
        qlen = 0;
        query[0] = 0;
    } else if (key >= 32 && key < 127 && qlen < (int)sizeof query - 1) {
        query[qlen++] = (char)key;
        query[qlen] = 0;
    } else {
        return false;
    }
    shell_start_search(query);
    return true;
}

void start_search_clear(void)
{
    qlen = 0;
    query[0] = 0;
}

/* ---- the RibOS 10 Start menu ------------------------------------------------------------
 * A rail of icons down the left (the user, Documents, Pictures, Settings and
 * Power), the list of programs with All apps, and tiles in groups on the
 * right. While typing in the taskbar's search box, the list shows matches and
 * the tiles go. */

#define ST_RAIL  48
#define ST_LIST  250
#define ST_TILE  96
#define ST_GAP   4
#define ST_ROW   36
#define ST_GROUP 30

static int st_tiles_w(void) { return 3 * ST_TILE + 2 * ST_GAP + 32; }
static int st_h(void) { return MIN(560, scr_h - TASKBAR_H); }
static bool st_dark(void) { return theme.bar_text == COL_WHITE; }

static void st_size(int *w, int *h)
{
    *w = ST_RAIL + ST_LIST + (start_query()[0] ? 0 : st_tiles_w());
    *h = st_h();
}

static void st_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h)
{
    const menu_item_t *it = &m->items[i];
    if (it->flags & (MI_RIGHT | MI_FOOTER)) {        /* the rail, from the bottom up */
        int below = 0;
        for (int j = i + 1; j < m->count; j++)
            below += (m->items[j].flags & (MI_RIGHT | MI_FOOTER)) != 0;
        *x = 0;
        *w = ST_RAIL;
        *h = 44;
        *y = st_h() - 4 - (below + 1) * 44;
        return;
    }
    if (it->flags & (MI_TILE | MI_GROUP)) {
        int tx = ST_RAIL + ST_LIST + 16, yy = 12, col = 0;
        for (int j = 0; j <= i; j++) {
            const menu_item_t *o = &m->items[j];
            if (o->flags & MI_GROUP) {
                if (col)
                    yy += ST_TILE + ST_GAP;
                if (j == i) {
                    *x = tx;
                    *y = yy;
                    *w = st_tiles_w() - 32;
                    *h = ST_GROUP;
                    return;
                }
                yy += ST_GROUP + 8;
                col = 0;
            } else if (o->flags & MI_TILE) {
                if (j == i) {
                    *x = tx + col * (ST_TILE + ST_GAP);
                    *y = yy;
                    *w = *h = ST_TILE;
                    return;
                }
                if (++col == 3) {
                    col = 0;
                    yy += ST_TILE + ST_GAP;
                }
            }
        }
    }
    int yy = 12;
    if (start_query()[0])
        yy += 30;                                   /* "Best match" */
    for (int j = 0; j < i; j++) {
        const menu_item_t *o = &m->items[j];
        if (!(o->flags & (MI_RIGHT | MI_FOOTER | MI_TILE | MI_GROUP)))
            yy += ST_ROW;
    }
    *x = ST_RAIL;
    *y = yy;
    *w = ST_LIST;
    *h = ST_ROW;
}

static int st_hit(const menu_t *m, int px, int py)
{
    for (int i = 0; i < m->count; i++) {
        if (m->items[i].flags & (MI_DISABLED | MI_GROUP))
            continue;
        if (start_query()[0] && (m->items[i].flags & MI_TILE))
            continue;
        int x, y, w, h;
        st_item_rect(m, i, &x, &y, &w, &h);
        if (px >= x && px < x + w && py >= y && py < y + h)
            return i;
    }
    return -1;
}

/* tiles take colours from the accent, a little different each */
static uint32_t tile_color(int i)
{
    static const int shade[6] = { 0, 30, -30, 15, -15, 45 };
    int s = shade[i % 6];
    return s >= 0 ? color_mix(theme.accent, COL_WHITE, s) : color_mix(theme.accent, COL_BLACK, -s);
}

static void st_draw(const menu_t *m, int px, int py, int hover)
{
    int w, h;
    st_size(&w, &h);
    bool dark = st_dark();
    uint32_t bg = dark ? 0x1F1F1F : 0xE6E6E6, fg = dark ? COL_WHITE : COL_BLACK;
    uint32_t rail = dark ? 0x171717 : 0xDADADA, hot_bg = dark ? 0x3A3A3A : 0xC8C8C8;
    gfx_shadow(px, py, w, h, 10, 140);
    gfx_fill(px, py, w, h, bg);
    gfx_fill(px, py, ST_RAIL, h, rail);
    /* the rail's menu glyph at the top */
    for (int k = 0; k < 3; k++)
        gfx_hline(px + 16, py + 18 + k * 5, 16, fg);
    if (start_query()[0])
        gfx_text_bold(px + ST_RAIL + 12, py + 18, "Best match", fg);

    int tile_no = 0;
    for (int i = 0; i < m->count; i++) {
        const menu_item_t *it = &m->items[i];
        if (start_query()[0] && (it->flags & (MI_TILE | MI_GROUP)))
            continue;
        int x, y, iw, ih;
        st_item_rect(m, i, &x, &y, &iw, &ih);
        x += px;
        y += py;
        bool hot = i == hover;
        char a[64], b[64];
        split(it->label, a, b);
        if (it->flags & MI_GROUP) {
            gfx_text(x + 2, y + (ih - FONT_H) / 2 + 4, a, fg, COL_NONE);
            continue;
        }
        if (it->flags & MI_TILE) {
            uint32_t c = tile_color(tile_no++);
            gfx_fill(x, y, iw, ih, hot ? color_mix(c, COL_WHITE, 40) : c);
            if (hot)
                gfx_rect(x, y, iw, ih, color_mix(c, COL_WHITE, 140));
            icon_draw(it->icon, x + (iw - 32) / 2, y + (ih - 32) / 2 - 8);
            gfx_set_view(x + 6, y + ih - FONT_H - 6, iw - 12, FONT_H);
            gfx_text_ellipsis(0, 0, iw - 12, a, false, COL_WHITE);
            gfx_reset_view();
            continue;
        }
        if (it->flags & (MI_RIGHT | MI_FOOTER)) {
            if (hot)
                gfx_fill(x, y, iw, ih, hot_bg);
            icon_draw_small(it->icon, x + (iw - 16) / 2, y + (ih - 16) / 2);
            continue;
        }
        if (hot && !(it->flags & MI_DISABLED))
            gfx_fill(x, y, iw, ih, hot_bg);
        if (it->flags & MI_DISABLED) {
            gfx_text(x + 12, y + (ih - FONT_H) / 2, a, dark ? 0xA0A0A0 : 0x606060, COL_NONE);
            continue;
        }
        if (it->flags & MI_ALLPROG) {
            gfx_fill(x + 8, y + 4, 28, 28, theme.accent);
            icon_draw_small(it->icon, x + 14, y + 10);
            gfx_text(x + 46, y + (ih - FONT_H) / 2, a, fg, COL_NONE);
            ui_arrow(x + iw - 14, y + ih / 2 - 1, 3, fg);
            continue;
        }
        gfx_fill(x + 8, y + 4, 28, 28, theme.accent);      /* each program on a small square */
        if (it->icon != ICON_NONE)
            icon_draw_small(it->icon, x + 14, y + 10);
        gfx_text(x + 46, y + (ih - FONT_H) / 2, a, fg, COL_NONE);
        if (it->sub)
            ui_arrow(x + iw - 14, y + ih / 2 - 1, 3, fg);
    }
    /* a label for the rail item under the pointer */
    if (hover >= 0 && (m->items[hover].flags & (MI_RIGHT | MI_FOOTER))) {
        int x, y, iw, ih;
        st_item_rect(m, hover, &x, &y, &iw, &ih);
        const char *label = m->items[hover].label;
        int lw = gfx_text_width(label) + 16;
        gfx_fill(px + ST_RAIL, py + y + 8, lw, ih - 16, hot_bg);
        gfx_text(px + ST_RAIL + 8, py + y + (ih - FONT_H) / 2, label, fg, COL_NONE);
    }
}
