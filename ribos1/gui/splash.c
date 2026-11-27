/* RibOS 1.0 - boot splash screen with a live driver log. */
#include "gui.h"

extern const uint8_t font8x16[256][16];

#define LOG_LINES 9
static char lines[LOG_LINES][80];
static int nlines;
static bool visible;
static uint32_t shown_at;

static void big_text(int x, int y, const char *s, int scale, uint32_t c)
{
    for (; *s; s++, x += FONT_W * scale) {
        const uint8_t *g = font8x16[(uint8_t)*s];
        for (int row = 0; row < FONT_H; row++)
            for (int col = 0; col < FONT_W; col++)
                if (g[row] & (0x80 >> col))
                    gfx_fill(x + col * scale, y + row * scale, scale, scale, c);
    }
}

static void logo(int x, int y)
{
    /* a little screen showing two tiled windows */
    gfx_fill(x, y, 96, 72, COL_BLACK);
    gfx_fill(x + 4, y + 4, 88, 64, COL_CYAN);
    for (int i = 0; i < 2; i++) {
        int wx = x + 8 + i * 42;
        gfx_fill(wx, y + 8, 38, 48, COL_WHITE);
        gfx_rect(wx, y + 8, 38, 48, COL_BLACK);
        gfx_fill(wx + 1, y + 9, 36, 8, i ? COL_WHITE : COL_BLUE);
        gfx_hline(wx, y + 17, 38, COL_BLACK);
        for (int l = 0; l < 4; l++)
            gfx_hline(wx + 4, y + 22 + l * 7, 26 - l * 4, COL_DARKGRAY);
    }
    gfx_fill(x + 8, y + 59, 8, 6, COL_YELLOW);
    gfx_fill(x + 20, y + 59, 8, 6, COL_LIGHTGREEN);
    gfx_fill(x + 36, y + 76, 24, 6, COL_DARKGRAY);
    gfx_fill(x + 24, y + 82, 48, 4, COL_DARKGRAY);
}

static void draw(void)
{
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, scr_h, COL_WHITE);
    gfx_rect(8, 8, scr_w - 16, scr_h - 16, COL_BLACK);
    int cx = scr_w / 2;
    int top = scr_h / 2 - 210;
    logo(cx - 48, top);
    big_text(cx - 5 * 8 * 4 / 2, top + 104, "RibOS", 4, COL_BLUE);
    gfx_text_center(0, top + 176, scr_w, "Version " RIBOS_VERSION, COL_BLACK, COL_NONE);
    gfx_text_center(0, top + 196, scr_w, "A graphical operating system built from scratch", COL_DARKGRAY, COL_NONE);
    int ly = top + 240, lw = 520;
    gfx_rect(cx - lw / 2, ly - 6, lw, LOG_LINES * 18 + 12, COL_LIGHTGRAY);
    for (int i = 0; i < nlines; i++)
        gfx_text(cx - lw / 2 + 10, ly + i * 18, lines[i], i == nlines - 1 ? COL_BLACK : COL_DARKGRAY, COL_NONE);
    gfx_present();
}

void splash_show(void)
{
    visible = true;
    shown_at = timer_ms();
    gfx_cursor_set_busy(true);
    draw();
}

void boot_log(const char *fmt, ...)
{
    char buf[80];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    kprintf("boot: %s\n", buf);
    if (nlines == LOG_LINES) {
        memmove(lines[0], lines[1], sizeof(lines[0]) * (LOG_LINES - 1));
        nlines--;
    }
    strlcpy(lines[nlines++], buf, sizeof lines[0]);
    if (visible)
        draw();
}

void splash_done(void)
{
    while (timer_ms() - shown_at < 1800)
        hlt();
    visible = false;
    gfx_cursor_set_busy(false);
}
