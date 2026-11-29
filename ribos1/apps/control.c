/* RibOS - Control Panel. CONTROL.EXE on its own opens the Control Panel
 * folder (in Explorer); with the name of a page it opens that page's
 * property sheet: Display, Mouse, Date/Time or Taskbar. Settings are kept in
 * RIBOS.INI. */
#include "apps.h"

enum { P_DISPLAY, P_MOUSE, P_DATETIME, P_TASKBAR, P_USERS };
enum { B_OK, B_CANCEL, B_APPLY, B_PREVIEW, B_WAIT_UP, B_WAIT_DOWN };

#define SHEET_W 404
#define SHEET_H 440
#define BW 75
#define BH 23

static const char *const display_tabs[] = { "Background", "Screen Saver", "Appearance", "Settings" };
static const char *const mouse_tabs[] = { "Buttons" };
static const char *const date_tabs[] = { "Date & Time", "Time Zone" };
static const char *const taskbar_tabs[] = { "Taskbar Options" };
static const char *const users_tabs[] = { "Users" };

static const struct { int minutes; const char *name; } zones[] = {
    { -720, "(UTC-12:00) Date Line West" },      { -660, "(UTC-11:00) Samoa" },
    { -600, "(UTC-10:00) Hawaii" },              { -540, "(UTC-09:00) Alaska" },
    { -480, "(UTC-08:00) Pacific Time" },        { -420, "(UTC-07:00) Mountain Time" },
    { -360, "(UTC-06:00) Central Time" },        { -300, "(UTC-05:00) Eastern Time" },
    { -240, "(UTC-04:00) Atlantic Time" },       { -210, "(UTC-03:30) Newfoundland" },
    { -180, "(UTC-03:00) Buenos Aires, Brasilia" }, { -120, "(UTC-02:00) Mid-Atlantic" },
    { -60, "(UTC-01:00) Azores, Cape Verde" },   { 0, "(UTC) London, Dublin, Lisbon" },
    { 60, "(UTC+01:00) Paris, Berlin, Rome" },   { 120, "(UTC+02:00) Athens, Helsinki, Cairo" },
    { 180, "(UTC+03:00) Moscow, Istanbul, Nairobi" }, { 210, "(UTC+03:30) Tehran" },
    { 240, "(UTC+04:00) Dubai, Baku" },          { 270, "(UTC+04:30) Kabul" },
    { 300, "(UTC+05:00) Karachi, Tashkent" },    { 330, "(UTC+05:30) Mumbai, New Delhi" },
    { 345, "(UTC+05:45) Kathmandu" },            { 360, "(UTC+06:00) Dhaka" },
    { 390, "(UTC+06:30) Yangon" },               { 420, "(UTC+07:00) Bangkok, Jakarta" },
    { 480, "(UTC+08:00) Beijing, Singapore, Perth" }, { 540, "(UTC+09:00) Tokyo, Seoul" },
    { 570, "(UTC+09:30) Adelaide, Darwin" },     { 600, "(UTC+10:00) Sydney, Melbourne" },
    { 660, "(UTC+11:00) Solomon Islands" },      { 720, "(UTC+12:00) Auckland, Fiji" },
    { 780, "(UTC+13:00) Tonga" },                { 840, "(UTC+14:00) Kiritimati" },
};
#define NZONES ((int)ARRAY_SIZE(zones))

typedef struct {
    int kind, tab;
    int wallpaper, pattern, scheme, saver, wait, res, res_top;
    int dbl_ms;
    bool swap, tested;
    int zone, zone_top;
    bool clock;
    int user;
    int pressed;
    bool sliding;
    uint32_t last_sec;
} sheet_t;

static int ntabs(sheet_t *s)
{
    switch (s->kind) {
    case P_DISPLAY:  return ARRAY_SIZE(display_tabs);
    case P_DATETIME: return ARRAY_SIZE(date_tabs);
    default:         return 1;
    }
}

static const char *const *tabs(sheet_t *s)
{
    switch (s->kind) {
    case P_DISPLAY:  return display_tabs;
    case P_MOUSE:    return mouse_tabs;
    case P_DATETIME: return date_tabs;
    case P_USERS:    return users_tabs;
    default:         return taskbar_tabs;
    }
}

static void button_xy(window_t *w, int i, int *x, int *y)
{
    *x = w->cw - 3 * (BW + 6) - 4 + i * (BW + 6);
    *y = w->ch - BH - 8;
}

/* the page area inside the tabs */
#define PX 16
#define PY 36

/* ---- pictures ------------------------------------------------------------------- */

