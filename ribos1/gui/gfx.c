/* RibOS - framebuffer graphics.
 *
 * Everything is drawn into a 32-bit back buffer, then copied to the real
 * framebuffer (converting to 24/16-bit if needed). The mouse pointer is
 * painted directly on the framebuffer and erased by re-copying the back
 * buffer underneath it, so moving the mouse never forces a redraw. */
#include "gui.h"

extern const uint8_t font8x16[256][16];

const uint32_t ega_palette[16] = {
    COL_BLACK, COL_BLUE, COL_GREEN, COL_CYAN, COL_RED, COL_MAGENTA, COL_BROWN, COL_LIGHTGRAY,
    COL_DARKGRAY, COL_LIGHTBLUE, COL_LIGHTGREEN, COL_LIGHTCYAN, COL_LIGHTRED, COL_PINK, COL_YELLOW, COL_WHITE,
};

int scr_w, scr_h;
static uint32_t *bb;                 /* back buffer */
static uint32_t *tgt;                /* where drawing goes: bb, or an off-screen bitmap */
static int tw, th;
static uint8_t *fb;                  /* hardware framebuffer */
static uint32_t fb_pitch, fb_bpp;
static bool swap_rb;
static const char *driver = "none";
static bool ready;

static int vx, vy;                   /* view origin */
static int clip_x0, clip_y0, clip_x1, clip_y1;

bool gfx_ready(void) { return ready; }
const char *gfx_driver_name(void) { return driver; }

bool gfx_init(void)
{
    int want_w = boot_info.safe_mode ? 640 : 800, want_h = boot_info.safe_mode ? 480 : 600;
    fb_info_t info;
    memset(&info, 0, sizeof info);
    if (!display_init(&info, want_w, want_h))
        return false;
    fb = (uint8_t *)info.addr;
    scr_w = info.width;
    scr_h = info.height;
    fb_pitch = info.pitch;
    fb_bpp = info.bpp;
    swap_rb = info.swap_rb;
    driver = info.driver;
    bb = kmalloc(scr_w * scr_h * 4);
    if (!bb)
        return false;
    memset32(bb, COL_BLACK, scr_w * scr_h);
    tgt = bb;
    tw = scr_w;
    th = scr_h;
    gfx_reset_view();
    ready = true;
    kprintf("gfx: %dx%d %ubpp, %s\n", scr_w, scr_h, (unsigned)fb_bpp, driver);
    return true;
}

const int gfx_modes[][2] = { { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1280, 800 }, { 1366, 768 },
                             { 1440, 900 }, { 1600, 900 }, { 1920, 1080 } };
const int gfx_mode_count = ARRAY_SIZE(gfx_modes);

/* a new screen size, if the display can change; the caller redraws */
bool gfx_set_mode(int w, int h)
{
    if (w == scr_w && h == scr_h)
        return true;
    uint32_t *nb = kmalloc((size_t)w * h * 4);
    fb_info_t info;
    memset(&info, 0, sizeof info);
    if (!nb || !display_set_mode(&info, w, h)) {
        kfree(nb);
        return false;
    }
    bool drawing_to_screen = tgt == bb;
    kfree(bb);
    bb = nb;
    memset32(bb, COL_BLACK, w * h);
    fb = (uint8_t *)info.addr;
    scr_w = info.width;
    scr_h = info.height;
    fb_pitch = info.pitch;
    fb_bpp = info.bpp;
    swap_rb = info.swap_rb;
    driver = info.driver;
    if (drawing_to_screen) {
        tgt = bb;
        tw = scr_w;
        th = scr_h;
    }
    gfx_reset_view();
    kprintf("gfx: now %dx%d\n", scr_w, scr_h);
    return true;
}

/* ---- presenting ------------------------------------------------------------ */

static inline void fb_put(int x, int y, uint32_t c)
{
    uint8_t *p = fb + y * fb_pitch;
    switch (fb_bpp) {
    case 32: ((uint32_t *)p)[x] = swap_rb ? ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF) : c; break;
    case 24: p += x * 3; p[0] = c; p[1] = c >> 8; p[2] = c >> 16; break;
    case 16: ((uint16_t *)p)[x] = ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F); break;
    case 15: ((uint16_t *)p)[x] = ((c >> 9) & 0x7C00) | ((c >> 6) & 0x03E0) | ((c >> 3) & 0x1F); break;
    }
}

/* ---- the drag outline (on the screen only, like the pointer) --------------- */
static struct { bool on; int x, y, w, h, t; } ol;

static void outline_band(int bx, int by, int bw, int bh, int rx, int ry, int rw, int rh)
{
    int x0 = MAX(MAX(bx, rx), 0), y0 = MAX(MAX(by, ry), 0);
    int x1 = MIN(MIN(bx + bw, rx + rw), scr_w), y1 = MIN(MIN(by + bh, ry + rh), scr_h);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (!((x + y) & 1))
                fb_put(x, y, bb[y * scr_w + x] ^ 0xFFFFFF);
}

