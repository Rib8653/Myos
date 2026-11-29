/* RibOS - colour schemes, desktop patterns and wallpapers, and the settings
 * file. Display Properties and the other Control Panel pages change these;
 * they are kept in RIBOS.INI. */
#include "gui.h"
#include "fs.h"

/* the XP look: blue, olive green and silver */
typedef struct {
    const char *name;
    uint32_t desktop, cap_top, cap_mid, cap_bottom, cap_in_top, cap_in_bottom, frame, frame_in, cap_text,
             cap_shadow, bar_top, bar_bottom, bar_light, tray_top, tray_bottom, task_btn, task_btn_down,
             face, sel, border, pane_top, pane_bottom, link;
} xp_scheme_t;
static const xp_scheme_t xp_schemes[] = {
    { "RibOS XP Blue", 0x004E98, 0x3A8DF7, 0x0058EE, 0x0040CB, 0xA7BEF0, 0x7C97E0, 0x0050E6, 0x7A96DF, COL_WHITE,
      0x0A1E6E, 0x3E82EC, 0x1C48B8, 0x6E9EF0, 0x1592EC, 0x0E6ED6, 0x3C81F3, 0x1A4DB8,
      0xECE9D8, 0x316AC5, 0x003C74, 0x7BA2E7, 0x6375D6, 0x215DC6 },
    { "RibOS XP Olive Green", 0x5A7346, 0xC1D09B, 0x9DB273, 0x7F9653, 0xD7DFC1, 0xB9C6A0, 0x8BA169, 0xB9C6A0,
      COL_WHITE, 0x4E5D33, 0xB5C786, 0x879D5E, 0xD5DEB6, 0xD1DAB0, 0xAEBF85, 0xBFCF96, 0x8FA463,
      0xECE9D8, 0x93A070, 0x37622A, 0xCCD9AD, 0xA5B884, 0x56662D },
    { "RibOS XP Silver", 0x5A7EDC, 0xFFFFFF, 0xDADBE6, 0xB7B8C9, 0xF4F4F6, 0xDCDCE3, 0xC8C9D5, 0xDCDCE3, COL_BLACK,
      0xFFFFFF, 0xF2F2F6, 0xA9AABC, 0xFFFFFF, 0xF4F4F8, 0xD2D2DC, 0xF5F5F8, 0xC4C5D2,
      0xE0DFE3, 0xB2B4BF, 0x4D4D69, 0xC4C8D4, 0xB1B3C8, 0x3C3C64 },
};
#define XP_COUNT ((int)ARRAY_SIZE(xp_schemes))

/* the Aero look (RibOS 7): glass frames in a tint of the scheme's colour */
typedef struct {
    const char *name;
    uint32_t tint, tint_in, bar, highlight;
    int alpha, alpha_in;
} aero_scheme_t;
static const aero_scheme_t aero_schemes[] = {
    { "RibOS 7 Aero",          0x4A86C8, 0xA8C4E0, 0x16243A, 0x3399FF, 110, 80 },
    { "RibOS 7 Aero Twilight", 0x2C4E7A, 0x8094B0, 0x0C1424, 0x3399FF, 140, 100 },
    { "RibOS 7 Aero Leaf",     0x4E9A56, 0xA8C8A8, 0x14301A, 0x3C9A48, 110, 80 },
    { "RibOS 7 Aero Rose",     0xC0567A, 0xD8A8B8, 0x341420, 0xD0507A, 110, 80 },
    { "RibOS 7 Aero Graphite", 0x5A6068, 0xB0B4B8, 0x18191C, 0x5A7088, 120, 90 },
};
#define AERO_COUNT ((int)ARRAY_SIZE(aero_schemes))

