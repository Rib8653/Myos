/* RibOS - widgets in the 3D style of the mid-1990s: two-level bevels,
 * buttons, check boxes, radio buttons, scroll bars, list boxes, edit
 * fields, tabs, sliders and etched group boxes. */
#include "gui.h"

bool ui_hit(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void edges(int x, int y, int w, int h, uint32_t tl, uint32_t br)
{
    gfx_hline(x, y, w - 1, tl);
    gfx_vline(x, y, h - 1, tl);
    gfx_hline(x, y + h - 1, w, br);
    gfx_vline(x + w - 1, y, h, br);
}

/* ---- the XP look: rounded outlines and soft gradients ------------------------ */

/* a 1-pixel outline with rounded corners */
void ui_round_outline(int x, int y, int w, int h, uint32_t c)
{
    gfx_hline(x + 2, y, w - 4, c);
    gfx_hline(x + 2, y + h - 1, w - 4, c);
    gfx_vline(x, y + 2, h - 4, c);
    gfx_vline(x + w - 1, y + 2, h - 4, c);
    gfx_pixel(x + 1, y + 1, c);
    gfx_pixel(x + w - 2, y + 1, c);
    gfx_pixel(x + 1, y + h - 2, c);
    gfx_pixel(x + w - 2, y + h - 2, c);
}

static void xp_button_face(int x, int y, int w, int h, bool pressed, bool is_default)
{
    if (theme.ten) {                            /* flat grey, outlined in the accent colour when default */
        gfx_fill(x, y, w, h, pressed ? 0xCCE4F7 : 0xE1E1E1);
        gfx_rect(x, y, w, h, pressed ? 0x005499 : is_default ? theme.accent : 0xADADAD);
        if (is_default && !pressed)
            gfx_rect(x + 1, y + 1, w - 2, h - 2, theme.accent);
        return;
    }
    if (pressed) {
        gfx_gradient(x + 1, y + 1, w - 2, h - 2, 0xE3E2DA, 0xF0EFEA);
    } else {
        int split = h * 3 / 4;
        gfx_gradient(x + 1, y + 1, w - 2, split, 0xFFFFFF, 0xF2F1EC);
        gfx_gradient(x + 1, y + 1 + split, w - 2, h - 2 - split, 0xF2F1EC, 0xD6D0C5);
    }
    if (is_default) {
        gfx_rect(x + 1, y + 1, w - 2, h - 2, 0x9DB8EF);
        gfx_hline(x + 2, y + h - 3, w - 4, 0x6C8FD8);
    }
    ui_round_outline(x, y, w, h, theme.border);
}

/* raised: a button; sunken: an edit field or list */
void ui_bevel(int x, int y, int w, int h, bool raised)
{
    if (raised) {
        edges(x, y, w, h, theme.hilight, theme.dark);
        edges(x + 1, y + 1, w - 2, h - 2, theme.light, theme.shadow);
    } else {
        edges(x, y, w, h, theme.shadow, theme.hilight);
        edges(x + 1, y + 1, w - 2, h - 2, theme.dark, theme.light);
    }
}

void ui_bevel_thin(int x, int y, int w, int h, bool raised)
{
    if (raised)
        edges(x, y, w, h, theme.hilight, theme.shadow);
    else
        edges(x, y, w, h, theme.shadow, theme.hilight);
}

/* the outside of a window or a pop-up menu */
void ui_window_frame(int x, int y, int w, int h)
{
    edges(x, y, w, h, theme.light, theme.dark);
    edges(x + 1, y + 1, w - 2, h - 2, theme.hilight, theme.shadow);
}

void ui_etched_hline(int x, int y, int w)
{
    gfx_hline(x, y, w, theme.shadow);
    gfx_hline(x, y + 1, w, theme.hilight);
}

void ui_focus_rect(int x, int y, int w, int h)
{
    for (int i = 0; i < w; i += 2) {
        gfx_pixel(x + i, y, COL_BLACK);
        gfx_pixel(x + i, y + h - 1, COL_BLACK);
    }
    for (int j = 0; j < h; j += 2) {
        gfx_pixel(x, y + j, COL_BLACK);
        gfx_pixel(x + w - 1, y + j, COL_BLACK);
    }
}

static void button_face(int x, int y, int w, int h, bool pressed, bool is_default)
{
    if (theme.xp) {
        xp_button_face(x, y, w, h, pressed, is_default);
        return;
    }
    gfx_fill(x, y, w, h, theme.face);
    if (is_default) {
        gfx_rect(x, y, w, h, theme.dark);
        x++, y++, w -= 2, h -= 2;
    }
    if (pressed) {
        gfx_rect(x, y, w, h, theme.dark);
        gfx_rect(x + 1, y + 1, w - 2, h - 2, theme.shadow);
    } else {
        ui_bevel(x, y, w, h, true);
    }
}

void ui_button(int x, int y, int w, int h, const char *label, bool pressed, bool is_default)
{
    button_face(x, y, w, h, pressed, is_default);
    int off = pressed ? 1 : 0;
    gfx_text_center(x + off, y + (h - FONT_H) / 2 + off, w, label, theme.button_text, COL_NONE);
}

void ui_button_disabled(int x, int y, int w, int h, const char *label)
{
    if (theme.xp) {
        gfx_fill(x + 1, y + 1, w - 2, h - 2, 0xF5F4EA);
        ui_round_outline(x, y, w, h, 0xC9C7BA);
        gfx_text_center(x, y + (h - FONT_H) / 2, w, label, 0xACA899, COL_NONE);
        return;
    }
    button_face(x, y, w, h, false, false);
    gfx_text_center(x + 1, y + (h - FONT_H) / 2 + 1, w, label, theme.hilight, COL_NONE);
    gfx_text_center(x, y + (h - FONT_H) / 2, w, label, theme.shadow, COL_NONE);
}

/* a toolbar button with a 16x16 icon */
void ui_tool_button(int x, int y, int w, int h, int icon, bool pressed, bool down)
{
    if (theme.xp) {                             /* flat until pressed or chosen */
        if (pressed || down) {
            gfx_fill(x + 1, y + 1, w - 2, h - 2, pressed ? 0xE3E2DA : 0xF1EFE2);
            ui_round_outline(x, y, w, h, 0xACA899);
        }
        int off = pressed ? 1 : 0;
        icon_draw_small(icon, x + (w - 16) / 2 + off, y + (h - 16) / 2 + off);
        return;
    }
    if (down && !pressed) {
        gfx_dither(x, y, w, h, theme.face, theme.hilight);
        ui_bevel(x, y, w, h, false);
    } else {
        button_face(x, y, w, h, pressed || down, false);
    }
    int off = pressed || down ? 1 : 0;
    icon_draw_small(icon, x + (w - 16) / 2 + off, y + (h - 16) / 2 + off);
}

static void arrow(int cx, int cy, int dir, uint32_t c)     /* 0 up 1 down 2 left 3 right */
{
    for (int i = 0; i < 4; i++) {
        switch (dir) {
        case 0: gfx_hline(cx - i, cy - 2 + i, 2 * i + 1, c); break;
        case 1: gfx_hline(cx - i, cy + 1 - i, 2 * i + 1, c); break;
        case 2: gfx_vline(cx - 2 + i, cy - i, 2 * i + 1, c); break;
        case 3: gfx_vline(cx + 1 - i, cy - i, 2 * i + 1, c); break;
        }
    }
}

void ui_arrow(int cx, int cy, int dir, uint32_t c) { arrow(cx, cy, dir, c); }

static void xp_scroll_face(int x, int y, int w, int h)
{
    gfx_gradient(x + 1, y + 1, w - 2, h - 2, 0xE1EAFE, 0xBED2FC);
    ui_round_outline(x, y, w, h, 0xB7CAF5);
}

static void arrow_button(int x, int y, int dir, bool pressed)
{
    if (theme.ten) {
        gfx_fill(x, y, SCROLLBAR_W, SCROLLBAR_W, pressed ? 0x999999 : 0xF0F0F0);
        arrow(x + SCROLLBAR_W / 2 - 1, y + SCROLLBAR_W / 2 - 1, dir, 0x606060);
        return;
    }
    if (theme.xp) {
        xp_scroll_face(x, y, SCROLLBAR_W, SCROLLBAR_W);
        arrow(x + SCROLLBAR_W / 2 - 1, y + SCROLLBAR_W / 2 - 1, dir, 0x4D6185);
        return;
    }
    button_face(x, y, SCROLLBAR_W, SCROLLBAR_W, pressed, false);
    int off = pressed ? 1 : 0;
    arrow(x + SCROLLBAR_W / 2 - 1 + off, y + SCROLLBAR_W / 2 - 1 + off, dir, theme.button_text);
}

static void thumb_geometry(int start, int len, int total, int visible, int pos, int *tp, int *tl)
{
    int track = len - 2 * SCROLLBAR_W;
    int range = total - visible;
    *tl = total > 0 ? CLAMP(track * visible / total, 8, track) : track;
    *tp = start + SCROLLBAR_W + (range > 0 ? (track - *tl) * CLAMP(pos, 0, range) / range : 0);
}

void ui_scrollbar(int x, int y, int h, int total, int visible, int pos)
{
    if (theme.xp)
        gfx_fill(x, y, SCROLLBAR_W, h, 0xF4F3EE);
    else
        gfx_dither(x, y, SCROLLBAR_W, h, theme.face, theme.hilight);
    arrow_button(x, y, 0, false);
    arrow_button(x, y + h - SCROLLBAR_W, 1, false);
    if (total > visible && h > 2 * SCROLLBAR_W + 8) {
        int ty, th;
        thumb_geometry(y, h, total, visible, pos, &ty, &th);
        if (theme.ten) {
            gfx_fill(x + 1, ty, SCROLLBAR_W - 2, th, 0xCDCDCD);
        } else if (theme.xp) {
            xp_scroll_face(x, ty, SCROLLBAR_W, th);
            for (int i = -1; i <= 1 && th > 14; i++)
                gfx_hline(x + 5, ty + th / 2 + i * 2, SCROLLBAR_W - 10, 0x8CA6DA);
        } else {
            button_face(x, ty, SCROLLBAR_W, th, false, false);
        }
    }
}

void ui_hscrollbar(int x, int y, int w, int total, int visible, int pos)
{
    if (theme.xp)
        gfx_fill(x, y, w, SCROLLBAR_W, 0xF4F3EE);
    else
        gfx_dither(x, y, w, SCROLLBAR_W, theme.face, theme.hilight);
    arrow_button(x, y, 2, false);
    arrow_button(x + w - SCROLLBAR_W, y, 3, false);
    if (total > visible && w > 2 * SCROLLBAR_W + 8) {
        int tx, tl;
        thumb_geometry(x, w, total, visible, pos, &tx, &tl);
        if (theme.ten)
            gfx_fill(tx, y + 1, tl, SCROLLBAR_W - 2, 0xCDCDCD);
        else
            button_face(tx, y, tl, SCROLLBAR_W, false, false);
    }
}

static int scroll_click(int p, int start, int len, int total, int visible, int pos)
{
    int max = MAX(total - visible, 0);
    if (p < start + SCROLLBAR_W)
        pos--;
    else if (p >= start + len - SCROLLBAR_W)
        pos++;
    else {
        int tp, tl;
        thumb_geometry(start, len, total, visible, pos, &tp, &tl);
        if (p < tp)
            pos -= visible;
        else if (p >= tp + tl)
            pos += visible;
        else
            return pos;
    }
    return CLAMP(pos, 0, max);
}

int ui_scrollbar_click(int px, int py, int x, int y, int h, int total, int visible, int pos)
{
    if (!ui_hit(px, py, x, y, SCROLLBAR_W, h))
        return -1;
    return scroll_click(py, y, h, total, visible, pos);
}

int ui_hscrollbar_click(int px, int py, int x, int y, int w, int total, int visible, int pos)
{
    if (!ui_hit(px, py, x, y, w, SCROLLBAR_W))
        return -1;
    return scroll_click(px, x, w, total, visible, pos);
}

/* dragging the thumb: the position for pointer offset d along the track */
int ui_scrollbar_drag(int d, int len, int total, int visible)
{
    int track = len - 2 * SCROLLBAR_W, tl = total > 0 ? CLAMP(track * visible / total, 8, track) : track;
    int range = total - visible;
    if (range <= 0 || track <= tl)
        return 0;
    return CLAMP(d * range / (track - tl), 0, range);
}

void ui_sunken(int x, int y, int w, int h, uint32_t fill)
{
    gfx_fill(x, y, w, h, fill);
    if (theme.xp)
        gfx_rect(x, y, w, h, theme.field_border);
    else
        ui_bevel(x, y, w, h, false);
}

void ui_checkbox(int x, int y, const char *label, bool checked)
{
    if (theme.ten) {                            /* a square, filled with the accent when ticked */
        gfx_fill(x, y + 2, 13, 13, checked ? theme.accent : COL_WHITE);
        gfx_rect(x, y + 2, 13, 13, checked ? theme.accent : 0x333333);
        if (checked)
            for (int i = 0; i < 7; i++) {
                int cy = y + 2 + (i < 3 ? 6 + i : 10 - (i - 2));
                gfx_vline(x + 3 + i, cy - 1, 2, COL_WHITE);
            }
        gfx_text(x + 19, y, label, theme.button_text, COL_NONE);
        return;
    }
    if (theme.xp) {
        gfx_gradient(x + 1, y + 3, 11, 11, 0xDCDCD7, 0xFFFFFF);
        gfx_rect(x, y + 2, 13, 13, 0x1C5180);
    } else {
        ui_sunken(x, y + 2, 13, 13, theme.window);
    }
    if (checked)
        for (int i = 0; i < 7; i++) {
            int cy = y + 2 + (i < 3 ? 6 + i : 10 - (i - 2));
            gfx_vline(x + 3 + i, cy - 1, 3, theme.xp ? 0x21A121 : theme.window_text);
        }
    gfx_text(x + 19, y, label, theme.button_text, COL_NONE);
}

void ui_radio(int x, int y, const char *label, bool checked)
{
    if (theme.ten) {
        gfx_fill_circle(x + 6, y + 9, 6, COL_WHITE);
        gfx_circle(x + 6, y + 9, 6, checked ? theme.accent : 0x333333);
        if (checked)
            gfx_fill_circle(x + 6, y + 9, 3, 0x222222);
        gfx_text(x + 19, y, label, theme.button_text, COL_NONE);
        return;
    }
    if (theme.xp) {
        gfx_fill_circle(x + 6, y + 9, 6, 0xF0F0EA);
        gfx_fill_circle(x + 6, y + 9, 4, COL_WHITE);
        gfx_circle(x + 6, y + 9, 6, 0x1C5180);
        if (checked) {
            gfx_fill_circle(x + 6, y + 9, 3, 0x21A121);
            gfx_pixel(x + 5, y + 8, 0x86E086);
        }
        gfx_text(x + 19, y, label, theme.button_text, COL_NONE);
        return;
    }
    /* a 12x12 circle: dark top-left arc, light bottom-right arc */
    static const char *const ring[12] = {
        "    SSSS    ", "  SSDDDDSS  ", " SDD    DDH ", " SD      LH ", "SD        LH", "SD        LH",
        "SD        LH", "SD        LH", " SD      LH ", " HL      LH ", "  HHLLLLHH  ", "    HHHH    ",
    };
    for (int j = 0; j < 12; j++)
        for (int i = 0; i < 12; i++) {
            char c = ring[j][i];
            uint32_t col = c == 'S' ? theme.shadow : c == 'D' ? theme.dark : c == 'H' ? theme.hilight
                         : c == 'L' ? theme.light : 0;
            if (c != ' ')
                gfx_pixel(x + i, y + 3 + j, col);
        }
    for (int j = 2; j < 10; j++) {
        int inset = (j == 2 || j == 9) ? 2 : (j == 3 || j == 8) ? 1 : 0;
        gfx_hline(x + 2 + inset, y + 3 + j, 8 - 2 * inset, theme.window);
    }
    if (checked) {
        gfx_fill(x + 4, y + 7, 4, 4, theme.window_text);
        gfx_hline(x + 5, y + 6, 2, theme.window_text);
        gfx_hline(x + 5, y + 11, 2, theme.window_text);
    }
    gfx_text(x + 19, y, label, theme.button_text, COL_NONE);
}

void ui_groupbox(int x, int y, int w, int h, const char *label)
{
    if (theme.xp) {
        if (theme.ten)
            gfx_rect(x, y + 8, w, h - 8, 0xDCDCDC);
        else
            ui_round_outline(x, y + 8, w, h - 8, 0xD0D0BF);
        if (label && *label) {
            int lw = gfx_text_width(label);
            uint32_t bg = gfx_get_pixel(x + 4, y + 2);
            gfx_fill(x + 6, y, lw + 6, FONT_H, bg);
            gfx_text(x + 9, y, label, theme.ten ? COL_BLACK : 0x0046D5, COL_NONE);
        }
        return;
    }
    gfx_rect(x, y + 8, w - 1, h - 9, theme.shadow);
    gfx_rect(x + 1, y + 9, w - 1, h - 9, theme.hilight);
    if (label && *label) {
        int lw = gfx_text_width(label);
        uint32_t bg = gfx_get_pixel(x + 4, y + 2);
        gfx_fill(x + 6, y, lw + 6, FONT_H, bg);
        gfx_text(x + 9, y, label, theme.button_text, COL_NONE);
    }
}

#define ROW_H (FONT_H + 2)

void ui_list(int x, int y, int w, int h, const char *const *items, int count, int sel, int top)
{
    ui_sunken(x, y, w, h, theme.window);
    int rows = (h - 4) / ROW_H;
    for (int r = 0; r < rows && top + r < count; r++) {
        int i = top + r, ry = y + 2 + r * ROW_H;
        bool on = i == sel;
        int tw = MIN(gfx_text_width(items[i]) + 4, w - 8);
        if (on)
            gfx_fill(x + 3, ry, tw, ROW_H, theme.highlight);
        gfx_text_n(x + 5, ry + 1, items[i], gfx_text_fit(items[i], w - 12), on ? theme.highlight_text : theme.window_text,
                   COL_NONE);
    }
}

int ui_list_hit(int px, int py, int x, int y, int w, int h, int count, int top)
{
    if (!ui_hit(px, py, x + 2, y + 2, w - 4, h - 4))
        return -1;
    int i = top + (py - y - 2) / ROW_H;
    return i < count ? i : -1;
}

/* a single-line edit field; caret < 0 hides the caret */
void ui_edit(int x, int y, int w, const char *text, int caret)
{
    ui_sunken(x, y, w, 22, theme.window);
    int len = strlen(text), start = 0;
    while (gfx_text_width(text + start) > w - 10 && start < len)
        start++;
    gfx_text(x + 4, y + 3, text + start, theme.window_text, COL_NONE);
    if (caret >= 0) {
        int cx = x + 4 + gfx_text_width_n(text + start, MAX(caret - start, 0));
        gfx_vline(cx, y + 4, FONT_H - 2, theme.window_text);
    }
}

/* a row of tabs along the top of a property sheet; the selected tab stands
 * forward and joins the page below it */
static int tab_w(const char *label) { return gfx_text_width(label) + 16; }

static void xp_tabs(int x, int y, int w, int h, const char *const *labels, int n, int sel)
{
    int page_y = y + 20;
    gfx_fill(x, page_y, w, h - 20, 0xFCFCFE);
    gfx_rect(x, page_y, w, h - 20, 0x919B9C);
    int tx = x;
    for (int i = 0; i < n; i++) {
        int tw = gfx_text_width(labels[i]) + 16;
        bool on = i == sel;
        int bx = on ? tx - 2 : tx, by = on ? y : y + 2, bw = on ? tw + 4 : tw, bh = on ? 21 : 18;
        gfx_gradient(bx + 1, by + 1, bw - 2, bh - 1, COL_WHITE, on ? 0xFCFCFE : 0xECEBE6);
        gfx_hline(bx + 2, by, bw - 4, 0x919B9C);
        gfx_vline(bx, by + 2, bh - 2, 0x919B9C);
        gfx_vline(bx + bw - 1, by + 2, bh - 2, 0x919B9C);
        gfx_pixel(bx + 1, by + 1, 0x919B9C);
        gfx_pixel(bx + bw - 2, by + 1, 0x919B9C);
        if (on) {
            gfx_hline(bx + 2, by, bw - 4, 0xE68B2C);
            gfx_hline(bx + 1, by + 1, bw - 2, 0xFFC83C);
            gfx_hline(bx + 1, by + 2, bw - 2, 0xFFDA74);
            gfx_hline(bx + 1, page_y, bw - 2, 0xFCFCFE);
        }
        gfx_text(tx + 8, by + 2, labels[i], theme.button_text, COL_NONE);
        tx += tw;
    }
}

void ui_tabs(int x, int y, int w, int h, const char *const *labels, int n, int sel)
{
    if (theme.xp) {
        xp_tabs(x, y, w, h, labels, n, sel);
        return;
    }
    int page_y = y + 20;
    gfx_fill(x, page_y, w, h - 20, theme.face);
    edges(x, page_y, w, h - 20, theme.hilight, theme.dark);
    edges(x + 1, page_y + 1, w - 2, h - 22, theme.light, theme.shadow);
    int tx = x;
    for (int i = 0; i < n; i++) {
        int tw = tab_w(labels[i]);
        bool on = i == sel;
        int bx = on ? tx - 2 : tx, by = on ? y : y + 2, bw = on ? tw + 4 : tw, bh = on ? 21 : 18;
        gfx_fill(bx, by, bw, bh, theme.face);
        gfx_hline(bx + 2, by, bw - 4, theme.hilight);
        gfx_vline(bx, by + 2, bh - 2, theme.hilight);
        gfx_pixel(bx + 1, by + 1, theme.hilight);
        gfx_vline(bx + bw - 1, by + 2, bh - 2, theme.dark);
        gfx_vline(bx + bw - 2, by + 1, bh - 1, theme.shadow);
        gfx_pixel(bx + bw - 2, by + 1, theme.dark);
        if (on)
            gfx_hline(bx + 1, page_y, bw - 2, theme.face);
        gfx_text(tx + 8, by + 2, labels[i], theme.button_text, COL_NONE);
        if (on)
            ui_focus_rect(tx + 5, by + 3, tw - 10, FONT_H - 1);
        tx += tw;
    }
}

int ui_tab_hit(int px, int py, int x, int y, const char *const *labels, int n)
{
    if (py < y || py >= y + 20)
        return -1;
    int tx = x;
    for (int i = 0; i < n; i++) {
        int tw = tab_w(labels[i]);
        if (px >= tx && px < tx + tw)
            return i;
        tx += tw;
    }
    return -1;
}

/* a horizontal slider ("trackbar") with tick marks */
void ui_slider(int x, int y, int w, int min, int max, int value)
{
    ui_bevel(x, y + 8, w, 4, false);
    for (int i = 0; i <= 10; i++)
        gfx_vline(x + 5 + (w - 11) * i / 10, y + 24, 3, theme.button_text);
    int tx = x + 5 + (w - 11) * (value - min) / MAX(max - min, 1) - 5;
    gfx_fill(tx, y, 11, 16, theme.face);
    edges(tx, y, 11, 16, theme.hilight, theme.dark);
    edges(tx + 1, y + 1, 9, 14, theme.light, theme.shadow);
    for (int i = 0; i < 5; i++) {               /* the pointed bottom */
        gfx_hline(tx + i, y + 16 + i, 11 - 2 * i, theme.face);
        gfx_pixel(tx + i, y + 16 + i, theme.hilight);
        gfx_pixel(tx + 10 - i, y + 16 + i, theme.dark);
    }
}

int ui_slider_value(int px, int x, int w, int min, int max)
{
    int v = min + (px - x - 5) * (max - min) / MAX(w - 11, 1);
    return CLAMP(v, min, max);
}

/* a caption for a 32x32 icon, centred on cx and wrapped onto up to two
 * lines; selected captions get the highlight colour and a focus rectangle */
void ui_icon_label(int cx, int y, int max_w, const char *label, bool selected, uint32_t fg, uint32_t bg)
{
    int len = strlen(label), split = len;
    if (gfx_text_width(label) > max_w) {
        split = -1;
        for (int i = 0; i < len; i++)
            if (label[i] == ' ' && gfx_text_width_n(label, i) <= max_w)
                split = i;
        if (split < 0)
            split = MAX(gfx_text_fit(label, max_w), 1);
    }
    const char *lines[2] = { label, label + split + (label[split] == ' ' ? 1 : 0) };
    int lens[2] = { split, (int)strlen(lines[1]) };
    int n = split < len ? 2 : 1;
    if (n == 2)
        lens[1] = gfx_text_fit(lines[1], max_w);
    int widths[2] = { gfx_text_width_n(lines[0], lens[0]), n == 2 ? gfx_text_width_n(lines[1], lens[1]) : 0 };
    int w = MAX(widths[0], widths[1]);
    if (selected || bg != COL_NONE)
        gfx_fill(cx - w / 2 - 2, y, w + 4, n * 14 + 2, selected ? theme.highlight : bg);
    for (int i = 0; i < n; i++)
        gfx_text_n(cx - widths[i] / 2, y - 2 + i * 14, lines[i], lens[i], selected ? theme.highlight_text : fg,
                   COL_NONE);
    if (selected)
        ui_focus_rect(cx - w / 2 - 2, y, w + 4, n * 14 + 2);
}