/* draw the parts of the outline that lie inside the given rectangle */
static void outline_paint(int rx, int ry, int rw, int rh)
{
    if (!ol.on)
        return;
    outline_band(ol.x, ol.y, ol.w, ol.t, rx, ry, rw, rh);
    outline_band(ol.x, ol.y + ol.h - ol.t, ol.w, ol.t, rx, ry, rw, rh);
    outline_band(ol.x, ol.y + ol.t, ol.t, ol.h - 2 * ol.t, rx, ry, rw, rh);
    outline_band(ol.x + ol.w - ol.t, ol.y + ol.t, ol.t, ol.h - 2 * ol.t, rx, ry, rw, rh);
}

void gfx_present_rect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > scr_w) w = scr_w - x;
    if (y + h > scr_h) h = scr_h - y;
    if (w <= 0 || h <= 0)
        return;
    for (int row = y; row < y + h; row++) {
        uint32_t *src = bb + row * scr_w + x;
        if (fb_bpp == 32 && !swap_rb) {
            memcpy(fb + row * fb_pitch + x * 4, src, w * 4);
        } else {
            for (int i = 0; i < w; i++)
                fb_put(x + i, row, src[i]);
        }
    }
    outline_paint(x, y, w, h);
    display_flush(x, y, w, h);
}

void gfx_present(void)
{
    if (fb_bpp == 32 && !swap_rb && fb_pitch == (uint32_t)scr_w * 4) {
        memcpy(fb, bb, scr_w * scr_h * 4);
        outline_paint(0, 0, scr_w, scr_h);
        display_flush(0, 0, scr_w, scr_h);
    } else {
        gfx_present_rect(0, 0, scr_w, scr_h);
    }
    gfx_cursor_show();
}

/* ---- view / clipping --------------------------------------------------------- */

void gfx_set_view(int x, int y, int w, int h)
{
    vx = x;
    vy = y;
    clip_x0 = MAX(x, 0);
    clip_y0 = MAX(y, 0);
    clip_x1 = MIN(x + w, tw);
    clip_y1 = MIN(y + h, th);
}

void gfx_reset_view(void) { gfx_set_view(0, 0, tw, th); }

static struct { int vx, vy, x0, y0, x1, y1; } saved_view;

void gfx_offscreen_begin(uint32_t *buf, int w, int h)
{
    saved_view = (typeof(saved_view)){ vx, vy, clip_x0, clip_y0, clip_x1, clip_y1 };
    tgt = buf;
    tw = w;
    th = h;
    gfx_reset_view();
}

void gfx_offscreen_end(void)
{
    tgt = bb;
    tw = scr_w;
    th = scr_h;
    vx = saved_view.vx;
    vy = saved_view.vy;
    clip_x0 = saved_view.x0;
    clip_y0 = saved_view.y0;
    clip_x1 = saved_view.x1;
    clip_y1 = saved_view.y1;
}

/* ---- primitives ---------------------------------------------------------------- */

void gfx_pixel(int x, int y, uint32_t c)
{
    x += vx;
    y += vy;
    if (x >= clip_x0 && x < clip_x1 && y >= clip_y0 && y < clip_y1)
        tgt[y * tw + x] = c;
}

uint32_t gfx_get_pixel(int x, int y)
{
    x += vx;
    y += vy;
    if (x >= 0 && x < tw && y >= 0 && y < th)
        return tgt[y * tw + x];
    return 0;
}

void gfx_fill(int x, int y, int w, int h, uint32_t c)
{
    int x0 = MAX(x + vx, clip_x0), y0 = MAX(y + vy, clip_y0);
    int x1 = MIN(x + vx + w, clip_x1), y1 = MIN(y + vy + h, clip_y1);
    for (int row = y0; row < y1; row++)
        if (x1 > x0)
            memset32(tgt + row * tw + x0, c, x1 - x0);
}

void gfx_hline(int x, int y, int w, uint32_t c) { gfx_fill(x, y, w, 1, c); }
void gfx_vline(int x, int y, int h, uint32_t c) { gfx_fill(x, y, 1, h, c); }

void gfx_rect(int x, int y, int w, int h, uint32_t c)
{
    gfx_hline(x, y, w, c);
    gfx_hline(x, y + h - 1, w, c);
    gfx_vline(x, y, h, c);
    gfx_vline(x + w - 1, y, h, c);
}