/* the RibOS 10 look: flat, with one accent colour */
typedef struct {
    const char *name;
    uint32_t accent, title, title_text, title_in, title_in_text, bar, bar_text;
} ten_scheme_t;
static const ten_scheme_t ten_schemes[] = {
    { "RibOS 10",                 0x0078D7, 0xFFFFFF, 0x000000, 0xFFFFFF, 0x999999, 0x101010, 0xFFFFFF },
    { "RibOS 10 Dark",            0x0078D7, 0x202020, 0xFFFFFF, 0x2B2B2B, 0x8A8A8A, 0x101010, 0xFFFFFF },
    { "RibOS 10 Accent Title Bars", 0x0063B1, 0x0063B1, 0xFFFFFF, 0xFFFFFF, 0x999999, 0x0A2A4A, 0xFFFFFF },
    { "RibOS 10 Light Taskbar",   0x0078D7, 0xFFFFFF, 0x000000, 0xFFFFFF, 0x999999, 0xEEEEEE, 0x000000 },
    { "RibOS 10 Plum",            0x881798, 0x881798, 0xFFFFFF, 0xFFFFFF, 0x999999, 0x2A0A30, 0xFFFFFF },
    { "RibOS 10 Forest",          0x107C10, 0x107C10, 0xFFFFFF, 0xFFFFFF, 0x999999, 0x0A240A, 0xFFFFFF },
};
#define TEN_COUNT ((int)ARRAY_SIZE(ten_schemes))

/* the classic look: name, desktop, active title (two ends), inactive title
 * (two ends), face, selection; the other 3D colours are worked out from the
 * face colour */
typedef struct { const char *name; uint32_t desktop, ta, ta2, ti, ti2, face, sel; } scheme_t;
static const scheme_t schemes[] = {
    { "Classic (RibOS Standard)", 0x008080, 0x000080, 0x000080, 0x808080, 0x808080, 0xC0C0C0, 0x000080 },
    { "Classic Gradient", 0x3A6EA5, 0x000080, 0x1084D0, 0x808080, 0xB4B4B4, 0xC0C0C0, 0x000080 },
    { "Classic Ocean",    0x1F4E79, 0x006080, 0x3AA0C8, 0x6888A0, 0x9CB8C8, 0xB8D0DC, 0x006080 },
    { "Classic Forest",   0x2E5E2E, 0x205020, 0x4C8C3C, 0x788870, 0xA0B098, 0xC0CCB8, 0x205020 },
    { "Classic Sunset",   0x8C4A2F, 0x800000, 0xD06020, 0x907060, 0xB89888, 0xD8C8B8, 0x800000 },
    { "Classic Plum",     0x503050, 0x800080, 0xB040A0, 0x806880, 0xA890A8, 0xC8BCC8, 0x800080 },
    { "Classic Graphite", 0x404850, 0x283038, 0x607080, 0x707880, 0x98A0A8, 0xB8BCC0, 0x384858 },
    { "Classic Monochrome", 0x808080, 0x000000, 0x000000, 0x808080, 0x808080, 0xC0C0C0, 0x000000 },
};
const int theme_count = TEN_COUNT + AERO_COUNT + XP_COUNT + (int)ARRAY_SIZE(schemes);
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

const char *theme_name(int i)
{
    i = CLAMP(i, 0, theme_count - 1);
    if (i < TEN_COUNT)
        return ten_schemes[i].name;
    i -= TEN_COUNT;
    if (i < AERO_COUNT)
        return aero_schemes[i].name;
    i -= AERO_COUNT;
    return i < XP_COUNT ? xp_schemes[i].name : schemes[i - XP_COUNT].name;
}

bool theme_is_xp(int i) { return i < TEN_COUNT + AERO_COUNT + XP_COUNT; }
bool theme_is_aero(int i) { return i < TEN_COUNT + AERO_COUNT; }
bool theme_is_ten(int i) { return i < TEN_COUNT; }

