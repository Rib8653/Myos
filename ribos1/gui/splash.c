/* RibOS - the start-up screen: the logo on black, three blue blocks
 * sliding along a bar while drivers start, and a quiet log of what they
 * found along the bottom. */
#include "gui.h"

#define LOG_LINES 6
static char lines[LOG_LINES][80];
static int nlines;
static bool visible;
static uint32_t shown_at;

static void draw(void)
{
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    int cx = scr_w / 2, top = scr_h / 2 - 90;
    int name_w = gfx_font_width(&font_huge, "RibOS");
    int total = 64 + 14 + name_w + 30;
    int x = cx - total / 2;
    logo_draw(x, top, 64);
    gfx_text_font(&font_huge, x + 78, top + 14, "RibOS", COL_WHITE);
    gfx_text_font(&font_large_bold, x + 78 + name_w + 2, top + 6, "xp", 0xF7A13A);

    /* the bar: three blocks moving left to right, round and round */
    int bw = 160, bh = 16, bx = cx - bw / 2, by = top + 120;
    gfx_fill(bx, by, bw, bh, COL_BLACK);
    ui_round_outline(bx, by, bw, bh, 0x8C8C8C);
    gfx_set_view(bx + 2, by + 2, bw - 4, bh - 4);
    int t = (int)((timer_ms() - shown_at) / 12) % (bw + 40) - 40;
    for (int i = 0; i < 3; i++) {
        int px = t + i * 12;
        gfx_gradient(px, 1, 9, bh - 6, 0x6E9CF5, 0x1C4BC8);
    }
    gfx_reset_view();

    for (int i = 0; i < nlines; i++)
        gfx_text(16, scr_h - 16 - (nlines - i) * 16, lines[i], i == nlines - 1 ? 0x9A9A9A : 0x5A5A5A, COL_NONE);
    gfx_text(scr_w - 16 - gfx_text_width("RibOS " RIBOS_VERSION), scr_h - 32, "RibOS " RIBOS_VERSION, 0x5A5A5A, COL_NONE);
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
    while (timer_ms() - shown_at < 2400) {
        draw();
        timer_sleep(30);
    }
    visible = false;
    gfx_cursor_set_busy(false);
}