void gfx_line(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_thick_line(int x0, int y0, int x1, int y1, int t, uint32_t c)
{
    if (t <= 1) {
        gfx_line(x0, y0, x1, y1, c);
        return;
    }
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, r = t / 2;
    for (;;) {
        gfx_fill_circle(x0, y0, r, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_circle(int cx, int cy, int r, uint32_t c)
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_pixel(cx + x, cy + y, c); gfx_pixel(cx - x, cy + y, c);
        gfx_pixel(cx + x, cy - y, c); gfx_pixel(cx - x, cy - y, c);
        gfx_pixel(cx + y, cy + x, c); gfx_pixel(cx - y, cy + x, c);
        gfx_pixel(cx + y, cy - x, c); gfx_pixel(cx - y, cy - x, c);
        y++;
        if (err < 0)
            err += 2 * y + 1;
        else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint32_t c)
{
    for (int dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r)
            dx++;
        gfx_hline(cx - dx, cy + dy, 2 * dx + 1, c);
    }
}

void gfx_dither(int x, int y, int w, int h, uint32_t a, uint32_t b)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            gfx_pixel(x + i, y + j, ((x + i + y + j) & 1) ? b : a);
}

void gfx_invert(int x, int y, int w, int h)
{
    int x0 = MAX(x + vx, clip_x0), y0 = MAX(y + vy, clip_y0);
    int x1 = MIN(x + vx + w, clip_x1), y1 = MIN(y + vy + h, clip_y1);
    for (int row = y0; row < y1; row++)
        for (int col = x0; col < x1; col++)
            tgt[row * tw + col] ^= 0xFFFFFF;
}

void gfx_round_rect(int x, int y, int w, int h, uint32_t border, uint32_t fill)
{
    gfx_fill(x + 1, y + 1, w - 2, h - 2, fill);
    gfx_hline(x + 2, y, w - 4, border);
    gfx_hline(x + 2, y + h - 1, w - 4, border);
    gfx_vline(x, y + 2, h - 4, border);
    gfx_vline(x + w - 1, y + 2, h - 4, border);
    gfx_pixel(x + 1, y + 1, border);
    gfx_pixel(x + w - 2, y + 1, border);
    gfx_pixel(x + 1, y + h - 2, border);
    gfx_pixel(x + w - 2, y + h - 2, border);
}

void gfx_char(int x, int y, unsigned char ch, uint32_t fg, uint32_t bg)
{
    const uint8_t *g = font8x16[ch];
    int ax = x + vx, ay = y + vy;
    if (ax >= clip_x1 || ay >= clip_y1 || ax + FONT_W <= clip_x0 || ay + FONT_H <= clip_y0)
        return;
    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = g[row];
        for (int col = 0; col < FONT_W; col++) {
            if (bits & (0x80 >> col))
                gfx_pixel(x + col, y + row, fg);
            else if (bg != COL_NONE)
                gfx_pixel(x + col, y + row, bg);
        }
    }
}

/* the fixed-width VGA font: terminals and editors */
int gfx_mono_n(int x, int y, const char *s, int n, uint32_t fg, uint32_t bg)
{
    int i = 0;
    for (; i < n && s[i]; i++)
        gfx_char(x + i * FONT_W, y, (unsigned char)s[i], fg, bg);
    return i * FONT_W;
}

int gfx_mono(int x, int y, const char *s, uint32_t fg, uint32_t bg) { return gfx_mono_n(x, y, s, 0x7FFFFFFF, fg, bg); }

/* the proportional interface font (font_ui.c); other characters fall back
 * to the VGA font */
static int glyph_adv(unsigned char ch, int bold)
{
    if (ch >= 32 && ch <= 126)
        return font_ui[bold][ch - 32].adv;
    return FONT_W;
}

static int ui_char(int x, int y, unsigned char ch, int bold, uint32_t fg, uint32_t bg)
{
    int adv = glyph_adv(ch, bold);
    if (bg != COL_NONE)
        gfx_fill(x, y, adv, FONT_H, bg);
    if (ch < 32 || ch > 126) {
        gfx_char(x, y, ch, fg, COL_NONE);
        return adv;
    }
    const ui_glyph_t *g = &font_ui[bold][ch - 32];
    int ax = x + vx + g->xoff, ay = y + vy;
    if (ax >= clip_x1 || ay >= clip_y1 || ax + 16 <= clip_x0 || ay + FONT_H <= clip_y0)
        return adv;
    for (int row = 0; row < FONT_H; row++) {
        uint16_t bits = g->rows[row];
        int py = ay + row;
        if (!bits || py < clip_y0 || py >= clip_y1)
            continue;
        for (int col = 0; bits; col++, bits <<= 1) {
            int px = ax + col;
            if ((bits & 0x8000) && px >= clip_x0 && px < clip_x1)
                tgt[py * tw + px] = fg;
        }
    }
    return adv;
}

static int text_style(int x, int y, const char *s, int n, int bold, uint32_t fg, uint32_t bg)
{
    int w = 0;
    for (int i = 0; i < n && s[i]; i++)
        w += ui_char(x + w, y, (unsigned char)s[i], bold, fg, bg);
    return w;
}

int gfx_text_n(int x, int y, const char *s, int n, uint32_t fg, uint32_t bg)
{
    return text_style(x, y, s, n, 0, fg, bg);
}

int gfx_text(int x, int y, const char *s, uint32_t fg, uint32_t bg) { return text_style(x, y, s, 0x7FFFFFFF, 0, fg, bg); }

int gfx_text_width_n(const char *s, int n)
{
    int w = 0;
    for (int i = 0; i < n && s[i]; i++)
        w += glyph_adv((unsigned char)s[i], 0);
    return w;
}

