/* RibOS - screen savers. After the chosen number of idle minutes the window
 * manager hands the screen to one of these; any key or mouse movement brings
 * the desktop back. */
#include "wm_internal.h"

const char *const saver_names[] = { "(None)", "Blank Screen", "Starfield", "Ribbons", "Bouncing Logo" };
const int saver_count = ARRAY_SIZE(saver_names);

static int which;
static bool running;

#define STARS 160
static struct { int x, y, z; } stars[STARS];      /* x, y in -1024..1024, z depth */

#define RIBBONS 2
#define CORNERS 4
#define TRAIL   12
static struct {
    int x[CORNERS], y[CORNERS], dx[CORNERS], dy[CORNERS];
    int hx[TRAIL][CORNERS], hy[TRAIL][CORNERS];
    int head;
    uint32_t color;
} rib[RIBBONS];

static struct { int x, y, dx, dy; uint32_t tint; } logo;

bool saver_active(void) { return running; }

static int rnd(int n) { return (int)(rand32() % (uint32_t)n); }

static void new_star(int i)
{
    stars[i].x = rnd(2048) - 1024;
    stars[i].y = rnd(2048) - 1024;
    stars[i].z = 256 + rnd(768);
}

void saver_begin(int index)
{
    which = CLAMP(index, 1, saver_count - 1);
    running = true;
    menu_close();
    tooltip_hide();
    gfx_cursor_move(-100, -100);
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    for (int i = 0; i < STARS; i++)
        new_star(i);
    for (int r = 0; r < RIBBONS; r++) {
        for (int c = 0; c < CORNERS; c++) {
            rib[r].x[c] = rnd(scr_w);
            rib[r].y[c] = rnd(scr_h);
            rib[r].dx[c] = (rnd(2) ? 1 : -1) * (2 + rnd(5));
            rib[r].dy[c] = (rnd(2) ? 1 : -1) * (2 + rnd(5));
        }
        for (int t = 0; t < TRAIL; t++)
            for (int c = 0; c < CORNERS; c++)
                rib[r].hx[t][c] = -1;
        rib[r].head = 0;
        rib[r].color = r ? 0x40C0FF : 0xFF60C0;
    }
    logo.x = rnd(MAX(scr_w - 200, 1));
    logo.y = rnd(MAX(scr_h - 100, 1));
    logo.dx = 3;
    logo.dy = 2;
    logo.tint = 0;
    gfx_present();
}

void saver_end(void)
{
    running = false;
    wm_invalidate();
}

static void starfield(void)
{
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    int cx = scr_w / 2, cy = scr_h / 2;
    for (int i = 0; i < STARS; i++) {
        stars[i].z -= 12;
        if (stars[i].z <= 16)
            new_star(i);
        int sx = cx + stars[i].x * 256 / stars[i].z, sy = cy + stars[i].y * 256 / stars[i].z;
        if (sx < 0 || sy < 0 || sx >= scr_w || sy >= scr_h) {
            new_star(i);
            continue;
        }
        int b = CLAMP(255 - stars[i].z / 4, 60, 255), size = stars[i].z < 300 ? 2 : 1;
        gfx_fill(sx, sy, size, size, (uint32_t)(b << 16 | b << 8 | b));
    }
}

static void ribbons(void)
{
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    for (int r = 0; r < RIBBONS; r++) {
        for (int c = 0; c < CORNERS; c++) {
            rib[r].x[c] += rib[r].dx[c];
            rib[r].y[c] += rib[r].dy[c];
            if (rib[r].x[c] < 0 || rib[r].x[c] >= scr_w) rib[r].dx[c] = -rib[r].dx[c];
            if (rib[r].y[c] < 0 || rib[r].y[c] >= scr_h) rib[r].dy[c] = -rib[r].dy[c];
            rib[r].x[c] = CLAMP(rib[r].x[c], 0, scr_w - 1);
            rib[r].y[c] = CLAMP(rib[r].y[c], 0, scr_h - 1);
        }
        rib[r].head = (rib[r].head + 1) % TRAIL;
        for (int c = 0; c < CORNERS; c++) {
            rib[r].hx[rib[r].head][c] = rib[r].x[c];
            rib[r].hy[rib[r].head][c] = rib[r].y[c];
        }
        for (int t = 0; t < TRAIL; t++) {
            int idx = (rib[r].head + TRAIL - t) % TRAIL;
            if (rib[r].hx[idx][0] < 0)
                continue;
            uint32_t col = color_mix(rib[r].color, COL_BLACK, t * 256 / TRAIL);
            for (int c = 0; c < CORNERS; c++) {
                int n = (c + 1) % CORNERS;
                gfx_line(rib[r].hx[idx][c], rib[r].hy[idx][c], rib[r].hx[idx][n], rib[r].hy[idx][n], col);
            }
        }
        rib[r].color = color_mix(rib[r].color, (uint32_t)rand32() & 0xFFFFFF, 6) | 0x202020;
    }
}

static void bouncing_logo(void)
{
    int w = 64 + 12 + gfx_text_big_width("RibOS 95", true, 2), h = 64;
    gfx_fill(logo.x - 4, logo.y - 4, w + 8, h + 8, COL_BLACK);
    logo.x += logo.dx;
    logo.y += logo.dy;
    if (logo.x < 0 || logo.x + w >= scr_w) { logo.dx = -logo.dx; logo.tint++; }
    if (logo.y < 0 || logo.y + h >= scr_h) { logo.dy = -logo.dy; logo.tint++; }
    logo.x = CLAMP(logo.x, 0, scr_w - w);
    logo.y = CLAMP(logo.y, 0, scr_h - h);
    static const uint32_t tints[] = { COL_WHITE, 0xFFC060, 0x80E0FF, 0xA0FF90, 0xFF90D0 };
    logo_draw(logo.x, logo.y, 64);
    gfx_text_big(logo.x + 76, logo.y + 8, "RibOS 95", true, 2, tints[logo.tint % 5]);
}

void saver_frame(void)
{
    if (!running)
        return;
    gfx_reset_view();
    switch (which) {
    case 2: starfield(); break;
    case 3: ribbons(); break;
    case 4: bouncing_logo(); break;
    default: return;                           /* blank: nothing changes */
    }
    gfx_present();
}
