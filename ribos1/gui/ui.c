/* RibOS 1.0 - simple widgets shared by the programs. */
#include "gui.h"

bool ui_hit(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

void ui_button(int x, int y, int w, int h, const char *label, bool pressed, bool is_default)
{
    gfx_round_rect(x, y, w, h, COL_BLACK, pressed ? COL_BLACK : COL_WHITE);
    if (is_default)
        gfx_rect(x + 1, y + 1, w - 2, h - 2, COL_BLACK);
    gfx_text_center(x, y + (h - FONT_H) / 2, w, label, pressed ? COL_WHITE : COL_BLACK, COL_NONE);
}

static void arrow(int x, int y, bool up)
{
    int cx = x + SCROLLBAR_W / 2;
    for (int i = 0; i < 4; i++) {
        int row = up ? y + 6 + i : y + 9 - i;
        gfx_hline(cx - i, row, 2 * i + 1, COL_BLACK);
    }
}

static void thumb_geometry(int y, int h, int total, int visible, int pos, int *ty, int *th)
{
    int track = h - 2 * SCROLLBAR_W;
    if (total <= visible || track <= 8) {
        *ty = y + SCROLLBAR_W;
        *th = track;
        return;
    }
    *th = MAX(track * visible / total, 12);
    int range = total - visible;
    *ty = y + SCROLLBAR_W + (track - *th) * MIN(pos, range) / range;
}

void ui_scrollbar(int x, int y, int h, int total, int visible, int pos)
{
    gfx_dither(x, y, SCROLLBAR_W, h, COL_WHITE, COL_LIGHTGRAY);
    gfx_rect(x, y, SCROLLBAR_W, h, COL_BLACK);
    gfx_fill(x + 1, y + 1, SCROLLBAR_W - 2, SCROLLBAR_W - 2, COL_WHITE);
    gfx_fill(x + 1, y + h - SCROLLBAR_W + 1, SCROLLBAR_W - 2, SCROLLBAR_W - 2, COL_WHITE);
    gfx_hline(x, y + SCROLLBAR_W - 1, SCROLLBAR_W, COL_BLACK);
    gfx_hline(x, y + h - SCROLLBAR_W, SCROLLBAR_W, COL_BLACK);
    arrow(x, y, true);
    arrow(x, y + h - SCROLLBAR_W, false);
    if (total > visible) {
        int ty, th;
        thumb_geometry(y, h, total, visible, pos, &ty, &th);
        gfx_fill(x, ty, SCROLLBAR_W, th, COL_WHITE);
        gfx_rect(x, ty, SCROLLBAR_W, th, COL_BLACK);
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
        else {
            int track = h - 2 * SCROLLBAR_W - th;
            if (track > 0)
                pos = max * (py - y - SCROLLBAR_W - th / 2) / track;
        }
    }
    return CLAMP(pos, 0, max);
}