int gfx_text_width(const char *s) { return gfx_text_width_n(s, 0x7FFFFFFF); }

int gfx_bold_width(const char *s)
{
    int w = 0;
    for (; *s; s++)
        w += glyph_adv((unsigned char)*s, 1);
    return w;
}

/* how many characters of s fit in w pixels */
int gfx_text_fit(const char *s, int w)
{
    int n = 0, used = 0;
    while (s[n] && used + glyph_adv((unsigned char)s[n], 0) <= w)
        used += glyph_adv((unsigned char)s[n++], 0);
    return n;
}

void gfx_text_center(int x, int y, int w, const char *s, uint32_t fg, uint32_t bg)
{
    int n = gfx_text_fit(s, w);
    gfx_text_n(x + (w - gfx_text_width_n(s, n)) / 2, y, s, n, fg, bg);
}

/* draw s in at most w pixels, ending in "..." if it has to be cut */
int gfx_text_ellipsis(int x, int y, int w, const char *s, bool bold, uint32_t fg)
{
    int full = bold ? gfx_bold_width(s) : gfx_text_width(s);
    if (full <= w)
        return text_style(x, y, s, 0x7FFFFFFF, bold, fg, COL_NONE);
    int dots = 3 * glyph_adv('.', bold), n = 0, used = 0;
    while (s[n] && used + glyph_adv((unsigned char)s[n], bold) + dots <= w)
        used += glyph_adv((unsigned char)s[n++], bold);
    used = text_style(x, y, s, n, bold, fg, COL_NONE);
    return used + text_style(x + used, y, "...", 3, bold, fg, COL_NONE);
}

void gfx_text_bold(int x, int y, const char *s, uint32_t fg)
{
    text_style(x, y, s, 0x7FFFFFFF, 1, fg, COL_NONE);
}

/* text turned a quarter turn anticlockwise, read from the bottom up; (x, y)
 * is the bottom-left corner of the first character */
void gfx_text_up(int x, int y, const char *s, bool bold, int scale, uint32_t fg)
{
    for (; *s; s++) {
        unsigned char ch = *s;
        if (ch < 32 || ch > 126)
            ch = '?';
        const ui_glyph_t *g = &font_ui[bold][ch - 32];
        for (int row = 0; row < FONT_H; row++)
            for (int col = 0; col < 16; col++)
                if (g->rows[row] & (0x8000 >> col))
                    gfx_fill(x + row * scale, y - (col + g->xoff + 1) * scale, scale, scale, fg);
        y -= g->adv * scale;
    }
}

/* the large fonts of font_big.c */
int gfx_text_font(const big_font_t *f, int x, int y, const char *s, uint32_t fg)
{
    int start = x;
    for (; *s; s++) {
        unsigned char ch = *s;
        if (ch < 32 || ch > 126)
            ch = '?';
        const big_glyph_t *g = &f->glyphs[ch - 32];
        for (int row = 0; row < 32; row++) {
            uint32_t bits = g->rows[row];
            for (int col = 0; bits; col++, bits <<= 1)
                if (bits & 0x80000000u)
                    gfx_pixel(x + g->xoff + col, y + row, fg);
        }
        x += g->adv;
    }
    return x - start;
}

int gfx_font_width(const big_font_t *f, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        unsigned char ch = *s;
        w += f->glyphs[(ch < 32 || ch > 126 ? '?' : ch) - 32].adv;
    }
    return w;
}

void gfx_gradient(int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
    for (int j = 0; j < h; j++)
        gfx_fill(x, y + j, w, 1, h > 1 ? color_mix(top, bottom, j * 256 / (h - 1)) : top);
}

void gfx_grayscale(int x, int y, int w, int h)
{
    int x0 = MAX(x + vx, clip_x0), y0 = MAX(y + vy, clip_y0);
    int x1 = MIN(x + vx + w, clip_x1), y1 = MIN(y + vy + h, clip_y1);
    for (int row = y0; row < y1; row++)
        for (int col = x0; col < x1; col++) {
            uint32_t c = tgt[row * tw + col];
            uint32_t l = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 150 + (c & 0xFF) * 29) >> 8;
            tgt[row * tw + col] = l << 16 | l << 8 | l;
        }
}

/* text drawn scale times larger */
int gfx_text_big(int x, int y, const char *s, bool bold, int scale, uint32_t fg)
{
    int start = x;
    for (; *s; s++) {
        unsigned char ch = *s;
        if (ch < 32 || ch > 126)
            ch = '?';
        const ui_glyph_t *g = &font_ui[bold][ch - 32];
        for (int row = 0; row < FONT_H; row++)
            for (int col = 0; col < 16; col++)
                if (g->rows[row] & (0x8000 >> col))
                    gfx_fill(x + (col + g->xoff) * scale, y + row * scale, scale, scale, fg);
        x += g->adv * scale;
    }
    return x - start;
}

int gfx_text_big_width(const char *s, bool bold, int scale)
{
    int w = 0;
    for (; *s; s++)
        w += glyph_adv((unsigned char)*s, bold) * scale;
    return w;
}

