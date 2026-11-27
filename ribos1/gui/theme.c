/* RibOS - colour schemes, desktop patterns and wallpapers, and the settings
 * file. Display Properties and the other Control Panel pages change these;
 * they are kept in RIBOS.INI. */
#include "gui.h"
#include "fs.h"

/* name, desktop, active title (two ends), inactive title (two ends), face,
 * selection; the other 3D colours are worked out from the face colour */
typedef struct { const char *name; uint32_t desktop, ta, ta2, ti, ti2, face, sel; } scheme_t;
static const scheme_t schemes[] = {
    { "RibOS Standard", 0x008080, 0x000080, 0x000080, 0x808080, 0x808080, 0xC0C0C0, 0x000080 },
    { "RibOS Gradient", 0x3A6EA5, 0x000080, 0x1084D0, 0x808080, 0xB4B4B4, 0xC0C0C0, 0x000080 },
    { "Ocean",          0x1F4E79, 0x006080, 0x3AA0C8, 0x6888A0, 0x9CB8C8, 0xB8D0DC, 0x006080 },
    { "Forest",         0x2E5E2E, 0x205020, 0x4C8C3C, 0x788870, 0xA0B098, 0xC0CCB8, 0x205020 },
    { "Sunset",         0x8C4A2F, 0x800000, 0xD06020, 0x907060, 0xB89888, 0xD8C8B8, 0x800000 },
    { "Plum",           0x503050, 0x800080, 0xB040A0, 0x806880, 0xA890A8, 0xC8BCC8, 0x800080 },
    { "Graphite",       0x404850, 0x283038, 0x607080, 0x707880, 0x98A0A8, 0xB8BCC0, 0x384858 },
    { "Monochrome",     0x808080, 0x000000, 0x000000, 0x808080, 0x808080, 0xC0C0C0, 0x000000 },
};
const int theme_count = ARRAY_SIZE(schemes);
theme_t theme;
static int current_theme;

static uint32_t mix(uint32_t a, uint32_t b, int t)      /* t/256 of b */
{
    uint32_t r = (((a >> 16) & 0xFF) * (256 - t) + ((b >> 16) & 0xFF) * t) >> 8;
    uint32_t g = (((a >> 8) & 0xFF) * (256 - t) + ((b >> 8) & 0xFF) * t) >> 8;
    uint32_t bl = ((a & 0xFF) * (256 - t) + (b & 0xFF) * t) >> 8;
    return (r << 16) | (g << 8) | bl;
}

uint32_t color_mix(uint32_t a, uint32_t b, int t) { return mix(a, b, t); }

const char *theme_name(int i) { return schemes[CLAMP(i, 0, theme_count - 1)].name; }

void theme_make(int i, theme_t *t)
{
    const scheme_t *s = &schemes[CLAMP(i, 0, theme_count - 1)];
    memset(t, 0, sizeof *t);
    t->name = s->name;
    t->desktop = s->desktop;
    t->desktop_pattern = COL_BLACK;
    t->title_active = s->ta;
    t->title_active2 = s->ta2;
    t->title_active_text = COL_WHITE;
    t->title_inactive = s->ti;
    t->title_inactive2 = s->ti2;
    t->title_inactive_text = s->face;
    t->face = s->face;
    t->hilight = COL_WHITE;
    t->light = mix(s->face, COL_WHITE, 96);
    t->shadow = mix(s->face, COL_BLACK, 128);
    t->dark = COL_BLACK;
    t->button_text = COL_BLACK;
    t->window = COL_WHITE;
    t->window_text = COL_BLACK;
    t->menu = s->face;
    t->menu_text = COL_BLACK;
    t->highlight = s->sel;
    t->highlight_text = COL_WHITE;
    t->tooltip = 0xFFFFE1;
}

void theme_apply(int i)
{
    current_theme = CLAMP(i, 0, theme_count - 1);
    theme_make(current_theme, &theme);
}

int theme_index(void) { return current_theme; }

/* ---- patterns ---------------------------------------------------------------- */