static void monitor(int x, int y, int sw, int sh)
{
    gfx_fill(x, y, sw + 24, sh + 24, theme.face);
    ui_bevel(x, y, sw + 24, sh + 24, true);
    gfx_rect(x + 11, y + 11, sw + 2, sh + 2, COL_BLACK);
    gfx_fill(x + sw / 2 - 18, y + sh + 24, 60, 8, theme.face);
    ui_bevel(x + sw / 2 - 18, y + sh + 24, 60, 8, true);
    gfx_fill(x + sw + 14, y + sh + 16, 4, 3, COL_LIGHTGREEN);
}

static void scheme_preview(int x, int y, int pw, int ph, int index)
{
    theme_t saved = theme;
    theme_make(index, &theme);
    ui_sunken(x, y, pw, ph, theme.desktop);
    for (int k = 0; k < 2; k++) {
        bool active = k == 1;
        int wx = x + 10 + k * 18, wy = y + 10 + k * 28, ww = pw - 60, wh = ph - 46 - k * 20;
        gfx_fill(wx, wy, ww, wh, theme.face);
        ui_window_frame(wx, wy, ww, wh);
        uint32_t a = active ? theme.title_active : theme.title_inactive;
        uint32_t b = active ? theme.title_active2 : theme.title_inactive2;
        if (theme.xp) {
            gfx_gradient(wx + 1, wy + 1, ww - 2, 21, active ? theme.cap_top : theme.cap_in_top,
                         active ? theme.cap_bottom : theme.cap_in_bottom);
            gfx_fill(wx + 1, wy + 22, 3, wh - 23, active ? theme.frame : theme.frame_in);
            gfx_fill(wx + ww - 4, wy + 22, 3, wh - 23, active ? theme.frame : theme.frame_in);
            gfx_fill(wx + 1, wy + wh - 4, ww - 2, 3, active ? theme.frame : theme.frame_in);
            gfx_fill(wx + ww - 24, wy + 3, 18, 17, 0xD8542E);
            ui_round_outline(wx + ww - 24, wy + 3, 18, 17, COL_WHITE);
        } else {
            for (int i = 0; i < ww - 8; i += 2)
                gfx_fill(wx + 4 + i, wy + 4, 2, 18, color_mix(a, b, i * 256 / (ww - 8)));
        }
        gfx_text_bold(wx + 8, wy + 5, active ? "Active Window" : "Inactive Window",
                      active ? theme.title_active_text : theme.title_inactive_text);
        if (!active)
            continue;
        gfx_text(wx + 10, wy + 24, "Normal", theme.menu_text, COL_NONE);
        gfx_text(wx + 64, wy + 25, "Disabled", theme.hilight, COL_NONE);
        gfx_text(wx + 63, wy + 24, "Disabled", theme.shadow, COL_NONE);
        gfx_fill(wx + 122, wy + 23, 60, 18, theme.highlight);
        gfx_text(wx + 126, wy + 24, "Selected", theme.highlight_text, COL_NONE);
        ui_sunken(wx + 6, wy + 44, ww - 12, wh - 52, theme.window);
        gfx_text(wx + 12, wy + 48, "Window Text", theme.window_text, COL_NONE);
        ui_button(wx + ww - 90, wy + wh - 34, 70, 22, "OK", false, true);
    }
    theme = saved;
}

static void saver_preview(int x, int y, int sw, int sh, int which)
{
    gfx_fill(x, y, sw, sh, COL_BLACK);
    if (which == 2)
        for (int i = 0; i < 50; i++) {
            uint32_t r = (uint32_t)i * 2654435761u;
            gfx_pixel(x + (int)(r % sw), y + (int)((r >> 12) % sh), i % 3 ? COL_GRAY : COL_WHITE);
        }
    if (which == 3)
        for (int i = 0; i < 4; i++) {
            uint32_t c = i & 1 ? 0x40C0FF : 0xFF60C0;
            gfx_line(x + 20 + i * 6, y + 20 + i * 5, x + sw - 30 + i * 3, y + 30 + i * 4, c);
            gfx_line(x + sw - 30 + i * 3, y + 30 + i * 4, x + sw / 2 + i * 4, y + sh - 20 + i, c);
            gfx_line(x + sw / 2 + i * 4, y + sh - 20 + i, x + 20 + i * 6, y + 20 + i * 5, c);
        }
    if (which == 4) {
        logo_draw(x + sw / 2 - 16, y + sh / 2 - 26, 32);
        gfx_text_center(x, y + sh / 2 + 10, sw, "RibOS " RIBOS_VERSION, COL_WHITE, COL_NONE);
    }
    if (which == 0)
        desktop_preview(x, y, sw, sh, wallpaper_index(), pattern_index());
}