void gfx_blit(int x, int y, int w, int h, const uint32_t *src, int stride)
{
    int ax = x + vx, ay = y + vy;
    int x0 = MAX(ax, clip_x0), y0 = MAX(ay, clip_y0);
    int x1 = MIN(ax + w, clip_x1), y1 = MIN(ay + h, clip_y1);
    if (x1 <= x0)
        return;
    for (int row = y0; row < y1; row++)
        memcpy(tgt + row * tw + x0, src + (row - ay) * stride + (x0 - ax), (x1 - x0) * 4);
}

/* ---- mouse pointer --------------------------------------------------------------- */

#define CUR_W 16
#define CUR_H 19
static const char *const arrow[CUR_H] = {
    "X           ",
    "XX          ",
    "X.X         ",
    "X..X        ",
    "X...X       ",
    "X....X      ",
    "X.....X     ",
    "X......X    ",
    "X.......X   ",
    "X........X  ",
    "X.........X ",
    "X......XXXXX",
    "X...X..X    ",
    "X..XX..X    ",
    "X.X  X..X   ",
    "XX   X..X   ",
    "X     X..X  ",
    "      X..X  ",
    "       XX   ",
};
static const char *const hourglass[CUR_H] = {
    "XXXXXXXXXXX ",
    "X.........X ",
    " X.......X  ",
    " X.XXXXX.X  ",
    "  X.XXX.X   ",
    "   X.X.X    ",
    "    X.X     ",
    "    X.X     ",
    "   X...X    ",
    "  X..X..X   ",
    " X...X...X  ",
    " X..XXX..X  ",
    "X.XXXXXXX.X ",
    "XXXXXXXXXXX ",
    "            ",
    "            ",
    "            ",
    "            ",
    "            ",
};
/* resize pointers: 16x16 with the hot spot in the middle */
static const char *const size_h[CUR_H] = {
    "                ", "                ", "                ", "                ",
    "    X      X    ", "   XX      XX   ", "  X.XXXXXXXX.X  ", " X............X ",
    "  X.XXXXXXXX.X  ", "   XX      XX   ", "    X      X    ", "                ",
    "                ", "                ", "                ", "                ",
    "                ", "                ", "                ",
};
static const char *const size_v[CUR_H] = {
    "       X        ", "      X.X       ", "     X...X      ", "    XXX.XXX     ",
    "      X.X       ", "      X.X       ", "      X.X       ", "      X.X       ",
    "      X.X       ", "      X.X       ", "      X.X       ", "    XXX.XXX     ",
    "     X...X      ", "      X.X       ", "       X        ", "                ",
    "                ", "                ", "                ",
};
static const char *const size_d1[CUR_H] = {     /* top-left to bottom-right */
    " XXXXX          ", " X...X          ", " X..X           ", " X.X.X          ",
    " XX X.X         ", "     X.X        ", "      X.X       ", "       X.X      ",
    "        X.X XX  ", "         X.X.X  ", "          X..X  ", "         X...X  ",
    "         XXXXX  ", "                ", "                ", "                ",
    "                ", "                ", "                ",
};
static const char *const size_d2[CUR_H] = {     /* top-right to bottom-left */
    "         XXXXX  ", "         X...X  ", "          X..X  ", "         X.X.X  ",
    "        X.X XX  ", "       X.X      ", "      X.X       ", "     X.X        ",
    " XX X.X         ", " X.X.X          ", " X..X           ", " X...X          ",
    " XXXXX          ", "                ", "                ", "                ",
    "                ", "                ", "                ",
};
static int cur_x = -100, cur_y = -100;
static bool busy;
static int shape_id;

static const char *const *current_shape(int *hx, int *hy)
{
    *hx = *hy = 0;
    if (busy)
        return hourglass;
    switch (shape_id) {
    case CURSOR_SIZE_H:  *hx = 7; *hy = 7; return size_h;
    case CURSOR_SIZE_V:  *hx = 7; *hy = 7; return size_v;
    case CURSOR_SIZE_D1: *hx = 7; *hy = 6; return size_d1;
    case CURSOR_SIZE_D2: *hx = 7; *hy = 6; return size_d2;
    default:             return arrow;
    }
}

static void cursor_draw(void)
{
    int hx, hy;
    const char *const *shape = current_shape(&hx, &hy);
    int ox = cur_x - hx, oy = cur_y - hy;
    for (int j = 0; j < CUR_H; j++) {
        int y = oy + j;
        if (y < 0 || y >= scr_h)
            continue;
        for (int i = 0; i < CUR_W && shape[j][i]; i++) {
            int x = ox + i;
            char c = shape[j][i];
            if (x < 0 || x >= scr_w || c == ' ')
                continue;
            fb_put(x, y, c == 'X' ? COL_BLACK : COL_WHITE);
        }
    }
    display_flush(ox, oy, CUR_W, CUR_H);
}

static void cursor_erase(void)
{
    gfx_present_rect(cur_x - 8, cur_y - 8, CUR_W + 8, CUR_H + 8);
}

