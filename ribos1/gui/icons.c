/* RibOS - icons, drawn with simple shapes at 32x32. The 16x16 versions for
 * title bars, the taskbar and menus are made by shrinking those. */
#include "gui.h"

#define FOLDER_YELLOW 0xF8D860
#define FOLDER_DARK   0xA08020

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

static void mini_window(int x, int y, int w, int h, uint32_t title)
{
    gfx_fill(x, y, w, h, COL_WHITE);
    gfx_rect(x, y, w, h, COL_BLACK);
    gfx_fill(x + 1, y + 1, w - 2, 4, title);
    gfx_hline(x, y + 5, w, COL_BLACK);
}


static void monitor(int x, int y, int w, int h, uint32_t screen)
{
    gfx_fill(x, y, w, h, COL_SILVER);
    gfx_rect(x, y, w, h, COL_BLACK);
    gfx_hline(x + 1, y + 1, w - 2, COL_WHITE);
    gfx_vline(x + 1, y + 1, h - 2, COL_WHITE);
    gfx_fill(x + 3, y + 3, w - 6, h - 6, screen);
    gfx_rect(x + 3, y + 3, w - 6, h - 6, COL_GRAY);
    gfx_fill(x + w / 2 - 3, y + h, 6, 2, COL_GRAY);
}

static void folder_front(int x, int y)
{
    gfx_fill(x + 2, y + 12, 27, 15, FOLDER_YELLOW);
    gfx_rect(x + 1, y + 11, 29, 17, COL_BLACK);
    gfx_hline(x + 2, y + 12, 27, 0xFFF4B0);
    gfx_hline(x + 2, y + 26, 27, FOLDER_DARK);
    gfx_vline(x + 28, y + 12, 15, FOLDER_DARK);
}

static void folder(int x, int y, bool open)
{
    gfx_fill(x + 2, y + 3, 11, 4, FOLDER_YELLOW);
    gfx_rect(x + 1, y + 2, 13, 5, COL_BLACK);
    gfx_fill(x + 2, y + 6, 27, 21, FOLDER_YELLOW);
    gfx_rect(x + 1, y + 6, 29, 22, COL_BLACK);
    gfx_hline(x + 2, y + 7, 27, 0xFFF4B0);
    if (!open) {
        folder_front(x, y);
        return;
    }
    gfx_fill(x + 4, y + 9, 22, 6, COL_WHITE);
    for (int j = 0; j < 14; j++)
        gfx_hline(x + 2 + (13 - j) / 3, y + 13 + j, 28 - (13 - j) / 3, j == 0 ? COL_BLACK : FOLDER_YELLOW);
    gfx_line(x + 6, y + 13, x + 2, y + 27, COL_BLACK);
    gfx_line(x + 31, y + 13, x + 29, y + 27, COL_BLACK);
    gfx_hline(x + 2, y + 27, 28, COL_BLACK);
}

/* the RibOS logo: a tile shading from orange to purple with a white R */
void logo_draw(int x, int y, int size)
{
    for (int j = 0; j < size; j++) {
        int t = j * 255 / MAX(size - 1, 1);
        uint32_t c = ((0xF0 - t * 0x70 / 255) << 16) | ((0x80 - t * 0x60 / 255) << 8) | (0x20 + t * 0x90 / 255);
        int inset = (j == 0 || j == size - 1) ? 1 : 0;
        gfx_hline(x + inset, y + j, size - 2 * inset, c);
    }
    int scale = MAX(size / 16, 1);
    int gw = gfx_text_big_width("R", true, scale);
    gfx_text_big(x + (size - gw) / 2, y + (size - 16 * scale) / 2 - scale / 2, "R", true, scale, COL_WHITE);
    for (int i = 0; i < 3; i++)                 /* the ribs */
        gfx_hline(x + size - size / 4, y + size / 4 + i * size / 5, size / 5, 0xFFE0A0);
}