static void taskbar_preview(int x, int y, int pw, bool clock)
{
    ui_sunken(x, y, pw, 72, theme.desktop);
    int by = y + 42;
    gfx_fill(x + 2, by, pw - 4, 28, theme.face);
    gfx_hline(x + 2, by, pw - 4, theme.hilight);
    gfx_fill(x + 5, by + 3, 56, 22, theme.face);
    ui_bevel(x + 5, by + 3, 56, 22, true);
    logo_draw(x + 9, by + 6, 16);
    gfx_text_bold(x + 28, by + 6, "Start", theme.button_text);
    gfx_fill(x + 66, by + 3, 120, 22, theme.face);
    ui_bevel(x + 66, by + 3, 120, 22, true);
    icon_draw_small(ICON_NOTEPAD, x + 70, by + 6);
    gfx_text(x + 90, by + 6, "Notepad", theme.button_text, COL_NONE);
    if (clock) {
        ui_bevel_thin(x + pw - 76, by + 3, 70, 22, false);
        gfx_text(x + pw - 66, by + 6, "3:45 PM", theme.button_text, COL_NONE);
    }
}

static void calendar(int x, int y, const rtc_time_t *t)
{
    static const int mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int days = mdays[t->month - 1] + (t->month == 2 && (t->year % 4 == 0 && (t->year % 100 || t->year % 400 == 0)));
    int first = ((t->weekday - (t->day - 1)) % 7 + 7) % 7;
    ui_sunken(x, y, 180, 126, theme.window);
    static const char dn[] = "SMTWTFS";
    for (int i = 0; i < 7; i++) {
        char c[2] = { dn[i], 0 };
        gfx_fill(x + 2 + i * 25, y + 2, 25, 17, theme.shadow);
        gfx_text_center(x + 2 + i * 25, y + 2, 25, c, COL_WHITE, COL_NONE);
    }
    for (int d = 1; d <= days; d++) {
        int cell = first + d - 1, cx = x + 2 + (cell % 7) * 25, cy = y + 20 + (cell / 7) * 17;
        char buf[4];
        ksnprintf(buf, sizeof buf, "%d", d);
        bool today = d == t->day;
        if (today)
            gfx_fill(cx + 1, cy, 23, 16, theme.highlight);
        gfx_text_center(cx, cy, 25, buf, today ? theme.highlight_text : theme.window_text, COL_NONE);
    }
}

static void clock_face(int cx, int cy, int r, const rtc_time_t *t)
{
    gfx_fill_circle(cx, cy, r, theme.light);
    gfx_circle(cx, cy, r, theme.shadow);
    for (int i = 0; i < 12; i++) {
        double a = i * K_PI / 6;
        int px = cx + (int)((r - 6) * k_sin(a)), py = cy - (int)((r - 6) * k_cos(a));
        gfx_fill(px - 1, py - 1, 3, 3, i % 3 ? theme.shadow : COL_NAVY);
    }
    double ha = ((t->hour % 12) + t->min / 60.0) * K_PI / 6, ma = t->min * K_PI / 30, sa = t->sec * K_PI / 30;
    gfx_thick_line(cx, cy, cx + (int)(r * 0.5 * k_sin(ha)), cy - (int)(r * 0.5 * k_cos(ha)), 3, COL_BLACK);
    gfx_thick_line(cx, cy, cx + (int)(r * 0.75 * k_sin(ma)), cy - (int)(r * 0.75 * k_cos(ma)), 2, COL_BLACK);
    gfx_line(cx, cy, cx + (int)(r * 0.8 * k_sin(sa)), cy - (int)(r * 0.8 * k_cos(sa)), COL_RED);
}

int zone_find(int minutes);
int zone_count(void) { return NZONES; }
const char *zone_name(int i) { return zones[CLAMP(i, 0, NZONES - 1)].name; }
int zone_minutes(int i) { return zones[CLAMP(i, 0, NZONES - 1)].minutes; }

static int zone_index(int minutes)
{
    for (int i = 0; i < NZONES; i++)
        if (zones[i].minutes == minutes)
            return i;
    return 13;
}

/* ---- lists with a scroll bar ----------------------------------------------------- */

#define LIST_ROWS 6
#define LIST_H (LIST_ROWS * 18 + 4)