void gfx_cursor_show(void) { cursor_draw(); }

void gfx_cursor_move(int x, int y)
{
    if (x == cur_x && y == cur_y)
        return;
    cursor_erase();
    cur_x = x;
    cur_y = y;
    cursor_draw();
}

void gfx_cursor_shape(int shape)
{
    if (shape == shape_id)
        return;
    cursor_erase();
    shape_id = shape;
    cursor_draw();
}

void gfx_cursor_set_busy(bool b)
{
    if (busy == b)
        return;
    cursor_erase();
    busy = b;
    cursor_draw();
}

static void outline_restore(void)
{
    if (!ol.on)
        return;
    ol.on = false;
    gfx_present_rect(ol.x, ol.y, ol.w, ol.t);
    gfx_present_rect(ol.x, ol.y + ol.h - ol.t, ol.w, ol.t);
    gfx_present_rect(ol.x, ol.y, ol.t, ol.h);
    gfx_present_rect(ol.x + ol.w - ol.t, ol.y, ol.t, ol.h);
}

void gfx_outline_show(int x, int y, int w, int h, int t)
{
    if (ol.on && ol.x == x && ol.y == y && ol.w == w && ol.h == h)
        return;
    outline_restore();
    ol = (typeof(ol)){ true, x, y, w, h, t };
    gfx_present_rect(x, y, w, t);
    gfx_present_rect(x, y + h - t, w, t);
    gfx_present_rect(x, y, t, h);
    gfx_present_rect(x + w - t, y, t, h);
    cursor_draw();
}

void gfx_outline_hide(void)
{
    outline_restore();
    cursor_draw();
}

/* ---- fatal error screen ------------------------------------------------------------ */

void gfx_panic_screen(const char *msg)
{
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, scr_h, COL_BLACK);
    int w = MIN(scr_w - 40, 600), h = 300;
    int x = (scr_w - w) / 2, y = (scr_h - h) / 2;
    gfx_fill(x, y, w, h, COL_RED);
    gfx_rect(x + 4, y + 4, w - 8, h - 8, COL_WHITE);
    gfx_rect(x + 6, y + 6, w - 12, h - 12, COL_WHITE);
    gfx_text_center(x, y + 20, w, " RibOS " RIBOS_VERSION " - fatal system error ", COL_RED, COL_WHITE);
    int ty = y + 56;
    const char *p = msg;
    while (*p && ty < y + h - 50) {
        const char *nl = strchr(p, '\n');
        int n = nl ? nl - p : (int)strlen(p);
        gfx_mono_n(x + 24, ty, p, MIN(n, (w - 48) / FONT_W), COL_WHITE, COL_NONE);
        ty += FONT_H + 2;
        p += n + (nl ? 1 : 0);
    }
    gfx_text_center(x, y + h - 36, w, "The system has been halted. Restart your computer.", COL_YELLOW, COL_NONE);
    busy = false;
    cur_x = cur_y = -100;
    gfx_present();
}

/* ---- glass, shadows and glow (the Aero look) ------------------------------------- */

static inline uint32_t blend(uint32_t a, uint32_t b, int t)     /* t/256 of b over a */
{
    uint32_t rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8;
    uint32_t g = ((a & 0x00FF00) * (256 - t) + (b & 0x00FF00) * t) >> 8;
    return (rb & 0xFF00FF) | (g & 0x00FF00);
}

/* a box blur of the target, rows y0..y1 and columns x0..x1, radius r, into out
 * (stride x1 - x0); pixels outside the target repeat the edge */
static uint32_t *blur_buf, *blur_tmp;
static int blur_cap;

