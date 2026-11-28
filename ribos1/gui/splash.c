/* RibOS - the start-up screen: four coloured lights swirl together into
 * the glowing logo above "Starting RibOS", with a quiet log of what the
 * drivers found along the bottom. */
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
    int cx = scr_w / 2, cy = scr_h / 2 - 40;
    uint32_t t = timer_ms() - shown_at;
    /* four coloured lights swirl in and become the logo, which then glows */
    static const uint32_t colours[4] = { 0xF0A030, 0x3A8CFF, 0x50C878, 0xE85070 };
    int phase = (int)MIN(t, 1400u);
    int radius = 70 - 70 * phase / 1400;
    for (int i = 0; i < 4; i++) {
        double a = i * K_PI / 2 + t / 380.0;
        int x = cx + (int)(radius * k_cos(a)), y = cy + (int)(radius * k_sin(a));
        for (int r = 14; r > 0; r -= 2)
            gfx_round_alpha(x - r, y - r, 2 * r, 2 * r, r, colours[i], 60 + (14 - r) * 10);
    }
    if (t > 900) {
        int glow = 120 + (int)(60 * k_sin(t / 300.0));
        int fade = (int)MIN((t - 900) * 256 / 600, 256u);
        for (int r = 6; r > 0; r--)
            gfx_round_alpha(cx - 36 - r * 4, cy - 36 - r * 4, 72 + r * 8, 72 + r * 8, 14 + r * 4, 0x3A8CFF,
                            glow * fade / 256 / (r + 2));
        uint32_t *tmp = kmalloc(64 * 64 * 4);
        if (tmp) {
            gfx_offscreen_begin(tmp, 64, 64);
            gfx_fill(0, 0, 64, 64, COL_BLACK);
            logo_draw(0, 0, 64);
            gfx_offscreen_end();
            for (int j = 0; j < 64; j++)
                for (int i = 0; i < 64; i++)
                    gfx_fill_alpha(cx - 32 + i, cy - 32 + j, 1, 1, tmp[j * 64 + i], MIN(fade, 255));
            kfree(tmp);
        }
    }
    const char *msg = "Starting RibOS";
    int w = gfx_font_width(&font_large, msg);
    gfx_text_font(&font_large, cx - w / 2, cy + 90, msg, 0xE8E8E8);

    for (int i = 0; i < nlines; i++)
        gfx_text(16, scr_h - 16 - (nlines - i) * 16, lines[i], i == nlines - 1 ? 0x6A6A6A : 0x3A3A3A, COL_NONE);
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