const pattern_t patterns[] = {
    { "(None)",   { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { "Grid",     { 0xFF, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 } },
    { "Dots",     { 0x80, 0x00, 0x08, 0x00, 0x80, 0x00, 0x08, 0x00 } },
    { "Diagonal", { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01 } },
    { "Weave",    { 0x88, 0x54, 0x22, 0x45, 0x88, 0x15, 0x22, 0x51 } },
    { "Bricks",   { 0xFF, 0x80, 0x80, 0x80, 0xFF, 0x08, 0x08, 0x08 } },
    { "Waves",    { 0x00, 0x18, 0x24, 0xC3, 0x00, 0x18, 0x24, 0xC3 } },
    { "Ribs",     { 0x00, 0x7E, 0x00, 0x3C, 0x00, 0x7E, 0x00, 0x00 } },
};
const int pattern_count = ARRAY_SIZE(patterns);
static int current_pattern;

void pattern_apply(int i) { current_pattern = CLAMP(i, 0, pattern_count - 1); }
int pattern_index(void) { return current_pattern; }

/* ---- wallpapers: pictures worked out when chosen ------------------------------ */

const char *const wallpaper_names[] = { "(None)", "Clouds", "Sunrise", "Night Sky", "Blueprint" };
const int wallpaper_count = ARRAY_SIZE(wallpaper_names);
static int current_wallpaper;
static uint32_t *wall;              /* scr_w x scr_h, or NULL */
static int wall_w, wall_h, wall_made = -1;

static uint32_t hash2(int x, int y, uint32_t seed)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* smooth value noise in 0..255, cell size 1 << shift */
static int noise(int x, int y, int shift, uint32_t seed)
{
    int cx = x >> shift, cy = y >> shift, size = 1 << shift;
    int fx = ((x & (size - 1)) << 8) >> shift, fy = ((y & (size - 1)) << 8) >> shift;
    fx = fx * fx * (768 - 2 * fx) >> 16;            /* smoothstep */
    fy = fy * fy * (768 - 2 * fy) >> 16;
    int a = hash2(cx, cy, seed) & 255, b = hash2(cx + 1, cy, seed) & 255;
    int c = hash2(cx, cy + 1, seed) & 255, d = hash2(cx + 1, cy + 1, seed) & 255;
    int top = a + ((b - a) * fx >> 8), bottom = c + ((d - c) * fx >> 8);
    return top + ((bottom - top) * fy >> 8);
}

/* the sky with soft clouds, also used by the start-up screen */
void paint_clouds(uint32_t *buf, int w, int h, int stride)
{
    for (int y = 0; y < h; y++) {
        uint32_t sky = mix(0x2060C8, 0x78A8E8, y * 256 / h);
        for (int x = 0; x < w; x++) {
            int n = noise(x, y * 2, 7, 1) * 8 + noise(x, y * 2, 6, 2) * 4 + noise(x, y * 2, 5, 3) * 2 + noise(x, y, 4, 4);
            n /= 15;                                     /* 0..255 */
            int cover = CLAMP((n - 120) * 3, 0, 255);
            buf[y * stride + x] = mix(sky, 0xF4F8FF, cover);
        }
    }
}

static void paint_wallpaper(int which, uint32_t *buf, int w, int h)
{
    switch (which) {
    case 1:
        paint_clouds(buf, w, h, w);
        break;
    case 2: {                                           /* sunrise over hills */
        int horizon = h * 2 / 3;
        for (int y = 0; y < h; y++) {
            uint32_t c = y < horizon ? mix(0x203070, 0xF0A050, y * 256 / MAX(horizon, 1))
                                     : mix(0x305028, 0x183018, (y - horizon) * 256 / (h - horizon + 1));
            for (int x = 0; x < w; x++)
                buf[y * w + x] = c;
        }
        int sx = w * 2 / 3, sy = horizon - h / 16, r = MAX(h / 15, 3);
        for (int y = sy - r; y < sy + r; y++)
            for (int x = sx - r; x < sx + r; x++)
                if (y >= 0 && y < h && x >= 0 && x < w && (x - sx) * (x - sx) + (y - sy) * (y - sy) < r * r)
                    buf[y * w + x] = mix(0xFFE080, buf[y * w + x], 40);
        for (int x = 0; x < w; x++) {
            int xs = x * 800 / MAX(w, 1);
            int hill = horizon - h / 20 + (noise(xs, 0, 7, 9) - 128) * h / 2400 - noise(xs, 5, 5, 3) * h / 9600;
            for (int y = MAX(hill, 0); y < horizon + 2 && y < h; y++)
                buf[y * w + x] = 0x284820;
        }
        break;
    }
    case 3:                                             /* stars */
        for (int y = 0; y < h; y++) {
            uint32_t c = mix(0x000010, 0x101848, y * 256 / h);
            for (int x = 0; x < w; x++) {
                uint32_t r = hash2(x, y, 77);
                buf[y * w + x] = (r & 1023) == 0 ? 0xFFFFFF : (r & 1023) < 3 ? 0x8890C0 : c;
            }
        }
        break;
    case 4: {                                           /* blueprint grid */
        int big = MAX(w / 12, 8), small = MAX(big / 4, 2);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                buf[y * w + x] = (x % big == 0 || y % big == 0) ? 0x6890D0 : (x % small == 0 || y % small == 0) ? 0x2858A8 : 0x1C4890;
        break;
    }
    }
}

static void make_wallpaper(int which)
{
    if (!wall || wall_w != scr_w || wall_h != scr_h) {
        kfree(wall);
        wall = kmalloc(scr_w * scr_h * 4);
        wall_w = scr_w;
        wall_h = scr_h;
        if (!wall)
            return;
    }
    paint_wallpaper(which, wall, scr_w, scr_h);
    wall_made = which;
}

/* a small picture of the desktop for Display Properties */
void desktop_preview(int x, int y, int w, int h, int wallpaper, int pattern)
{
    if (wallpaper > 0) {
        uint32_t *buf = kmalloc(w * h * 4);
        if (buf) {
            paint_wallpaper(wallpaper, buf, w, h);
            gfx_blit(x, y, w, h, buf, w);
            kfree(buf);
            return;
        }
    }
    int saved_w = current_wallpaper, saved_p = current_pattern;
    current_wallpaper = 0;
    current_pattern = CLAMP(pattern, 0, pattern_count - 1);
    desktop_fill(x, y, w, h);
    current_wallpaper = saved_w;
    current_pattern = saved_p;
}

void wallpaper_apply(int i)
{
    current_wallpaper = CLAMP(i, 0, wallpaper_count - 1);
    if (current_wallpaper && wall_made != current_wallpaper && gfx_ready())
        make_wallpaper(current_wallpaper);
}

int wallpaper_index(void) { return current_wallpaper; }

void desktop_fill(int x, int y, int w, int h)
{
    if (current_wallpaper && wall && wall_made == current_wallpaper) {
        int x0 = MAX(x, 0), y0 = MAX(y, 0), x1 = MIN(x + w, wall_w), y1 = MIN(y + h, wall_h);
        if (x1 > x0)
            for (int j = y0; j < y1; j++)
                gfx_blit(x0, j, x1 - x0, 1, wall + j * wall_w + x0, wall_w);
        return;
    }
    gfx_fill(x, y, w, h, theme.desktop);
    if (!current_pattern)
        return;
    const uint8_t *rows = patterns[current_pattern].rows;
    for (int j = y; j < y + h; j++) {
        uint8_t bits = rows[j & 7];
        if (!bits)
            continue;
        for (int i = x; i < x + w; i++)
            if (bits & (0x80 >> (i & 7)))
                gfx_pixel(i, j, theme.desktop_pattern);
    }
}

/* ---- other settings ------------------------------------------------------------ */

uint32_t dblclick_ms = 450;
bool mouse_swap_buttons;
int saver_index = 1;                /* see saver_names in wm.c */
int saver_minutes = 5;
int tz_minutes;                     /* time zone: minutes east of UTC */
bool taskbar_clock = true;
bool show_welcome = true;

void local_time(rtc_time_t *t)
{
    rtc_time_t utc;
    rtc_read(&utc);
    rtc_from_unix(rtc_to_unix(&utc) + (int64_t)tz_minutes * 60, t);
}

/* ---- RIBOS.INI ----------------------------------------------------------------
 * [desktop] scheme= pattern= wallpaper= saver= saverwait=
 * [mouse] doubleclick= swap=
 * [clock] zone=          (minutes east of UTC)
 * [taskbar] clock= */

static int ini_int(const char *text, uint32_t size, const char *key, int def)
{
    size_t n = strlen(key);
    const char *end = text + size;
    for (const char *p = text; p < end;) {
        if ((size_t)(end - p) > n && !strncasecmp(p, key, n) && p[n] == '=')
            return atoi(p + n + 1);
        const char *nl = memchr(p, '\n', end - p);
        if (!nl)
            break;
        p = nl + 1;
    }
    return def;
}

void settings_load(void)
{
    theme_apply(0);
    file_t *f = fs_find("RIBOS.INI");
    if (!f || !f->data)
        return;
    char t[512];
    uint32_t n = MIN(f->size, sizeof t - 1);
    memcpy(t, f->data, n);
    t[n] = 0;
    theme_apply(ini_int(t, n, "scheme", 0));
    pattern_apply(ini_int(t, n, "pattern", 0));
    wallpaper_apply(ini_int(t, n, "wallpaper", 0));
    saver_index = ini_int(t, n, "saver", 1);
    saver_minutes = CLAMP(ini_int(t, n, "saverwait", 5), 1, 60);
    dblclick_ms = CLAMP(ini_int(t, n, "doubleclick", 450), 200, 900);
    mouse_swap_buttons = ini_int(t, n, "swap", 0) != 0;
    tz_minutes = CLAMP(ini_int(t, n, "zone", 0), -12 * 60, 14 * 60);
    taskbar_clock = ini_int(t, n, "clock", 1) != 0;
    show_welcome = ini_int(t, n, "welcome", 1) != 0;
}

void settings_save(void)
{
    char buf[400];
    int n = ksnprintf(buf, sizeof buf,
                      "; RibOS settings, written by Control Panel\n"
                      "[desktop]\nscheme=%d\npattern=%d\nwallpaper=%d\nsaver=%d\nsaverwait=%d\n"
                      "[mouse]\ndoubleclick=%u\nswap=%d\n[clock]\nzone=%d\n[taskbar]\nclock=%d\n"
                      "[start]\nwelcome=%d\n",
                      current_theme, current_pattern, current_wallpaper, saver_index, saver_minutes,
                      (unsigned)dblclick_ms, mouse_swap_buttons ? 1 : 0, tz_minutes, taskbar_clock ? 1 : 0,
                      show_welcome ? 1 : 0);
    fs_write("RIBOS.INI", buf, n);
}