static bool blur_region(int x0, int y0, int x1, int y1, int r)
{
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0)
        return false;
    int ew = w + 2 * r, eh = h + 2 * r;
    if (ew * eh > blur_cap) {
        kfree(blur_buf);
        kfree(blur_tmp);
        blur_cap = ew * eh + 4096;
        blur_buf = kmalloc(blur_cap * 4);
        blur_tmp = kmalloc(blur_cap * 4);
        if (!blur_buf || !blur_tmp) {
            kfree(blur_buf);
            kfree(blur_tmp);
            blur_buf = blur_tmp = NULL;
            blur_cap = 0;
            return false;
        }
    }
    /* horizontal pass over the extended rows, into blur_tmp (ew x eh, only w wide used) */
    int div = 2 * r + 1;
    for (int j = 0; j < eh; j++) {
        int sy = CLAMP(y0 - r + j, 0, th - 1);
        const uint32_t *src = tgt + sy * tw;
        uint32_t sr = 0, sg = 0, sb = 0;
        for (int k = -r; k <= r; k++) {
            uint32_t c = src[CLAMP(x0 - r + k, 0, tw - 1)];
            sr += (c >> 16) & 255, sg += (c >> 8) & 255, sb += c & 255;
        }
        uint32_t *o = blur_tmp + j * w;
        for (int i = 0; i < w; i++) {
            int cx = x0 + i;
            /* the window covers x0+i-r .. x0+i+r; it was set up for x0-r */
            uint32_t c_add = src[CLAMP(cx + r, 0, tw - 1)], c_sub = src[CLAMP(cx - r - 1, 0, tw - 1)];
            if (i == 0) {
                sr = sg = sb = 0;
                for (int k = -r; k <= r; k++) {
                    uint32_t c = src[CLAMP(cx + k, 0, tw - 1)];
                    sr += (c >> 16) & 255, sg += (c >> 8) & 255, sb += c & 255;
                }
            } else {
                sr += ((c_add >> 16) & 255) - ((c_sub >> 16) & 255);
                sg += ((c_add >> 8) & 255) - ((c_sub >> 8) & 255);
                sb += (c_add & 255) - (c_sub & 255);
            }
            o[i] = ((sr / div) << 16) | ((sg / div) << 8) | (sb / div);
        }
    }
    /* vertical pass into blur_buf (w x h) */
    for (int i = 0; i < w; i++) {
        uint32_t sr = 0, sg = 0, sb = 0;
        for (int k = 0; k < div; k++) {
            uint32_t c = blur_tmp[k * w + i];
            sr += (c >> 16) & 255, sg += (c >> 8) & 255, sb += c & 255;
        }
        for (int j = 0; j < h; j++) {
            blur_buf[j * w + i] = ((sr / div) << 16) | ((sg / div) << 8) | (sb / div);
            if (j + 1 < h) {
                uint32_t a = blur_tmp[(j + div) * w + i], s = blur_tmp[j * w + i];
                sr += ((a >> 16) & 255) - ((s >> 16) & 255);
                sg += ((a >> 8) & 255) - ((s >> 8) & 255);
                sb += (a & 255) - (s & 255);
            }
        }
    }
    return true;
}

/* how far in a row of a shape rounded at the top (radius rt) and bottom
 * (radius rb) starts */
static int round_inset(int j, int h, int rt, int rb)
{
    int r = 0, d = 0;
    if (j < rt)
        r = rt, d = rt - j;
    else if (j >= h - rb)
        r = rb, d = j - (h - rb) + 1;
    if (!r)
        return 0;
    int k = r * r - (r - d) * (r - d);
    int s = 0;
    while ((s + 1) * (s + 1) <= k)
        s++;
    return r - s;
}

/* frosted glass: what is behind, blurred and tinted (alpha/256 of tint) */
void gfx_glass_round(int x, int y, int w, int h, uint32_t tint, int alpha, int rt, int rb)
{
    int ax0 = x + vx, ay0 = y + vy;
    int x0 = MAX(ax0, clip_x0), y0 = MAX(ay0, clip_y0);
    int x1 = MIN(ax0 + w, clip_x1), y1 = MIN(ay0 + h, clip_y1);
    if (x1 <= x0 || y1 <= y0)
        return;
    bool blurred = blur_region(x0, y0, x1, y1, 4);
    int bw = x1 - x0;
    for (int j = y0; j < y1; j++) {
        int in = round_inset(j - ay0, h, rt, rb);
        uint32_t *row = tgt + j * tw;
        int from = MAX(x0, ax0 + in), to = MIN(x1, ax0 + w - in);
        for (int i = from; i < to; i++) {
            uint32_t c = blurred ? blur_buf[(j - y0) * bw + (i - x0)] : row[i];
            row[i] = blend(c, tint, alpha);
        }
    }
}

void gfx_glass(int x, int y, int w, int h, uint32_t tint, int alpha) { gfx_glass_round(x, y, w, h, tint, alpha, 0, 0); }

/* alpha/256 of colour c over a rectangle (rounded if r > 0) */
void gfx_fill_alpha(int x, int y, int w, int h, uint32_t c, int alpha)
{
    int ax0 = x + vx, ay0 = y + vy;
    int x0 = MAX(ax0, clip_x0), y0 = MAX(ay0, clip_y0);
    int x1 = MIN(ax0 + w, clip_x1), y1 = MIN(ay0 + h, clip_y1);
    for (int j = y0; j < y1; j++) {
        uint32_t *row = tgt + j * tw;
        for (int i = x0; i < x1; i++)
            row[i] = blend(row[i], c, alpha);
    }
}

void gfx_round_alpha(int x, int y, int w, int h, int r, uint32_t c, int alpha)
{
    for (int j = 0; j < h; j++) {
        int in = round_inset(j, h, r, r);
        gfx_fill_alpha(x + in, y + j, w - 2 * in, 1, c, alpha);
    }
}

/* the outline of a rounded rectangle, alpha/256 of c */
void gfx_round_outline_alpha(int x, int y, int w, int h, int r, uint32_t c, int alpha)
{
    int prev = round_inset(0, h, r, r);
    gfx_fill_alpha(x + prev, y, w - 2 * prev, 1, c, alpha);
    for (int j = 1; j < h - 1; j++) {
        int in = round_inset(j, h, r, r);
        int span = MAX(prev - in, 1);
        gfx_fill_alpha(x + in, y + j, span, 1, c, alpha);
        gfx_fill_alpha(x + w - in - span, y + j, span, 1, c, alpha);
        prev = in;
    }
    int last = round_inset(h - 1, h, r, r);
    gfx_fill_alpha(x + last, y + h - 1, w - 2 * last, 1, c, alpha);
}