static void icon_paint(int id, int x, int y)
{
    switch (id) {
    case ICON_PROGMAN:              /* a window holding program icons */
        mini_window(x + 1, y + 3, 30, 26, COL_NAVY);
        gfx_fill(x + 5, y + 12, 6, 6, COL_RED);
        gfx_fill(x + 13, y + 12, 6, 6, COL_GREEN);
        gfx_fill(x + 21, y + 12, 6, 6, COL_BLUE);
        gfx_fill(x + 5, y + 21, 6, 5, COL_YELLOW);
        gfx_fill(x + 13, y + 21, 6, 5, COL_TEAL);
        break;
    case ICON_GROUP:                /* a small window with four icons */
        mini_window(x + 3, y + 5, 26, 22, COL_SILVER);
        for (int i = 0; i < 4; i++)
            gfx_fill(x + 7 + (i % 2) * 10, y + 13 + (i / 2) * 7, 6, 5, i == 0 ? COL_BLUE : i == 1 ? COL_RED : i == 2 ? COL_GREEN : COL_OLIVE);
        break;
    case ICON_CONTROL:              /* a panel of sliders */
        gfx_fill(x + 2, y + 4, 28, 24, COL_SILVER);
        gfx_rect(x + 2, y + 4, 28, 24, COL_BLACK);
        for (int i = 0; i < 3; i++) {
            gfx_vline(x + 9 + i * 7, y + 8, 16, COL_BLACK);
            gfx_fill(x + 6 + i * 7, y + 10 + i * 5, 7, 4, i == 0 ? COL_RED : i == 1 ? COL_GREEN : COL_BLUE);
            gfx_rect(x + 6 + i * 7, y + 10 + i * 5, 7, 4, COL_BLACK);
        }
        break;
    case ICON_MINES:                /* a sea mine on a square */
        gfx_fill(x + 2, y + 2, 28, 28, COL_SILVER);
        gfx_rect(x + 2, y + 2, 28, 28, COL_GRAY);
        gfx_line(x + 6, y + 16, x + 26, y + 16, COL_BLACK);
        gfx_line(x + 16, y + 6, x + 16, y + 26, COL_BLACK);
        gfx_line(x + 9, y + 9, x + 23, y + 23, COL_BLACK);
        gfx_line(x + 23, y + 9, x + 9, y + 23, COL_BLACK);
        gfx_fill_circle(x + 16, y + 16, 7, COL_BLACK);
        gfx_fill(x + 13, y + 13, 3, 3, COL_WHITE);
        break;
    case ICON_PATIENCE:             /* two cards, fanned */
        gfx_fill(x + 3, y + 3, 17, 24, COL_WHITE);
        gfx_rect(x + 3, y + 3, 17, 24, COL_BLACK);
        gfx_fill(x + 5, y + 5, 13, 20, COL_NAVY);
        gfx_fill(x + 12, y + 6, 17, 24, COL_WHITE);
        gfx_rect(x + 12, y + 6, 17, 24, COL_BLACK);
        gfx_text(x + 14, y + 6, "A", COL_RED, COL_NONE);
        gfx_fill_circle(x + 22, y + 20, 3, COL_RED);
        gfx_fill_circle(x + 18, y + 20, 3, COL_RED);
        for (int i = 0; i < 4; i++)
            gfx_hline(x + 16 + i, y + 22 + i, 8 - 2 * i, COL_RED);
        break;
    case ICON_COLOR:                /* swatches of colour */
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                gfx_fill(x + 2 + i * 7, y + 2 + j * 7, 7, 7, ega_palette[(i + j * 4) & 15]);
                gfx_rect(x + 2 + i * 7, y + 2 + j * 7, 7, 7, COL_BLACK);
            }
        break;
    case ICON_DESKTOP:              /* a screen showing a pattern */
        gfx_fill(x + 2, y + 3, 28, 21, COL_BLACK);
        gfx_dither(x + 4, y + 5, 24, 17, COL_TEAL, COL_LIGHTCYAN);
        gfx_fill(x + 12, y + 24, 8, 3, COL_GRAY);
        gfx_fill(x + 7, y + 27, 18, 3, COL_GRAY);
        break;
    case ICON_MOUSE:
        gfx_fill_circle(x + 16, y + 18, 10, COL_SILVER);
        gfx_circle(x + 16, y + 18, 10, COL_BLACK);
        gfx_line(x + 6, y + 15, x + 26, y + 15, COL_BLACK);
        gfx_vline(x + 16, y + 8, 7, COL_BLACK);
        gfx_line(x + 16, y + 8, x + 18, y + 2, COL_BLACK);
        gfx_line(x + 18, y + 2, x + 24, y + 1, COL_BLACK);
        break;
    case ICON_DATETIME:             /* a calendar page and a clock */
        gfx_fill(x + 2, y + 4, 20, 22, COL_WHITE);
        gfx_rect(x + 2, y + 4, 20, 22, COL_BLACK);
        gfx_fill(x + 3, y + 5, 18, 5, COL_RED);
        gfx_text(x + 5, y + 9, "31", COL_BLACK, COL_NONE);
        gfx_fill_circle(x + 23, y + 22, 8, COL_WHITE);
        gfx_circle(x + 23, y + 22, 8, COL_BLACK);
        gfx_line(x + 23, y + 22, x + 23, y + 16, COL_BLACK);
        gfx_line(x + 23, y + 22, x + 27, y + 24, COL_BLACK);
        break;
    case ICON_README:               /* a page with an "i" */
        page(x, y, COL_WHITE);
        gfx_fill_circle(x + 16, y + 19, 6, COL_BLUE);
        gfx_fill(x + 15, y + 17, 2, 6, COL_WHITE);
        gfx_fill(x + 15, y + 14, 2, 2, COL_WHITE);
        break;
    case ICON_FILEMAN:              /* a filing drawer with a folder */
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
    case ICON_EXPLORER:             /* a folder under a magnifying glass */
        folder(x, y + 2, false);
        gfx_thick_line(x + 22, y + 18, x + 29, y + 27, 4, COL_BLACK);
        gfx_fill_circle(x + 17, y + 13, 8, COL_BLACK);
        gfx_fill_circle(x + 17, y + 13, 6, 0xC8E8FF);
        gfx_fill(x + 14, y + 10, 3, 2, COL_WHITE);
        break;
    case ICON_COMPUTER:
        monitor(x + 3, y + 1, 26, 20, COL_TEAL);
        gfx_fill(x + 1, y + 23, 30, 8, COL_SILVER);
        gfx_rect(x + 1, y + 23, 30, 8, COL_BLACK);
        gfx_hline(x + 2, y + 24, 28, COL_WHITE);
        gfx_hline(x + 16, y + 27, 10, COL_BLACK);
        gfx_fill(x + 4, y + 27, 2, 2, COL_LIGHTGREEN);
        break;
    case ICON_TRASH:
    case ICON_TRASH_FULL:
        if (id == ICON_TRASH_FULL) {
            gfx_fill(x + 9, y + 1, 10, 12, COL_WHITE);
            gfx_rect(x + 9, y + 1, 10, 12, COL_GRAY);
            gfx_fill(x + 15, y + 3, 9, 10, 0xFFFFC0);
            gfx_rect(x + 15, y + 3, 9, 10, COL_GRAY);
            gfx_line(x + 7, y + 4, x + 12, y + 9, COL_BLUE);
        }
        for (int j = 0; j < 22; j++) {
            int l = x + 6 + j / 6, r = x + 26 - j / 6;
            for (int i = l + 1; i < r; i++)
                gfx_pixel(i, y + 8 + j, ((i + j) % 4 == 0 || (i - j) % 4 == 0) ? COL_GRAY : COL_WHITE);
            gfx_pixel(l, y + 8 + j, COL_BLACK);
            gfx_pixel(r, y + 8 + j, COL_BLACK);
        }
        gfx_hline(x + 10, y + 29, 13, COL_BLACK);
        gfx_fill(x + 5, y + 7, 23, 3, COL_SILVER);
        gfx_rect(x + 5, y + 7, 23, 3, COL_BLACK);
        break;
    case ICON_FOLDER:
    case ICON_PROGRAMS:
        folder(x, y + 2, false);
        if (id == ICON_PROGRAMS) {
            gfx_fill(x + 10, y + 14, 12, 10, COL_WHITE);
            gfx_rect(x + 10, y + 14, 12, 10, COL_BLACK);
            gfx_fill(x + 11, y + 15, 10, 2, COL_NAVY);
        }
        break;
    case ICON_FOLDER_OPEN:
        folder(x, y + 2, true);
        break;
    case ICON_DOCUMENTS:
        folder(x, y + 2, false);
        gfx_fill(x + 9, y + 4, 14, 12, COL_WHITE);
        gfx_rect(x + 9, y + 4, 14, 12, COL_BLACK);
        for (int i = 0; i < 3; i++)
            gfx_hline(x + 11, y + 7 + i * 3, 10, COL_GRAY);
        folder_front(x, y + 2);
        break;
    case ICON_DRIVE:
        gfx_fill(x + 1, y + 11, 30, 12, COL_SILVER);
        gfx_rect(x + 1, y + 11, 30, 12, COL_BLACK);
        gfx_hline(x + 2, y + 12, 28, COL_WHITE);
        gfx_vline(x + 2, y + 12, 10, COL_WHITE);
        gfx_hline(x + 2, y + 21, 28, COL_GRAY);
        gfx_hline(x + 12, y + 17, 15, COL_GRAY);
        gfx_hline(x + 12, y + 18, 15, COL_WHITE);
        gfx_fill(x + 5, y + 16, 3, 3, COL_LIGHTGREEN);
        break;
    case ICON_CDROM:
        gfx_fill_circle(x + 16, y + 16, 14, 0xD8D8E8);
        gfx_circle(x + 16, y + 16, 14, COL_GRAY);
        gfx_fill_circle(x + 16, y + 16, 9, 0xB8C8F0);
        gfx_fill_circle(x + 16, y + 16, 4, COL_SILVER);
        gfx_fill_circle(x + 16, y + 16, 2, COL_WHITE);
        gfx_circle(x + 16, y + 16, 2, COL_GRAY);
        gfx_line(x + 8, y + 8, x + 12, y + 12, COL_WHITE);
        break;
    case ICON_HELP:                 /* a closed book with a question mark */
        gfx_fill(x + 6, y + 2, 21, 27, COL_NAVY);
        gfx_rect(x + 6, y + 2, 21, 27, COL_BLACK);
        gfx_fill(x + 8, y + 27, 19, 3, COL_WHITE);
        gfx_rect(x + 7, y + 26, 21, 4, COL_BLACK);
        gfx_vline(x + 9, y + 3, 23, COL_BLUE);
        gfx_text_big(x + 10, y - 4, "?", true, 2, COL_YELLOW);
        break;
    case ICON_FIND:
        page(x - 4, y, COL_WHITE);
        for (int i = 0; i < 3; i++)
            gfx_hline(x + 5, y + 12 + i * 4, 10, COL_GRAY);
        gfx_thick_line(x + 22, y + 21, x + 29, y + 29, 4, COL_BLACK);
        gfx_fill_circle(x + 18, y + 17, 7, COL_BLACK);
        gfx_fill_circle(x + 18, y + 17, 5, 0xC8E8FF);
        gfx_fill(x + 15, y + 14, 3, 2, COL_WHITE);
        break;
    case ICON_RUN:                  /* a program window and an arrow */
        mini_window(x + 1, y + 5, 22, 20, COL_NAVY);
        gfx_thick_line(x + 12, y + 22, x + 26, y + 12, 3, COL_GREEN);
        for (int i = 0; i < 6; i++)
            gfx_hline(x + 21 + i / 2, y + 7 + i, 8 - i, COL_GREEN);
        gfx_fill(x + 24, y + 7, 6, 8, COL_GREEN);
        break;
    case ICON_SHUTDOWN:             /* a computer asleep under the moon */
        monitor(x + 3, y + 3, 26, 20, COL_NAVY);
        gfx_fill_circle(x + 16, y + 12, 5, COL_YELLOW);
        gfx_fill_circle(x + 19, y + 10, 5, COL_NAVY);
        gfx_pixel(x + 9, y + 8, COL_WHITE);
        gfx_pixel(x + 22, y + 16, COL_WHITE);
        gfx_pixel(x + 11, y + 16, COL_WHITE);
        gfx_fill(x + 8, y + 26, 16, 4, COL_SILVER);
        gfx_rect(x + 8, y + 26, 16, 4, COL_BLACK);
        break;
    case ICON_SETTINGS: {           /* a cog */
        for (int i = 0; i < 8; i++) {
            double a = i * K_PI / 4;
            int tx = x + 16 + (int)(11 * k_cos(a)), ty = y + 16 + (int)(11 * k_sin(a));
            gfx_fill(tx - 3, ty - 3, 6, 6, COL_GRAY);
            gfx_rect(tx - 3, ty - 3, 6, 6, COL_BLACK);
        }
        gfx_fill_circle(x + 16, y + 16, 10, COL_SILVER);
        gfx_circle(x + 16, y + 16, 10, COL_BLACK);
        gfx_fill_circle(x + 16, y + 16, 4, COL_WHITE);
        gfx_circle(x + 16, y + 16, 4, COL_BLACK);
        gfx_line(x + 10, y + 10, x + 13, y + 9, COL_WHITE);
        break;
    }
    case ICON_NETHOOD:              /* two computers on a cable */
        monitor(x + 1, y + 1, 16, 13, COL_TEAL);
        monitor(x + 15, y + 12, 16, 13, COL_TEAL);
        gfx_hline(x + 2, y + 30, 28, COL_BLACK);
        gfx_vline(x + 8, y + 17, 13, COL_BLACK);
        gfx_vline(x + 23, y + 27, 3, COL_BLACK);
        break;
    case ICON_TASKBAR:
        monitor(x + 2, y + 2, 28, 22, COL_TEAL);
        gfx_fill(x + 5, y + 18, 22, 3, COL_SILVER);
        gfx_fill(x + 5, y + 18, 5, 3, COL_WHITE);
        gfx_fill(x + 8, y + 26, 16, 4, COL_SILVER);
        gfx_rect(x + 8, y + 26, 16, 4, COL_BLACK);
        break;
    case ICON_APP:
        mini_window(x + 2, y + 5, 28, 22, COL_NAVY);
        break;
    case ICON_INFO:
    case ICON_QUESTION:
        gfx_fill_circle(x + 16, y + 14, 13, COL_WHITE);
        gfx_circle(x + 16, y + 14, 13, COL_BLACK);
        for (int i = 0; i < 6; i++)
            gfx_hline(x + 8, y + 25 + i, 6 - i, COL_WHITE);
        gfx_line(x + 8, y + 25, x + 8, y + 31, COL_BLACK);
        gfx_line(x + 8, y + 31, x + 14, y + 26, COL_BLACK);
        if (id == ICON_INFO)
            gfx_text_big(x + 12, y - 2, "i", true, 2, COL_BLUE);
        else
            gfx_text_big(x + 10, y - 2, "?", true, 2, COL_BLUE);
        break;
    case ICON_WARNING:
        for (int j = 0; j < 26; j++)
            gfx_hline(x + 16 - j / 2, y + 3 + j, j + 1, COL_YELLOW);
        gfx_line(x + 16, y + 2, x + 3, y + 28, COL_BLACK);
        gfx_line(x + 16, y + 2, x + 29, y + 28, COL_BLACK);
        gfx_hline(x + 3, y + 29, 27, COL_BLACK);
        gfx_fill(x + 15, y + 10, 3, 11, COL_BLACK);
        gfx_fill(x + 15, y + 23, 3, 3, COL_BLACK);
        break;
    case ICON_ERROR:
        gfx_fill_circle(x + 16, y + 16, 14, COL_RED);
        gfx_circle(x + 16, y + 16, 14, COL_MAROON);
        gfx_thick_line(x + 11, y + 11, x + 21, y + 21, 3, COL_WHITE);
        gfx_thick_line(x + 21, y + 11, x + 11, y + 21, 3, COL_WHITE);
        break;
    case ICON_LOGO:
        logo_draw(x, y, 32);
        break;
    case ICON_KEY:                  /* log off: a key on an orange tile */
        gfx_gradient(x + 2, y + 2, 28, 28, 0xF7B040, 0xD9771A);
        ui_round_outline(x + 1, y + 1, 30, 30, 0xA85A10);
        gfx_fill_circle(x + 11, y + 13, 6, 0xFFE070);
        gfx_fill_circle(x + 11, y + 13, 2, 0xD9771A);
        gfx_fill(x + 15, y + 12, 12, 3, 0xFFE070);
        gfx_fill(x + 22, y + 15, 2, 4, 0xFFE070);
        gfx_fill(x + 25, y + 15, 2, 3, 0xFFE070);
        break;
    case ICON_POWER:                /* turn off: a power sign on a red tile */
        gfx_gradient(x + 2, y + 2, 28, 28, 0xF06A4A, 0xC0300E);
        ui_round_outline(x + 1, y + 1, 30, 30, 0x8A2008);
        gfx_circle(x + 16, y + 17, 8, COL_WHITE);
        gfx_circle(x + 16, y + 17, 7, COL_WHITE);
        gfx_fill(x + 13, y + 6, 7, 6, 0xD84A28);
        gfx_fill(x + 15, y + 6, 3, 11, COL_WHITE);
        break;
    case ICON_USERS:                /* two people */
        gfx_fill_circle(x + 12, y + 10, 5, 0xF2C49A);
        gfx_fill(x + 5, y + 16, 14, 13, 0x3A6FD8);
        gfx_fill_circle(x + 21, y + 12, 5, 0xE8B48A);
        gfx_fill(x + 15, y + 18, 13, 11, 0x3BA04A);
        break;
    case ICON_SETUP:                /* a computer and a CD */
        monitor(x + 1, y + 2, 22, 18, COL_TEAL);
        gfx_fill_circle(x + 22, y + 22, 9, 0xD8D8E8);
        gfx_circle(x + 22, y + 22, 9, COL_GRAY);
        gfx_fill_circle(x + 22, y + 22, 3, COL_WHITE);
        gfx_circle(x + 22, y + 22, 3, COL_GRAY);
        break;
    case ICON_EXE:                  /* a Windows program: a window with four panes */
        gfx_fill(x + 2, y + 5, 28, 22, COL_WHITE);
        gfx_rect(x + 2, y + 5, 28, 22, 0x1F3F8F);
        gfx_gradient(x + 3, y + 6, 26, 5, 0x5B9BEA, 0x2860C8);
        gfx_fill(x + 9, y + 14, 6, 5, 0xE8502A);
        gfx_fill(x + 16, y + 14, 6, 5, 0x5CB82A);
        gfx_fill(x + 9, y + 20, 6, 5, 0x2C8AE8);
        gfx_fill(x + 16, y + 20, 6, 5, 0xF8C020);
        break;
    case ICON_DLL:                  /* a page with gears */
        page(x, y, COL_WHITE);
        gfx_fill_circle(x + 15, y + 19, 6, 0x8890A0);
        gfx_fill_circle(x + 15, y + 19, 2, COL_WHITE);
        for (int i = 0; i < 4; i++)
            gfx_fill(x + 14 + (i == 1) * 6 - (i == 3) * 6, y + 18 + (i == 2) * 6 - (i == 0) * 6, 3, 3, 0x8890A0);
        break;
    case ICON_IE:                   /* a blue globe in an orbit */
        gfx_fill_circle(x + 16, y + 16, 11, 0x1E78D8);
        gfx_fill_circle(x + 14, y + 13, 6, 0x5EB0F8);
        gfx_fill(x + 9, y + 15, 14, 3, COL_WHITE);
        gfx_fill_circle(x + 16, y + 16, 5, 0x1E78D8);
        gfx_fill(x + 11, y + 15, 12, 2, COL_WHITE);
        for (int i = 0; i < 32; i++) {
            int ox = x + 16 + (i - 16), oy = y + 16 - (i - 16) / 3 - (((i - 16) * (i - 16)) / 40) + 4;
            gfx_fill(ox, oy, 2, 2, 0xF8B820);
        }
        break;
    case ICON_STICKY:               /* yellow notes */
        gfx_fill(x + 8, y + 3, 20, 20, 0xF2E27A);
        gfx_rect(x + 8, y + 3, 20, 20, 0xB8A030);
        gfx_fill(x + 3, y + 9, 20, 20, 0xFDF4A0);
        gfx_rect(x + 3, y + 9, 20, 20, 0xB8A030);
        gfx_fill(x + 3, y + 9, 20, 3, 0xF0DE68);
        for (int i = 0; i < 3; i++)
            gfx_hline(x + 6, y + 16 + 4 * i, 14 - 4 * (i == 2), 0x8A7A30);
        break;
    case ICON_SNIP:                 /* scissors over a dashed frame */
        for (int i = 0; i < 26; i += 4) {
            gfx_hline(x + 3 + i, y + 3, 2, COL_GRAY);
            gfx_hline(x + 3 + i, y + 28, 2, COL_GRAY);
            gfx_vline(x + 3, y + 3 + i, 2, COL_GRAY);
            gfx_vline(x + 28, y + 3 + i, 2, COL_GRAY);
        }
        gfx_thick_line(x + 9, y + 7, x + 21, y + 20, 2, 0x6A6A78);
        gfx_thick_line(x + 22, y + 7, x + 10, y + 20, 2, 0x8A8A98);
        gfx_circle(x + 9, y + 23, 4, 0xD03030);
        gfx_circle(x + 22, y + 23, 4, 0xD03030);
        gfx_circle(x + 9, y + 23, 3, 0xD03030);
        gfx_circle(x + 22, y + 23, 3, 0xD03030);
        break;
    case ICON_GADGETS:              /* a clock gadget and a meter */
        gfx_fill_circle(x + 12, y + 13, 10, 0x30343C);
        gfx_fill_circle(x + 12, y + 13, 8, COL_WHITE);
        gfx_line(x + 12, y + 13, x + 12, y + 7, COL_BLACK);
        gfx_line(x + 12, y + 13, x + 16, y + 15, COL_BLACK);
        gfx_fill(x + 18, y + 20, 12, 10, 0x2A2E38);
        gfx_fill(x + 20, y + 25, 2, 3, 0x40D040);
        gfx_fill(x + 23, y + 23, 2, 5, 0x40D040);
        gfx_fill(x + 26, y + 21, 2, 7, 0xE0C030);
        break;
    case ICON_WORDPAD:              /* a page with a blue "A" */
        page(x, y, COL_WHITE);
        gfx_thick_line(x + 10, y + 26, x + 15, y + 10, 2, 0x2050C0);
        gfx_thick_line(x + 15, y + 10, x + 20, y + 26, 2, 0x2050C0);
        gfx_hline(x + 12, y + 20, 7, 0x2050C0);
        break;
    case ICON_PICTURES:             /* a framed landscape */
        gfx_fill(x + 3, y + 6, 26, 20, 0x8EC8F0);
        gfx_rect(x + 2, y + 5, 28, 22, 0x6A5030);
        gfx_fill_circle(x + 22, y + 11, 3, 0xF8E040);
        for (int i = 0; i < 12; i++)
            gfx_vline(x + 4 + 2 * i, y + 26 - (i < 6 ? i : 12 - i) * 2 - 2, (i < 6 ? i : 12 - i) * 2 + 2, 0x3C9A40);
        break;
    case ICON_MUSIC:                /* a note */
        gfx_fill_circle(x + 10, y + 24, 5, 0x3060C0);
        gfx_fill_circle(x + 23, y + 21, 5, 0x3060C0);
        gfx_fill(x + 13, y + 6, 3, 18, 0x3060C0);
        gfx_fill(x + 26, y + 4, 3, 17, 0x3060C0);
        gfx_thick_line(x + 14, y + 7, x + 27, y + 4, 3, 0x3060C0);
        break;
    case ICON_GAMES:                /* a game pad */
        gfx_fill_circle(x + 9, y + 18, 7, 0x404650);
        gfx_fill_circle(x + 23, y + 18, 7, 0x404650);
        gfx_fill(x + 9, y + 11, 14, 14, 0x404650);
        gfx_fill(x + 6, y + 17, 7, 2, COL_WHITE);
        gfx_fill(x + 8, y + 15, 2, 6, COL_WHITE);
        gfx_fill_circle(x + 23, y + 16, 2, 0xE04040);
        gfx_fill_circle(x + 26, y + 20, 2, 0x40B040);
        break;
    default:
        mini_window(x + 2, y + 5, 28, 22, COL_NAVY);
        break;
    }
}