static void scrolled_list(int x, int y, int w, const char *const *names, int n, int sel, int top)
{
    bool bar = n > LIST_ROWS;
    ui_list(x, y, w - (bar ? SCROLLBAR_W : 0), LIST_H, names, n, sel, top);
    if (bar)
        ui_scrollbar(x + w - SCROLLBAR_W, y, LIST_H, n, LIST_ROWS, top);
}

static void scrolled_list_hit(int px, int py, int x, int y, int w, int n, int *top, int *sel)
{
    bool bar = n > LIST_ROWS;
    if (bar) {
        int pos = ui_scrollbar_click(px, py, x + w - SCROLLBAR_W, y, LIST_H, n, LIST_ROWS, *top);
        if (pos >= 0) {
            *top = pos;
            return;
        }
    }
    int i = ui_list_hit(px, py, x, y, w - (bar ? SCROLLBAR_W : 0), LIST_H, n, *top);
    if (i >= 0)
        *sel = i;
}

/* ---- painting --------------------------------------------------------------------- */

static void paint(window_t *w)
{
    sheet_t *s = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    ui_tabs(6, 6, w->cw - 12, w->ch - 50, tabs(s), ntabs(s), s->tab);
    int pw = w->cw - 2 * PX;
    char buf[96];

    if (s->kind == P_DISPLAY && s->tab == 0) {
        monitor(PX + pw / 2 - 98, PY, 172, 128);
        desktop_preview(PX + pw / 2 - 86, PY + 12, 172, 128, s->wallpaper, s->pattern);
        ui_groupbox(PX, PY + 176, pw / 2 - 6, 150, "Pattern");
        const char *pn[16];
        for (int i = 0; i < pattern_count; i++)
            pn[i] = patterns[i].name;
        scrolled_list(PX + 10, PY + 198, pw / 2 - 26, pn, pattern_count, s->pattern, 0);
        ui_groupbox(PX + pw / 2 + 6, PY + 176, pw / 2 - 6, 150, "Wallpaper");
        scrolled_list(PX + pw / 2 + 16, PY + 198, pw / 2 - 26, wallpaper_names, wallpaper_count, s->wallpaper, 0);
        if (s->wallpaper)
            gfx_text(PX, PY + 336, "A wallpaper covers the pattern.", theme.shadow, COL_NONE);
    } else if (s->kind == P_DISPLAY && s->tab == 1) {
        monitor(PX + pw / 2 - 98, PY, 172, 128);
        saver_preview(PX + pw / 2 - 86, PY + 12, 172, 128, s->saver);
        ui_groupbox(PX, PY + 176, pw, 150, "Screen Saver");
        scrolled_list(PX + 10, PY + 198, 180, saver_names, saver_count, s->saver, 0);
        int bx = PX + 206;
        ui_button(bx, PY + 198, BW + 10, BH, "Preview", s->pressed == B_PREVIEW, false);
        gfx_text(bx, PY + 240, "Wait:", theme.button_text, COL_NONE);
        ksnprintf(buf, sizeof buf, "%d", s->wait);
        ui_edit(bx + 40, PY + 236, 40, buf, -1);
        ui_button(bx + 82, PY + 236, 16, 11, "", s->pressed == B_WAIT_UP, false);
        ui_button(bx + 82, PY + 247, 16, 11, "", s->pressed == B_WAIT_DOWN, false);
        ui_arrow(bx + 89, PY + 241, 0, COL_BLACK);
        ui_arrow(bx + 89, PY + 252, 1, COL_BLACK);
        gfx_text(bx + 104, PY + 240, "minutes", theme.button_text, COL_NONE);
        gfx_text(PX, PY + 336, "A key press or a move of the mouse ends it.", theme.shadow, COL_NONE);
    } else if (s->kind == P_DISPLAY && s->tab == 2) {
        scheme_preview(PX, PY, pw, 196, s->scheme);
        gfx_text(PX, PY + 208, "Scheme:", theme.button_text, COL_NONE);
        const char *sn[48];
        for (int i = 0; i < theme_count; i++)
            sn[i] = theme_name(i);
        scrolled_list(PX, PY + 228, pw, sn, theme_count, s->scheme, MAX(s->scheme - LIST_ROWS + 1, 0));
    } else if (s->kind == P_DISPLAY && s->tab == 3) {
        monitor(PX + pw / 2 - 98, PY, 172, 128);
        desktop_preview(PX + pw / 2 - 86, PY + 12, 172, 128, s->wallpaper, s->pattern);
        static char names[16][24];
        const char *rn[16];
        for (int i = 0; i < gfx_mode_count && i < 16; i++) {
            ksnprintf(names[i], sizeof names[i], "%d by %d pixels", gfx_modes[i][0], gfx_modes[i][1]);
            rn[i] = names[i];
        }
        gfx_text(PX, PY + 160, "Screen resolution:", theme.button_text, COL_NONE);
        scrolled_list(PX, PY + 178, pw / 2, rn, gfx_mode_count, s->res, s->res_top);
        ksnprintf(buf, sizeof buf, "Now:  %d by %d", scr_w, scr_h);
        gfx_text(PX + pw / 2 + 14, PY + 180, buf, theme.button_text, COL_NONE);
        gfx_text(PX + pw / 2 + 14, PY + 200, "True Color (32 bit)", theme.button_text, COL_NONE);
        ksnprintf(buf, sizeof buf, "%s", gfx_driver_name());
        gfx_text(PX + pw / 2 + 14, PY + 220, buf, theme.shadow, COL_NONE);
        gfx_text(PX, PY + 300, "Click Apply to change the size of the screen.", theme.shadow, COL_NONE);
    } else if (s->kind == P_MOUSE) {
        ui_groupbox(PX, PY, pw, 116, "Button configuration");
        ui_radio(PX + 14, PY + 24, "Right-handed", !s->swap);
        ui_radio(PX + 14, PY + 48, "Left-handed", s->swap);
        icon_draw(ICON_MOUSE, PX + pw - 50, PY + 30);
        gfx_text(PX + 150, PY + 24, "Left button:", theme.button_text, COL_NONE);
        gfx_text(PX + 160, PY + 42, s->swap ? "Context menu" : "Select, drag", theme.shadow, COL_NONE);
        gfx_text(PX + 150, PY + 64, "Right button:", theme.button_text, COL_NONE);
        gfx_text(PX + 160, PY + 82, s->swap ? "Select, drag" : "Context menu", theme.shadow, COL_NONE);
        ui_groupbox(PX, PY + 128, pw, 150, "Double-click speed");
        gfx_text(PX + 14, PY + 154, "Slow", theme.button_text, COL_NONE);
        gfx_text(PX + 214, PY + 154, "Fast", theme.button_text, COL_NONE);
        ui_slider(PX + 54, PY + 150, 150, 0, 700, 900 - s->dbl_ms);
        gfx_text(PX + 14, PY + 200, "Test area:", theme.button_text, COL_NONE);
        ui_sunken(PX + 100, PY + 194, pw - 116, 70, theme.window);
        icon_draw(s->tested ? ICON_FOLDER_OPEN : ICON_FOLDER, PX + 100 + (pw - 116) / 2 - 16, PY + 212);
        gfx_text(PX + 14, PY + 222, "Double-click", theme.shadow, COL_NONE);
        gfx_text(PX + 14, PY + 238, "the folder.", theme.shadow, COL_NONE);
    } else if (s->kind == P_DATETIME && s->tab == 0) {
        rtc_time_t t;
        local_time(&t);
        ui_groupbox(PX, PY, 206, 186, "Date");
        ksnprintf(buf, sizeof buf, "%s %d", rtc_month_names[t.month - 1], t.year);
        gfx_text(PX + 12, PY + 24, buf, theme.button_text, COL_NONE);
        calendar(PX + 12, PY + 48, &t);
        ui_groupbox(PX + 216, PY, pw - 216, 186, "Time");
        clock_face(PX + 216 + (pw - 216) / 2, PY + 84, 52, &t);
        int h = t.hour % 12;
        ksnprintf(buf, sizeof buf, "%d:%02d:%02d %s", h ? h : 12, t.min, t.sec, t.hour < 12 ? "AM" : "PM");
        ui_edit(PX + 226, PY + 150, pw - 236, buf, -1);
        ksnprintf(buf, sizeof buf, "Time zone: %s", zones[zone_index(tz_minutes)].name);
        gfx_text(PX, PY + 200, buf, theme.button_text, COL_NONE);
        gfx_text(PX, PY + 224, "The date and time come from your computer's", theme.shadow, COL_NONE);
        gfx_text(PX, PY + 240, "clock. Choose where you are under Time Zone.", theme.shadow, COL_NONE);
    } else if (s->kind == P_DATETIME && s->tab == 1) {
        gfx_text(PX, PY, "Time zone:", theme.button_text, COL_NONE);
        const char *zn[NZONES];
        for (int i = 0; i < NZONES; i++)
            zn[i] = zones[i].name;
        scrolled_list(PX, PY + 22, pw, zn, NZONES, s->zone, s->zone_top);
        gfx_text(PX, PY + 146, "Clocks are not moved for daylight saving time:", theme.shadow, COL_NONE);
        gfx_text(PX, PY + 162, "in summer, pick the zone one hour ahead.", theme.shadow, COL_NONE);
    } else if (s->kind == P_USERS) {
        gfx_text(PX, PY, "The people who can use this computer:", theme.button_text, COL_NONE);
        ui_sunken(PX, PY + 20, pw, 200, theme.window);
        for (int i = 0; i < users_count(); i++) {
            user_t *u = users_get(i);
            int y = PY + 24 + i * 52;
            if (y + 50 > PY + 218)
                break;
            if (i == s->user)
                gfx_fill(PX + 2, y, pw - 4, 50, theme.highlight);
            user_picture(PX + 8, y + 3, 44, u->picture);
            uint32_t fg = i == s->user ? theme.highlight_text : theme.window_text;
            gfx_text_bold(PX + 62, y + 8, u->name, fg);
            gfx_text(PX + 62, y + 26, u->hash ? "Password protected" : "No password", fg, COL_NONE);
            if (i == users_current())
                gfx_text(PX + pw - 90, y + 8, "(logged on)", fg, COL_NONE);
        }
        static const char *const ul[4] = { "Create...", "Password...", "Picture", "Remove" };
        for (int i = 0; i < 4; i++)
            ui_button(PX + i * 92, PY + 232, 86, BH, ul[i], s->pressed == 10 + i, false);
        if (!users_installed())
            gfx_text(PX, PY + 266, "Accounts are kept once RibOS is installed on a disk.", theme.shadow, COL_NONE);
    } else if (s->kind == P_TASKBAR) {
        taskbar_preview(PX, PY, pw, s->clock);
        ui_checkbox(PX, PY + 90, "Show clock", s->clock);
        gfx_text(PX, PY + 120, "The taskbar stays along the bottom of the screen.", theme.shadow, COL_NONE);
        gfx_text(PX, PY + 136, "Right-click it to arrange your windows.", theme.shadow, COL_NONE);
    }

    static const char *const labels[3] = { "OK", "Cancel", "Apply" };
    for (int i = 0; i < 3; i++) {
        int x, y;
        button_xy(w, i, &x, &y);
        ui_button(x, y, BW, BH, labels[i], s->pressed == i, i == 0);
    }
}