void theme_make(int i, theme_t *t)
{
    i = CLAMP(i, 0, theme_count - 1);
    memset(t, 0, sizeof *t);
    if (i < TEN_COUNT) {
        /* Aero's behaviour (Snap, Peek, search), drawn flat */
        const ten_scheme_t *k = &ten_schemes[i];
        theme_make(TEN_COUNT, t);
        t->name = k->name;
        t->ten = true;
        t->accent = k->accent;
        t->desktop = 0x00305F;
        t->title_active = t->title_active2 = k->title;
        t->title_active_text = k->title_text;
        t->title_inactive = t->title_inactive2 = k->title_in;
        t->title_inactive_text = k->title_in_text;
        t->frame = k->title == 0xFFFFFF ? mix(k->accent, 0x808080, 100) : k->title;
        t->frame_in = 0xAAAAAA;
        t->bar = k->bar;
        t->bar_text = k->bar_text;
        t->bar_hover = mix(k->bar, k->bar_text, 40);
        t->face = 0xF0F0F0;
        t->hilight = COL_WHITE;
        t->light = 0xE5E5E5;
        t->shadow = 0xADADAD;
        t->dark = 0x7A7A7A;
        t->highlight = k->accent;
        t->highlight_text = COL_WHITE;
        t->border = 0xADADAD;
        t->field_border = 0x7A7A7A;
        t->pane_top = t->pane_bottom = 0xFFFFFF;
        t->link = 0x0066B4;
        t->menu = 0xF2F2F2;
        t->tooltip = 0xFFFFFF;
        return;
    }
    i -= TEN_COUNT;
    if (i < AERO_COUNT) {
        /* the XP look's widgets, with Windows 7's colours and glass on top */
        const aero_scheme_t *a = &aero_schemes[i];
        theme_make(TEN_COUNT + AERO_COUNT, t);
        t->name = a->name;
        t->aero = true;
        t->glass = a->tint;
        t->glass_in = a->tint_in;
        t->glass_alpha = a->alpha;
        t->glass_alpha_in = a->alpha_in;
        t->bar_glass = a->bar;
        t->desktop = 0x1E5A9C;
        t->face = 0xF0F0F0;
        t->light = 0xE3E3E3;
        t->shadow = 0xA0A0A0;
        t->dark = 0x696969;
        t->highlight = a->highlight;
        t->highlight_text = COL_WHITE;
        t->title_active_text = COL_BLACK;
        t->title_inactive_text = 0x444444;
        t->border = 0x707070;
        t->field_border = 0xABADB3;
        t->pane_top = 0xF1F5FB;
        t->pane_bottom = 0xDCE6F4;
        t->link = 0x0066CC;
        t->menu = 0xF0F0F0;
        t->tooltip = 0xF5F7FB;
        return;
    }
    i -= AERO_COUNT;
    if (i < XP_COUNT) {
        const xp_scheme_t *x = &xp_schemes[i];
        t->name = x->name;
        t->xp = true;
        t->desktop = x->desktop;
        t->desktop_pattern = COL_BLACK;
        t->title_active = x->cap_mid;
        t->title_active2 = x->cap_bottom;
        t->title_active_text = x->cap_text;
        t->title_inactive = x->cap_in_top;
        t->title_inactive2 = x->cap_in_bottom;
        t->title_inactive_text = i == 2 ? 0x8C8C9C : 0xD8E4F8;
        t->face = x->face;
        t->hilight = COL_WHITE;
        t->light = mix(x->face, COL_WHITE, 128);
        t->shadow = mix(x->face, COL_BLACK, 90);
        t->dark = mix(x->face, COL_BLACK, 160);
        t->button_text = COL_BLACK;
        t->window = COL_WHITE;
        t->window_text = COL_BLACK;
        t->menu = COL_WHITE;
        t->menu_text = COL_BLACK;
        t->highlight = x->sel;
        t->highlight_text = i == 2 ? COL_BLACK : COL_WHITE;
        t->tooltip = 0xFFFFE1;
        t->cap_top = x->cap_top;
        t->cap_mid = x->cap_mid;
        t->cap_bottom = x->cap_bottom;
        t->cap_in_top = x->cap_in_top;
        t->cap_in_bottom = x->cap_in_bottom;
        t->frame = x->frame;
        t->frame_in = x->frame_in;
        t->cap_text_shadow = x->cap_shadow;
        t->bar_top = x->bar_top;
        t->bar_bottom = x->bar_bottom;
        t->bar_light = x->bar_light;
        t->tray_top = x->tray_top;
        t->tray_bottom = x->tray_bottom;
        t->start_top = 0x4CB847;
        t->start_bottom = 0x2E8A2A;
        t->task_btn = x->task_btn;
        t->task_btn_down = x->task_btn_down;
        t->border = x->border;
        t->field_border = 0x7F9DB9;
        t->pane_top = x->pane_top;
        t->pane_bottom = x->pane_bottom;
        t->link = x->link;
        return;
    }
    const scheme_t *s = &schemes[i - XP_COUNT];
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
    t->field_border = t->shadow;
    t->border = COL_BLACK;
    t->pane_top = mix(s->face, COL_WHITE, 128);
    t->pane_bottom = s->face;
    t->link = s->sel;
}