/* ---- cached bitmaps ------------------------------------------------------------
 * Each icon is drawn once into a 32x32 bitmap (and shrunk to 16x16), then
 * copied from there. */

#define KEY 0x00FF00FEu            /* transparent pixels */
static uint32_t big_cache[ICON_COUNT][32 * 32];
static uint32_t small_cache[ICON_COUNT][16 * 16];
static bool cache_ready[ICON_COUNT];

static void make_cache(int id)
{
    uint32_t *big = big_cache[id];
    for (int i = 0; i < 32 * 32; i++)
        big[i] = KEY;
    gfx_offscreen_begin(big, 32, 32);
    icon_paint(id, 0, 0);
    gfx_offscreen_end();
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int n = 0, r = 0, g = 0, b = 0, dark = 0;
            for (int k = 0; k < 4; k++) {
                uint32_t c = big[(2 * y + k / 2) * 32 + 2 * x + (k & 1)];
                if (c == KEY)
                    continue;
                n++;
                r += (c >> 16) & 0xFF;
                g += (c >> 8) & 0xFF;
                b += c & 0xFF;
                dark += ((c >> 16 & 0xFF) + (c >> 8 & 0xFF) + (c & 0xFF)) < 120;
            }
            uint32_t out = KEY;
            if (dark >= 2)
                out = COL_BLACK;            /* keep outlines crisp */
            else if (n >= 2)
                out = ((r / n) << 16) | ((g / n) << 8) | (b / n);
            small_cache[id][y * 16 + x] = out;
        }
    cache_ready[id] = true;
}

