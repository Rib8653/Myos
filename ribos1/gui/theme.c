/* RibOS - colour schemes, desktop patterns and the settings file.
 * Control Panel changes these; they are kept in RIBOS.INI. */
#include "gui.h"
#include "fs.h"

const theme_t themes[] = {
    { "RibOS Classic", COL_TEAL, COL_BLACK, COL_NAVY, COL_WHITE, COL_WHITE, COL_BLACK, COL_SILVER, COL_SILVER,
      COL_SILVER, COL_WHITE, COL_GRAY, COL_WHITE, COL_BLACK, COL_NAVY, COL_WHITE, COL_WHITE },
    { "Ocean", 0x1F4E79, 0x000000, 0x006080, COL_WHITE, 0xD8E8F0, 0x203040, 0x9CC4D8, 0xC8D8E0,
      0xB8D0DC, COL_WHITE, 0x6888A0, COL_WHITE, COL_BLACK, 0x006080, COL_WHITE, 0xE8F4F8 },
    { "Forest", 0x2E5E2E, 0x183018, 0x205020, COL_WHITE, 0xE0ECD8, 0x203020, 0xA8C0A0, 0xC8D4C0,
      0xC0CCB8, COL_WHITE, 0x788870, COL_WHITE, COL_BLACK, 0x205020, COL_WHITE, 0xF0F6EC },
    { "Sunset", 0x8C4A2F, 0x5A2A18, COL_MAROON, COL_WHITE, 0xF4E4D4, 0x402010, 0xD8B090, 0xE0C8B0,
      0xD8C8B8, COL_WHITE, 0x907060, COL_WHITE, COL_BLACK, COL_MAROON, COL_WHITE, 0xFFF4E8 },
    { "Plum", 0x503050, 0x301830, COL_PURPLE, COL_WHITE, 0xEADCEA, 0x301830, 0xC0A8C0, 0xD4C8D4,
      0xC8BCC8, COL_WHITE, 0x806880, COL_WHITE, COL_BLACK, COL_PURPLE, COL_WHITE, 0xF6EEF6 },
    { "Monochrome", COL_GRAY, COL_BLACK, COL_BLACK, COL_WHITE, COL_WHITE, COL_BLACK, COL_SILVER, COL_SILVER,
      COL_SILVER, COL_WHITE, COL_GRAY, COL_WHITE, COL_BLACK, COL_BLACK, COL_WHITE, COL_WHITE },
};
const int theme_count = ARRAY_SIZE(themes);
theme_t theme;
static int current_theme;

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

uint32_t dblclick_ms = 450;
bool mouse_swap_buttons;

void theme_apply(int i)
{
    current_theme = CLAMP(i, 0, theme_count - 1);
    theme = themes[current_theme];
}

int theme_index(void) { return current_theme; }
void pattern_apply(int i) { current_pattern = CLAMP(i, 0, pattern_count - 1); }
int pattern_index(void) { return current_pattern; }

void desktop_fill(int x, int y, int w, int h)
{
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

/* ---- RIBOS.INI ----------------------------------------------------------------
 * [desktop]
 * scheme=0
 * pattern=0
 * [mouse]
 * doubleclick=450
 * swap=0 */

static int ini_int(const char *text, const char *key, int def)
{
    size_t n = strlen(key);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (!strncasecmp(p, key, n) && p[n] == '=')
            return atoi(p + n + 1);
    return def;
}

void settings_load(void)
{
    theme_apply(0);
    file_t *f = fs_find("RIBOS.INI");
    if (!f)
        return;
    const char *t = (const char *)f->data;
    theme_apply(ini_int(t, "scheme", 0));
    pattern_apply(ini_int(t, "pattern", 0));
    dblclick_ms = CLAMP(ini_int(t, "doubleclick", 450), 200, 900);
    mouse_swap_buttons = ini_int(t, "swap", 0) != 0;
}

void settings_save(void)
{
    char buf[256];
    int n = ksnprintf(buf, sizeof buf,
                      "; RibOS settings, written by Control Panel\n"
                      "[desktop]\nscheme=%d\npattern=%d\n[mouse]\ndoubleclick=%u\nswap=%d\n",
                      current_theme, current_pattern, (unsigned)dblclick_ms, mouse_swap_buttons ? 1 : 0);
    fs_write("RIBOS.INI", buf, n);
}