int wm_title_h(void) { return theme.ten ? 30 : theme.aero ? 21 : theme.xp ? 25 : 18; }
int wm_taskbar_h(void) { return theme.aero ? 40 : theme.xp ? 30 : 28; }
int wm_frame(void) { return theme.ten ? 1 : theme.aero ? 8 : 4; }
int wm_thin_frame(void) { return theme.ten ? 1 : theme.aero ? 7 : 3; }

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

const char *const wallpaper_names[] = { "(None)", "Clouds", "Sunrise", "Night Sky", "Blueprint", "Meadow", "RibOS 7", "RibOS 10" };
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

/* rolling green hills under a blue sky with a few clouds */
static void paint_meadow(uint32_t *buf, int w, int h)
{
    for (int y = 0; y < h; y++) {
        uint32_t sky = mix(0x1A55D0, 0x9CCBF5, y * 256 / h);
        for (int x = 0; x < w; x++) {
            int xs = x * 1024 / MAX(w, 1), ys = y * 768 / MAX(h, 1);
            int n = (noise(xs, ys * 3, 7, 21) * 4 + noise(xs, ys * 3, 6, 22) * 2 + noise(xs, ys * 2, 5, 23)) / 7;
            int cover = CLAMP((n - 150) * 3, 0, 220) * CLAMP(560 - ys, 0, 256) / 256;
            buf[y * w + x] = mix(sky, 0xFAFCFF, cover);
        }
    }
    /* three hills, the back ones paler; each a smooth curve */
    static const struct { int base, amp, period, seed; uint32_t top, bottom; } hills[3] = {
        { 470, 60, 8, 31, 0x7FB850, 0x5E9A36 },
        { 540, 70, 7, 32, 0x5CA732, 0x3E8420 },
        { 640, 90, 8, 33, 0x48A126, 0x2A6E12 },
    };
    for (int k = 0; k < 3; k++)
        for (int x = 0; x < w; x++) {
            int xs = x * 1024 / MAX(w, 1);
            int top = hills[k].base - (noise(xs + k * 300, 0, hills[k].period, hills[k].seed) - 128) * hills[k].amp / 128;
            top = top * h / 768;
            for (int y = MAX(top, 0); y < h; y++) {
                int t = CLAMP((y - top) * 256 / MAX(h - top, 1), 0, 255);
                uint32_t c = mix(hills[k].top, hills[k].bottom, t);
                int grain = (int)(hash2(x, y, 40 + k) & 15) - 8;            /* grass */
                buf[y * w + x] = mix(c, grain > 0 ? 0xA8D878 : 0x205010, ABS_DIFF(grain, 0) * 3);
            }
        }
}

/* RibOS 7: deep blue light with glowing ribbons sweeping across, and the
 * logo glowing in the middle */