/* a soft shadow around a rectangle, size pixels wide */
void gfx_shadow(int x, int y, int w, int h, int size, int strength)
{
    for (int j = -size; j < h + size; j++) {
        int dy = j < 0 ? -j : j >= h ? j - h + 1 : 0;
        int ay = y + j + vy;
        if (ay < clip_y0 || ay >= clip_y1)
            continue;
        uint32_t *row = tgt + ay * tw;
        for (int i = -size; i < w + size; i++) {
            int dx = i < 0 ? -i : i >= w ? i - w + 1 : 0;
            if (!dx && !dy) {
                i = w - 1;                  /* skip the inside */
                continue;
            }
            int d2 = dx * dx + dy * dy;
            if (d2 >= size * size)
                continue;
            int ax = x + i + vx;
            if (ax < clip_x0 || ax >= clip_x1)
                continue;
            int f = size * size - d2;       /* fades out with distance */
            int a = strength * f / (size * size);
            row[ax] = blend(row[ax], 0, a * f / (size * size));
        }
    }
}

/* text with a soft light glow behind it, as on glass title bars */
void gfx_text_glow(int x, int y, const char *s, bool bold, uint32_t fg, uint32_t glow, int strength)
{
    int w = (bold ? gfx_bold_width(s) : gfx_text_width(s)) + 12, h = FONT_H + 10;
    static uint8_t *mask;
    static int mask_cap;
    if (w * h > mask_cap) {
        kfree(mask);
        mask_cap = w * h;
        mask = kmalloc(mask_cap);
        if (!mask) {
            mask_cap = 0;
            return;
        }
    }
    memset(mask, 0, w * h);
    /* the text's pixels, spread by two in each direction */
    int cx = 6;
    for (const char *p = s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 126)
            ch = '?';
        const ui_glyph_t *g = &font_ui[bold ? 1 : 0][ch - 32];
        for (int row = 0; row < FONT_H; row++) {
            uint16_t bits = g->rows[row];
            for (int col = 0; bits; col++, bits <<= 1)
                if (bits & 0x8000)
                    for (int dy = -3; dy <= 3; dy++)
                        for (int dx = -4; dx <= 4; dx++) {
                            int mx = cx + g->xoff + col + dx, my = 5 + row + dy;
                            int d = dx * dx + dy * dy;
                            if (mx >= 0 && my >= 0 && mx < w && my < h && d <= 16) {
                                int v = 255 - d * 14;
                                if (mask[my * w + mx] < v)
                                    mask[my * w + mx] = (uint8_t)v;
                            }
                        }
        }
        cx += g->adv;
    }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int m = mask[j * w + i];
            if (!m)
                continue;
            int ax = x - 6 + i + vx, ay = y - 5 + j + vy;
            if (ax >= clip_x0 && ax < clip_x1 && ay >= clip_y0 && ay < clip_y1)
                tgt[ay * tw + ax] = blend(tgt[ay * tw + ax], glow, m * strength / 256);
        }
    if (bold)
        gfx_text_bold(x, y, s, fg);
    else
        gfx_text(x, y, s, fg, COL_NONE);
}

/* a w x h picture of a bigger one (box filter): thumbnails */
void gfx_blit_scaled(int x, int y, int w, int h, const uint32_t *src, int sw, int sh)
{
    if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0)
        return;
    for (int j = 0; j < h; j++) {
        int sy0 = j * sh / h, sy1 = MAX((j + 1) * sh / h, sy0 + 1);
        for (int i = 0; i < w; i++) {
            int sx0 = i * sw / w, sx1 = MAX((i + 1) * sw / w, sx0 + 1);
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int yy = sy0; yy < sy1; yy += 1 + (sy1 - sy0) / 4)
                for (int xx = sx0; xx < sx1; xx += 1 + (sx1 - sx0) / 4) {
                    uint32_t c = src[yy * sw + xx];
                    r += (c >> 16) & 255, g += (c >> 8) & 255, b += c & 255, n++;
                }
            gfx_pixel(x + i, y + j, ((r / n) << 16) | ((g / n) << 8) | (b / n));
        }
    }
}

/* a vertical gradient, alpha/256 over what is there */
void gfx_gradient_alpha(int x, int y, int w, int h, uint32_t top, uint32_t bottom, int a_top, int a_bottom)
{
    for (int j = 0; j < h; j++) {
        int t = h > 1 ? j * 256 / (h - 1) : 0;
        gfx_fill_alpha(x, y + j, w, 1, blend(top, bottom, t), a_top + (a_bottom - a_top) * t / 256);
    }
}

/* what is on the screen now (scr_w x scr_h): the Snipping Tool */
void gfx_copy_screen(uint32_t *out)
{
    memcpy(out, bb, scr_w * scr_h * 4);
}