/* ---- behaviour -------------------------------------------------------------------- */

/* ---- User Accounts ---------------------------------------------------------------- */

static char new_name[32];

static void new_password_cb(void *ctx, bool ok, const char *text)
{
    (void)ctx;
    if (!ok)
        return;
    if (!users_add(new_name, text, (int)(rand32() % USER_PICTURES)))
        wm_message_icon("User Accounts", "That name is already used, or there are too many accounts.", ICON_ERROR);
    wm_invalidate();
}

static void new_name_cb(void *ctx, bool ok, const char *text)
{
    if (!ok || !text[0])
        return;
    strlcpy(new_name, text, sizeof new_name);
    wm_prompt_secret("Create a New Account", "Type a password (or leave it empty):", new_password_cb, ctx);
}

static int pw_user;

static void change_password_cb(void *ctx, bool ok, const char *text)
{
    (void)ctx;
    user_t *u = users_get(pw_user);
    if (!ok || !u)
        return;
    u->hash = password_hash(text);
    users_save();
    wm_invalidate();
}

static void remove_cb(void *ctx, bool ok)
{
    (void)ctx;
    if (ok && !users_remove(pw_user))
        wm_message_icon("User Accounts", "You cannot remove the account that is logged on, or the last account.",
                        ICON_WARNING);
    wm_invalidate();
}