static void draw_cached(const uint32_t *p, int size, int x, int y, bool selected)
{
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            uint32_t c = p[j * size + i];
            if (c == KEY)
                continue;
            if (selected && ((i + j) & 1))
                c = theme.highlight;
            gfx_pixel(x + i, y + j, c);
        }
}

void icon_draw_ex(int id, int x, int y, bool selected)
{
    if (id == ICON_NONE)
        return;
    if (id < 0 || id >= ICON_COUNT)
        id = ICON_APP;
    if (!cache_ready[id])
        make_cache(id);
    draw_cached(big_cache[id], 32, x, y, selected);
}

void icon_draw(int id, int x, int y) { icon_draw_ex(id, x, y, false); }

void icon_draw_small_ex(int id, int x, int y, bool selected)
{
    if (id == ICON_NONE)
        return;
    if (id < 0 || id >= ICON_COUNT)
        id = ICON_APP;
    if (!cache_ready[id])
        make_cache(id);
    draw_cached(small_cache[id], 16, x, y, selected);
}

void icon_draw_small(int id, int x, int y) { icon_draw_small_ex(id, x, y, false); }

/* the little arrow that marks a shortcut */
void icon_shortcut_arrow(int x, int y)
{
    gfx_fill(x, y + 22, 10, 10, COL_WHITE);
    gfx_rect(x, y + 22, 10, 10, COL_BLACK);
    gfx_line(x + 3, y + 28, x + 7, y + 24, COL_BLACK);
    gfx_hline(x + 4, y + 24, 4, COL_BLACK);
    gfx_vline(x + 7, y + 24, 4, COL_BLACK);
}

