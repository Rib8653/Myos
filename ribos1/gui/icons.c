/* RibOS 1.0 - program icons, drawn with simple shapes (32x32). */
#include "gui.h"

static void page(int x, int y, uint32_t fill)
{
    gfx_fill(x + 6, y + 2, 20, 28, fill);
    gfx_rect(x + 6, y + 2, 20, 28, COL_BLACK);
    /* folded corner */
    gfx_fill(x + 20, y + 2, 6, 6, COL_CYAN);
    for (int i = 0; i < 6; i++)
        gfx_hline(x + 20, y + 2 + i, i + 1, fill);
    gfx_line(x + 20, y + 2, x + 20, y + 8, COL_BLACK);
    gfx_line(x + 20, y + 8, x + 26, y + 8, COL_BLACK);
    gfx_line(x + 20, y + 2, x + 26, y + 8, COL_BLACK);
}

void icon_draw(int id, int x, int y)
{
    switch (id) {
    case ICON_EXECUTIVE:            /* a filing drawer with a folder */
        gfx_fill(x + 2, y + 8, 28, 22, COL_YELLOW);
        gfx_rect(x + 2, y + 8, 28, 22, COL_BLACK);
        gfx_fill(x + 2, y + 4, 12, 5, COL_YELLOW);
        gfx_rect(x + 2, y + 4, 12, 5, COL_BLACK);
        gfx_hline(x + 2, y + 13, 28, COL_BLACK);
        gfx_fill(x + 12, y + 18, 8, 4, COL_BROWN);
        gfx_rect(x + 12, y + 18, 8, 4, COL_BLACK);
        break;
    case ICON_NOTEPAD:
        gfx_fill(x + 5, y + 3, 22, 27, COL_WHITE);
        gfx_rect(x + 5, y + 3, 22, 27, COL_BLACK);
        gfx_fill(x + 5, y + 3, 22, 5, COL_BLUE);
        for (int i = 0; i < 5; i++)
            gfx_hline(x + 8, y + 12 + i * 4, 16 - (i == 4 ? 7 : 0), COL_DARKGRAY);
        for (int i = 0; i < 4; i++)
            gfx_fill(x + 8 + i * 5, y + 1, 2, 5, COL_BLACK);
        break;
    case ICON_PAINT:
        gfx_fill_circle(x + 15, y + 17, 13, COL_BROWN);
        gfx_circle(x + 15, y + 17, 13, COL_BLACK);
        gfx_fill_circle(x + 9, y + 12, 3, COL_RED);
        gfx_fill_circle(x + 16, y + 9, 3, COL_YELLOW);
        gfx_fill_circle(x + 23, y + 13, 3, COL_LIGHTBLUE);
        gfx_fill_circle(x + 9, y + 21, 3, COL_LIGHTGREEN);
        gfx_fill_circle(x + 19, y + 23, 3, COL_WHITE);
        gfx_thick_line(x + 30, y + 1, x + 18, y + 16, 3, COL_BLACK);
        break;
    case ICON_CALC:
        gfx_fill(x + 5, y + 1, 22, 30, COL_LIGHTGRAY);
        gfx_rect(x + 5, y + 1, 22, 30, COL_BLACK);
        gfx_fill(x + 8, y + 4, 16, 6, COL_LIGHTGREEN);
        gfx_rect(x + 8, y + 4, 16, 6, COL_BLACK);
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 3; c++)
                gfx_fill(x + 8 + c * 6, y + 13 + r * 4, 4, 3, r == 3 && c == 2 ? COL_RED : COL_WHITE);
        break;
    case ICON_CLOCK: {
        gfx_fill_circle(x + 16, y + 16, 14, COL_WHITE);
        gfx_circle(x + 16, y + 16, 14, COL_BLACK);
        gfx_circle(x + 16, y + 16, 13, COL_BLACK);
        for (int i = 0; i < 12; i++) {
            double a = i * K_PI / 6;
            gfx_pixel(x + 16 + (int)(11 * k_sin(a)), y + 16 - (int)(11 * k_cos(a)), COL_BLACK);
        }
        gfx_thick_line(x + 16, y + 16, x + 16, y + 6, 2, COL_BLACK);
        gfx_thick_line(x + 16, y + 16, x + 23, y + 19, 2, COL_BLACK);
        break;
    }
    case ICON_TERMINAL:
        gfx_fill(x + 1, y + 3, 30, 24, COL_LIGHTGRAY);
        gfx_rect(x + 1, y + 3, 30, 24, COL_BLACK);
        gfx_fill(x + 4, y + 6, 24, 17, COL_BLACK);
        gfx_text(x + 6, y + 6, ">_", COL_LIGHTGREEN, COL_NONE);
        gfx_fill(x + 10, y + 27, 12, 3, COL_DARKGRAY);
        break;
    case ICON_REVERSI:
        gfx_fill(x + 1, y + 1, 30, 30, COL_GREEN);
        gfx_rect(x + 1, y + 1, 30, 30, COL_BLACK);
        gfx_hline(x + 1, y + 16, 30, COL_BLACK);
        gfx_vline(x + 16, y + 1, 30, COL_BLACK);
        gfx_fill_circle(x + 9, y + 9, 5, COL_BLACK);
        gfx_fill_circle(x + 23, y + 23, 5, COL_BLACK);
        gfx_fill_circle(x + 23, y + 9, 5, COL_WHITE);
        gfx_circle(x + 23, y + 9, 5, COL_BLACK);
        gfx_fill_circle(x + 9, y + 23, 5, COL_WHITE);
        gfx_circle(x + 9, y + 23, 5, COL_BLACK);
        break;
    case ICON_NETWORK:
        gfx_fill_circle(x + 16, y + 16, 14, COL_LIGHTCYAN);
        gfx_circle(x + 16, y + 16, 14, COL_BLACK);
        gfx_hline(x + 2, y + 16, 28, COL_BLUE);
        gfx_hline(x + 5, y + 9, 22, COL_BLUE);
        gfx_hline(x + 5, y + 23, 22, COL_BLUE);
        gfx_vline(x + 16, y + 2, 28, COL_BLUE);
        for (int dy = -13; dy <= 13; dy++) {
            int dx = (int)(6 * k_sqrt(1.0 - (dy * dy) / 196.0));
            gfx_pixel(x + 16 - dx, y + 16 + dy, COL_BLUE);
            gfx_pixel(x + 16 + dx, y + 16 + dy, COL_BLUE);
        }
        break;
    case ICON_SYSTEM:
        gfx_fill(x + 7, y + 7, 18, 18, COL_DARKGRAY);
        gfx_rect(x + 7, y + 7, 18, 18, COL_BLACK);
        for (int i = 0; i < 4; i++) {
            gfx_fill(x + 9 + i * 4, y + 3, 2, 4, COL_BLACK);
            gfx_fill(x + 9 + i * 4, y + 25, 2, 4, COL_BLACK);
            gfx_fill(x + 3, y + 9 + i * 4, 4, 2, COL_BLACK);
            gfx_fill(x + 25, y + 9 + i * 4, 4, 2, COL_BLACK);
        }
        gfx_text(x + 8, y + 8, "Rb", COL_YELLOW, COL_NONE);
        break;
    case ICON_FILE:
        page(x, y, COL_WHITE);
        for (int i = 0; i < 4; i++)
            gfx_hline(x + 9, y + 13 + i * 4, 14, COL_DARKGRAY);
        break;
    case ICON_PICTURE:
        page(x, y, COL_WHITE);
        gfx_fill(x + 8, y + 12, 16, 15, COL_LIGHTCYAN);
        gfx_fill_circle(x + 19, y + 16, 2, COL_YELLOW);
        for (int i = 0; i < 7; i++)
            gfx_hline(x + 14 - i, y + 20 + i, 2 * i + 1, COL_GREEN);
        break;
    }
}