static void user_action(window_t *w, int action)
{
    sheet_t *s = w->data;
    user_t *u = users_get(s->user);
    pw_user = s->user;
    switch (action) {
    case 0:
        wm_prompt("Create a New Account", "Type a name for the new account:", "", new_name_cb, w);
        break;
    case 1:
        if (u)
            wm_prompt_secret("Change Password", "Type a new password (or leave it empty for none):",
                             change_password_cb, w);
        break;
    case 2:
        if (u) {
            u->picture = (u->picture + 1) % USER_PICTURES;
            users_save();
        }
        break;
    case 3:
        if (u)
            wm_confirm("User Accounts", "Remove this account? Files on this computer are kept.", remove_cb, w);
        break;
    }
    wm_invalidate();
}

static void apply(sheet_t *s)
{
    switch (s->kind) {
    case P_DISPLAY:
        pattern_apply(s->pattern);
        if (s->wallpaper != wallpaper_index()) {
            gfx_cursor_set_busy(true);
            wallpaper_apply(s->wallpaper);
            gfx_cursor_set_busy(false);
        }
        theme_apply(s->scheme);
        if (s->res >= 0 && (gfx_modes[s->res][0] != scr_w || gfx_modes[s->res][1] != scr_h) &&
            !wm_set_screen(gfx_modes[s->res][0], gfx_modes[s->res][1]))
            wm_message_icon("Display", "This display can't change its size: it is the one the computer's "
                            "firmware set up. In UTM, set the VM's display to virtio-gpu-pci.", ICON_INFO);
        saver_index = s->saver;
        saver_minutes = s->wait;
        break;
    case P_MOUSE:
        dblclick_ms = s->dbl_ms;
        mouse_swap_buttons = s->swap;
        break;
    case P_DATETIME:
        tz_minutes = zones[s->zone].minutes;
        break;
    case P_TASKBAR:
        taskbar_clock = s->clock;
        break;
    }
    settings_save();
    files_changed();
    wm_invalidate();
}