void paint_seven_ex(uint32_t *buf, int w, int h, bool logo)
{
    int cx = w / 2, cy = h * 9 / 20;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int dx = (x - cx) * 1024 / MAX(w, 1), dy = (y - cy) * 1024 / MAX(h, 1);
            int d = (int)k_sqrt((double)(dx * dx + dy * dy));       /* 0 .. ~700 */
            uint32_t c = mix(0x2A7FD0, 0x082650, CLAMP(d * 256 / 620, 0, 255));
            buf[y * w + x] = c;
        }
    /* ribbons of light: curves y = base + amp * sin(x), bright at their centre line */
    static const struct { int base, amp, width; double freq, phase; uint32_t col; int strength; } rib[] = {
        { 560, 140, 70, 0.0045, 0.2, 0x7FE0FF, 120 },
        { 600, 160, 34, 0.0050, 0.9, 0xB8F4FF, 150 },
        { 520, 120, 120, 0.0038, 2.2, 0x3FA8F0, 90 },
        { 660, 90, 26, 0.0062, 1.7, 0xE8FFFF, 120 },
        { 470, 170, 16, 0.0044, 3.0, 0xFFFFFF, 110 },
    };
    for (unsigned k = 0; k < ARRAY_SIZE(rib); k++)
        for (int x = 0; x < w; x++) {
            int xs = x * 1024 / MAX(w, 1);
            double cyr = rib[k].base - rib[k].amp * k_sin(xs * rib[k].freq * 2 + rib[k].phase) - xs * 0.12;
            int c0 = (int)(cyr * h / 768);
            int half = rib[k].width * h / 768 + 1;
            for (int y = MAX(c0 - half * 2, 0); y < MIN(c0 + half * 2, h); y++) {
                int d = ABS_DIFF(y, c0);
                int a = rib[k].strength * MAX(0, 4 * half * half - d * d * 2) / (4 * half * half);
                /* the ribbons fade towards the edges of the screen */
                a = a * CLAMP(256 - ABS_DIFF(xs, 600) / 3, 40, 256) / 256;
                buf[y * w + x] = mix(buf[y * w + x], rib[k].col, CLAMP(a, 0, 255));
            }
        }
    if (!logo)
        return;
    /* a glow behind the logo, then the logo */
    int r = h / 5;
    for (int y = MAX(cy - r, 0); y < MIN(cy + r, h); y++)
        for (int x = MAX(cx - r, 0); x < MIN(cx + r, w); x++) {
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 < r * r)
                buf[y * w + x] = mix(buf[y * w + x], 0xC8F0FF, (r * r - d2) * 150 / (r * r));
        }
    int size = MAX(h / 7, 24);
    gfx_offscreen_begin(buf, w, h);
    for (int i = 6; i > 0; i--)
        gfx_round_alpha(cx - size / 2 - i * 2, cy - size / 2 - i * 2, size + i * 4, size + i * 4, size / 6 + i * 2, COL_WHITE, 18);
    logo_draw(cx - size / 2, cy - size / 2, size);
    gfx_gradient_alpha(cx - size / 2, cy - size / 2, size, size / 2, COL_WHITE, COL_WHITE, 90, 10);
    gfx_offscreen_end();
}

void paint_seven(uint32_t *buf, int w, int h) { paint_seven_ex(buf, w, h, true); }

/* RibOS 10: night blue, crossed by soft diagonal bands of light that
 * ripple gently, with a scatter of glints */
void paint_ten(uint32_t *buf, int w, int h)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int dx = (x - w * 3 / 4) * 1024 / MAX(w, 1), dy = (y - h / 4) * 1024 / MAX(h, 1);
            int d = (int)k_sqrt((double)(dx * dx + dy * dy));
            buf[y * w + x] = mix(0x1466B8, 0x020B22, CLAMP(d * 256 / 820, 0, 255));
        }
    /* bands: lines x + y*slope = c, rippled, brightest along their middle */
    static const struct { int pos, width, ripple, strength; uint32_t col; } band[] = {
        { 300, 90, 30, 70, 0x3A9AF0 }, { 520, 26, 16, 150, 0xA8DCFF }, { 600, 120, 40, 60, 0x2C7FD8 },
        { 760, 14, 10, 170, 0xE0F4FF }, { 840, 60, 24, 90, 0x5AB4FF },
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int xs = x * 1024 / MAX(w, 1), ys = y * 768 / MAX(h, 1);
            int along = xs + ys * 3 / 2;                         /* across the bands */
            uint32_t c = buf[y * w + x];
            for (unsigned k = 0; k < ARRAY_SIZE(band); k++) {
                int centre = band[k].pos + (int)(band[k].ripple * k_sin((xs - ys) * 0.006 + k));
                int d = ABS_DIFF(along, centre), half = band[k].width;
                if (d >= half * 2)
                    continue;
                int a = band[k].strength * (4 * half * half - d * d) / (4 * half * half);
                c = mix(c, band[k].col, CLAMP(a, 0, 255));
            }
            buf[y * w + x] = c;
        }
    /* glints near the brightest band */
    for (int i = 0; i < 90; i++) {
        uint32_t r = hash2(i, 7, 501);
        int x = r % MAX(w, 1), y = (r >> 12) % MAX(h, 1);
        int xs = x * 1024 / MAX(w, 1), ys = y * 768 / MAX(h, 1);
        if (ABS_DIFF(xs + ys * 3 / 2, 760) > 160)
            continue;
        int b = 120 + (r >> 24) % 120;
        buf[y * w + x] = mix(buf[y * w + x], COL_WHITE, b);
        if (x + 1 < w) buf[y * w + x + 1] = mix(buf[y * w + x + 1], COL_WHITE, b / 3);
        if (y + 1 < h) buf[(y + 1) * w + x] = mix(buf[(y + 1) * w + x], COL_WHITE, b / 3);
    }
}

