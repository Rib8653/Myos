/* RibOS - widgets in the 3D style: buttons, scroll bars, check boxes,
 * radio buttons, group boxes and list boxes. */
#include "gui.h"

bool ui_hit(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

void ui_bevel(int x, int y, int w, int h, bool raised)
{
    uint32_t tl = raised ? theme.light : theme.shadow, br = raised ? theme.shadow : theme.light;
    gfx_hline(x, y, w, tl);
    gfx_vline(x, y, h, tl);
    gfx_hline(x, y + h - 1, w, br);
    gfx_vline(x + w - 1, y, h, br);
    if (raised) {
        gfx_hline(x + 1, y + 1, w - 2, tl);
        gfx_vline(x + 1, y + 1, h - 2, tl);
        gfx_hline(x + 1, y + h - 2, w - 2, br);
        gfx_vline(x + w - 2, y + 1, h - 2, br);
    }
}

void ui_button(int x, int y, int w, int h, const char *label, bool pressed, bool is_default)
{
    /* black outline with clipped corners, then a raised (or pushed) face */
    gfx_fill(x + 1, y + 1, w - 2, h - 2, theme.face);
    gfx_hline(x + 1, y, w - 2, COL_BLACK);
    gfx_hline(x + 1, y + h - 1, w - 2, COL_BLACK);
    gfx_vline(x, y + 1, h - 2, COL_BLACK);
    gfx_vline(x + w - 1, y + 1, h - 2, COL_BLACK);
    int in = 1;
    if (is_default) {
        gfx_rect(x + 1, y + 1, w - 2, h - 2, COL_BLACK);
        in = 2;
    }
    if (pressed) {
        gfx_hline(x + in, y + in, w - 2 * in, theme.shadow);
        gfx_vline(x + in, y + in, h - 2 * in, theme.shadow);
    } else {
        ui_bevel(x + in, y + in, w - 2 * in, h - 2 * in, true);
    }
    int off = pressed ? 1 : 0;
    gfx_text_center(x + off, y + (h - FONT_H) / 2 + off, w, label, COL_BLACK, COL_NONE);
}

static void arrow(int x, int y, int dir)    /* 0 up, 1 down */
{
    int cx = x + SCROLLBAR_W / 2;
    for (int i = 0; i < 4; i++) {
        int row = dir == 0 ? y + 6 + i : y + 9 - i;
        gfx_hline(cx - i, row, 2 * i + 1, COL_BLACK);
    }
}

static void arrow_button(int x, int y, int dir)
{
    gfx_fill(x, y, SCROLLBAR_W, SCROLLBAR_W, theme.face);
    gfx_rect(x, y, SCROLLBAR_W, SCROLLBAR_W, COL_BLACK);
    ui_bevel(x + 1, y + 1, SCROLLBAR_W - 2, SCROLLBAR_W - 2, true);
    arrow(x, y, dir);
}

static void thumb_geometry(int y, int h, int total, int visible, int pos, int *ty, int *th)
{
    int track = h - 2 * SCROLLBAR_W;
    *th = MIN(SCROLLBAR_W, track);
    int range = total - visible;
    *ty = y + SCROLLBAR_W + (range > 0 ? (track - *th) * MIN(pos, range) / range : 0);
}

void ui_scrollbar(int x, int y, int h, int total, int visible, int pos)
{
    gfx_dither(x, y, SCROLLBAR_W, h, theme.face, COL_WHITE);
    gfx_rect(x, y, SCROLLBAR_W, h, COL_BLACK);
    arrow_button(x, y, 0);
    arrow_button(x, y + h - SCROLLBAR_W, 1);
    if (total > visible && h > 3 * SCROLLBAR_W) {
        int ty, th;
        thumb_geometry(y, h, total, visible, pos, &ty, &th);
        gfx_fill(x, ty, SCROLLBAR_W, th, theme.face);
        gfx_rect(x, ty, SCROLLBAR_W, th, COL_BLACK);
        ui_bevel(x + 1, ty + 1, SCROLLBAR_W - 2, th - 2, true);
    }
}

int ui_scrollbar_click(int px, int py, int x, int y, int h, int total, int visible, int pos)
{
    if (!ui_hit(px, py, x, y, SCROLLBAR_W, h))
        return -1;
    int max = MAX(total - visible, 0);
    if (py < y + SCROLLBAR_W)
        pos--;
    else if (py >= y + h - SCROLLBAR_W)
        pos++;
    else {
        int ty, th;
        thumb_geometry(y, h, total, visible, pos, &ty, &th);
        if (py < ty)
            pos -= visible;
        else if (py >= ty + th)
            pos += visible;
        else
            return pos;
    }
    return CLAMP(pos, 0, max);
}

void ui_sunken(int x, int y, int w, int h, uint32_t fill)
{
    gfx_fill(x, y, w, h, fill);
    gfx_hline(x, y, w, theme.shadow);
    gfx_vline(x, y, h, theme.shadow);
    gfx_hline(x, y + h - 1, w, theme.light);
    gfx_vline(x + w - 1, y, h, theme.light);
    gfx_rect(x + 1, y + 1, w - 2, h - 2, COL_BLACK);
}

void ui_checkbox(int x, int y, const char *label, bool checked)
{
    gfx_fill(x, y + 2, 13, 13, COL_WHITE);
    gfx_rect(x, y + 2, 13, 13, COL_BLACK);
    if (checked) {
        gfx_line(x + 2, y + 4, x + 10, y + 12, COL_BLACK);
        gfx_line(x + 10, y + 4, x + 2, y + 12, COL_BLACK);
    }
    gfx_text(x + 20, y, label, COL_BLACK, COL_NONE);
}

void ui_radio(int x, int y, const char *label, bool checked)
{
    gfx_fill_circle(x + 6, y + 8, 6, COL_WHITE);
    gfx_circle(x + 6, y + 8, 6, COL_BLACK);
    if (checked)
        gfx_fill_circle(x + 6, y + 8, 3, COL_BLACK);
    gfx_text(x + 20, y, label, COL_BLACK, COL_NONE);
}

void ui_groupbox(int x, int y, int w, int h, const char *label)
{
    gfx_rect(x, y + 8, w, h - 8, COL_BLACK);
    int lw = gfx_text_width(label);
    uint32_t bg = gfx_get_pixel(x + 10, y);
    gfx_fill(x + 8, y, lw + 8, FONT_H, bg);
    gfx_text(x + 12, y, label, COL_BLACK, COL_NONE);
}

void ui_list(int x, int y, int w, int h, const char *const *items, int count, int sel, int top)
{
    ui_sunken(x, y, w, h, COL_WHITE);
    int rows = (h - 4) / (FONT_H + 2);
    for (int r = 0; r < rows && top + r < count; r++) {
        int i = top + r, ry = y + 2 + r * (FONT_H + 2);
        bool on = i == sel;
        if (on)
            gfx_fill(x + 2, ry, w - 4, FONT_H + 2, theme.highlight);
        gfx_text_n(x + 6, ry + 1, items[i], (w - 12) / FONT_W, on ? theme.highlight_text : COL_BLACK, COL_NONE);
    }
}

int ui_list_hit(int px, int py, int x, int y, int w, int h, int count, int top)
{
    if (!ui_hit(px, py, x + 2, y + 2, w - 4, h - 4))
        return -1;
    int i = top + (py - y - 2) / (FONT_H + 2);
    return i < count ? i : -1;
}

void ui_icon_label(int cx, int y, int max_w, const char *label, bool selected, uint32_t fg, uint32_t bg)
{
    int len = strlen(label), max_c = MAX(max_w / FONT_W, 1);
    int split = len;
    if (len > max_c) {                      /* break at the last space that fits */
        split = -1;
        for (int i = 0; i < len && i <= max_c; i++)
            if (label[i] == ' ')
                split = i;
        if (split < 0)
            split = max_c;
    }
    const char *lines[2] = { label, label + split + (label[split] == ' ' ? 1 : 0) };
    int lens[2] = { MIN(split, max_c), MIN((int)strlen(lines[1]), max_c) };
    int n = split < len ? 2 : 1;
    int w = MAX(lens[0], n > 1 ? lens[1] : 0) * FONT_W;
    if (selected || bg != COL_NONE)
        gfx_fill(cx - w / 2 - 2, y - 1, w + 4, n * FONT_H + 2, selected ? theme.highlight : bg);
    for (int i = 0; i < n; i++)
        gfx_text_n(cx - lens[i] * FONT_W / 2, y + i * FONT_H, lines[i], lens[i],
                   selected ? theme.highlight_text : fg, COL_NONE);
}