static int button_at(window_t *w, int x, int y)
{
    for (int i = 0; i < 3; i++) {
        int bx, by;
        button_xy(w, i, &bx, &by);
        if (ui_hit(x, y, bx, by, BW, BH))
            return i;
    }
    sheet_t *s = w->data;
    if (s->kind == P_USERS)
        for (int i = 0; i < 4; i++)
            if (ui_hit(x, y, PX + i * 92, PY + 232, 86, BH))
                return 10 + i;
    if (s->kind == P_DISPLAY && s->tab == 1) {
        int bx = PX + 206;
        if (ui_hit(x, y, bx, PY + 198, BW + 10, BH)) return B_PREVIEW;
        if (ui_hit(x, y, bx + 82, PY + 236, 16, 11)) return B_WAIT_UP;
        if (ui_hit(x, y, bx + 82, PY + 247, 16, 11)) return B_WAIT_DOWN;
    }
    return -1;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    sheet_t *s = w->data;
    int pw = w->cw - 2 * PX;
    (void)buttons;
    if (ev == EV_MOVE) {
        if (s->sliding) {
            s->dbl_ms = 900 - ui_slider_value(x, PX + 54, 150, 0, 700);
            wm_invalidate();
        }
        return;
    }
    if (ev == EV_UP) {
        s->sliding = false;
        int was = s->pressed;
        s->pressed = -1;
        wm_invalidate();
        if (was < 0 || was != button_at(w, x, y))
            return;
        switch (was) {
        case B_OK:        apply(s); wm_close(w); break;
        case B_CANCEL:    wm_close(w); break;
        case B_APPLY:     apply(s); break;
        case B_PREVIEW:   if (s->saver) wm_start_saver(s->saver); break;
        case B_WAIT_UP:   s->wait = MIN(s->wait + 1, 60); break;
        case B_WAIT_DOWN: s->wait = MAX(s->wait - 1, 1); break;
        case 10: case 11: case 12: case 13: user_action(w, was - 10); break;
        }
        return;
    }
    int t = ui_tab_hit(x, y, 6, 6, tabs(s), ntabs(s));
    if (t >= 0) {
        s->tab = t;
        wm_invalidate();
        return;
    }
    int b = button_at(w, x, y);
    if (b >= 0) {
        s->pressed = b;
        wm_invalidate();
        return;
    }
    int top = 0;
    if (s->kind == P_DISPLAY && s->tab == 0) {
        scrolled_list_hit(x, y, PX + 10, PY + 198, pw / 2 - 26, pattern_count, &top, &s->pattern);
        top = 0;
        scrolled_list_hit(x, y, PX + pw / 2 + 16, PY + 198, pw / 2 - 26, wallpaper_count, &top, &s->wallpaper);
    } else if (s->kind == P_DISPLAY && s->tab == 1) {
        scrolled_list_hit(x, y, PX + 10, PY + 198, 180, saver_count, &top, &s->saver);
    } else if (s->kind == P_DISPLAY && s->tab == 3) {
        scrolled_list_hit(x, y, PX, PY + 178, pw / 2, gfx_mode_count, &s->res_top, &s->res);
    } else if (s->kind == P_DISPLAY && s->tab == 2) {
        top = MAX(s->scheme - LIST_ROWS + 1, 0);
        scrolled_list_hit(x, y, PX, PY + 228, pw, theme_count, &top, &s->scheme);
    } else if (s->kind == P_MOUSE) {
        if (ui_hit(x, y, PX + 14, PY + 24, 120, 20)) s->swap = false;
        if (ui_hit(x, y, PX + 14, PY + 48, 120, 20)) s->swap = true;
        if (ui_hit(x, y, PX + 44, PY + 146, 170, 32)) {
            s->sliding = true;
            s->dbl_ms = 900 - ui_slider_value(x, PX + 54, 150, 0, 700);
        }
        if (ev == EV_DBLCLICK && ui_hit(x, y, PX + 100, PY + 194, pw - 116, 70))
            s->tested = !s->tested;
    } else if (s->kind == P_DATETIME && s->tab == 1) {
        scrolled_list_hit(x, y, PX, PY + 22, pw, NZONES, &s->zone_top, &s->zone);
    } else if (s->kind == P_TASKBAR) {
        if (ui_hit(x, y, PX, PY + 88, 140, 20))
            s->clock = !s->clock;
    } else if (s->kind == P_USERS) {
        int i = (y - PY - 24) / 52;
        if (y >= PY + 24 && i < users_count() && y < PY + 218)
            s->user = i;
    }
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    sheet_t *s = w->data;
    if (k == KEY_ENTER) {
        apply(s);
        wm_close(w);
    } else if (k == KEY_ESC) {
        wm_close(w);
    } else if (k == KEY_TAB && (mods & MOD_CTRL)) {
        s->tab = (s->tab + 1) % ntabs(s);
        wm_invalidate();
    }
}