static void paint_wallpaper(int which, uint32_t *buf, int w, int h)
{
    switch (which) {
    case 7:
        paint_ten(buf, w, h);
        break;
    case 6:
        paint_seven(buf, w, h);
        break;
    case 5:
        paint_meadow(buf, w, h);
        break;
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

/* the screen changed size: paint the wallpaper again */
void wallpaper_refresh(void)
{
    wall_made = -1;
    if (current_wallpaper && gfx_ready())
        make_wallpaper(current_wallpaper);
}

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
bool show_welcome = false;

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

/* the programs pinned to the taskbar, as a comma-separated list of file names */
char taskbar_pins[256] = "IEXPLORE.EXE,EXPLORER.EXE,TERMINAL.EXE";

static void ini_str(const char *text, uint32_t size, const char *key, char *out, size_t cap)
{
    size_t n = strlen(key);
    const char *end = text + size;
    for (const char *p = text; p < end;) {
        const char *nl = memchr(p, '\n', end - p);
        const char *le = nl ? nl : end;
        if ((size_t)(le - p) > n && !strncasecmp(p, key, n) && p[n] == '=') {
            size_t len = MIN((size_t)(le - p - n - 1), cap - 1);
            memcpy(out, p + n + 1, len);
            out[len] = 0;
            while (len && (out[len - 1] == '\r' || out[len - 1] == ' '))
                out[--len] = 0;
            return;
        }
        if (!nl)
            break;
        p = nl + 1;
    }
}

void settings_load(void)
{
    theme_apply(0);
    wallpaper_apply(7);
    file_t *f = fs_find("RIBOS.INI");
    if (!f || !f->data)
        return;
    char t[1024];
    uint32_t n = MIN(f->size, sizeof t - 1);
    memcpy(t, f->data, n);
    t[n] = 0;
    int sw = ini_int(t, n, "width", 0), sh = ini_int(t, n, "height", 0);
    if (sw >= 640 && sh >= 480 && sw <= 2560 && sh <= 1600 && (sw != scr_w || sh != scr_h) && gfx_set_mode(sw, sh))
        wall_made = -1;                 /* paint the wallpaper again at the new size */
    theme_apply(ini_int(t, n, "scheme", 0));
    pattern_apply(ini_int(t, n, "pattern", 0));
    wallpaper_apply(ini_int(t, n, "wallpaper", 7));
    saver_index = ini_int(t, n, "saver", 1);
    saver_minutes = CLAMP(ini_int(t, n, "saverwait", 5), 1, 60);
    dblclick_ms = CLAMP(ini_int(t, n, "doubleclick", 450), 200, 900);
    mouse_swap_buttons = ini_int(t, n, "swap", 0) != 0;
    tz_minutes = CLAMP(ini_int(t, n, "zone", 0), -12 * 60, 14 * 60);
    taskbar_clock = ini_int(t, n, "clock", 1) != 0;
    ini_str(t, n, "pins", taskbar_pins, sizeof taskbar_pins);
    show_welcome = ini_int(t, n, "welcome", 1) != 0;
}

void settings_save(void)
{
    char buf[900];
    int n = ksnprintf(buf, sizeof buf,
                      "; RibOS settings, written by Control Panel\n"
                      "[display]\nwidth=%d\nheight=%d\n"
                      "[desktop]\nscheme=%d\npattern=%d\nwallpaper=%d\nsaver=%d\nsaverwait=%d\n"
                      "[mouse]\ndoubleclick=%u\nswap=%d\n[clock]\nzone=%d\n[taskbar]\nclock=%d\npins=%s\n"
                      "[start]\nwelcome=%d\n",
                      scr_w, scr_h, current_theme, current_pattern, current_wallpaper, saver_index, saver_minutes,
                      (unsigned)dblclick_ms, mouse_swap_buttons ? 1 : 0, tz_minutes, taskbar_clock ? 1 : 0,
                      taskbar_pins, show_welcome ? 1 : 0);
    fs_write("RIBOS.INI", buf, n);
}