static void tick(window_t *w)
{
    sheet_t *s = w->data;
    if (s->kind != P_DATETIME || s->tab != 0)
        return;
    uint32_t sec = timer_ms() / 1000;
    if (sec != s->last_sec) {
        s->last_sec = sec;
        wm_invalidate();
    }
}

static void destroy(window_t *w) { kfree(w->data); }

static window_t *sheet(int kind, const char *title, int icon)
{
    for (int i = 0; i < wm_count(); i++) {          /* one window per page */
        window_t *o = wm_get(i);
        if (o->on_paint == paint && ((sheet_t *)o->data)->kind == kind) {
            wm_switch_to(o);
            return o;
        }
    }
    window_t *w = wm_create(title, icon);
    if (!w)
        return NULL;
    sheet_t *s = kzalloc(sizeof *s);
    w->data = s;
    s->kind = kind;
    s->pressed = -1;
    s->wallpaper = wallpaper_index();
    s->pattern = pattern_index();
    s->scheme = theme_index();
    s->res = 0;
    for (int i = 0; i < gfx_mode_count; i++)
        if (gfx_modes[i][0] == scr_w && gfx_modes[i][1] == scr_h)
            s->res = i;
    s->res_top = MAX(s->res - LIST_ROWS + 1, 0);
    s->saver = saver_index;
    s->wait = saver_minutes;
    s->dbl_ms = dblclick_ms;
    s->swap = mouse_swap_buttons;
    s->zone = zone_index(tz_minutes);
    s->zone_top = CLAMP(s->zone - 2, 0, NZONES - LIST_ROWS);
    s->clock = taskbar_clock;
    w->bg = COL_FACE;
    w->resizable = false;
    w->no_maximize = true;
    w->no_minimize = true;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    int h = kind == P_DISPLAY ? SHEET_H : kind == P_TASKBAR ? 260 : kind == P_MOUSE ? 370 : kind == P_USERS ? 360 : 340;
    s->user = MAX(users_current(), 0);
    wm_set_client_size(w, SHEET_W, h);
    wm_center(w);
    return w;
}

window_t *control_launch(const char *arg)
{
    if (!arg || !*arg)
        return explorer_launch("Control Panel");
    if (!strcasecmp(arg, "Display"))
        return sheet(P_DISPLAY, "Display Properties", ICON_DESKTOP);
    if (!strcasecmp(arg, "Mouse"))
        return sheet(P_MOUSE, "Mouse Properties", ICON_MOUSE);
    if (!strcasecmp(arg, "Date/Time"))
        return sheet(P_DATETIME, "Date/Time Properties", ICON_DATETIME);
    if (!strcasecmp(arg, "Taskbar"))
        return sheet(P_TASKBAR, "Taskbar Properties", ICON_TASKBAR);
    if (!strcasecmp(arg, "User Accounts"))
        return sheet(P_USERS, "User Accounts", ICON_USERS);
    return explorer_launch("Control Panel");
}

int zone_find(int minutes) { return zone_index(minutes); }
