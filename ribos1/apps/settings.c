/* RibOS - Settings, in the RibOS 10 style: a list of categories down the left
 * (System, Personalization, Accounts, Time & language, Network & Internet,
 * Apps, About) and the chosen one's page on the right. Changes take effect
 * at once and are saved in RIBOS.INI, like Control Panel's. */
#include "apps.h"
#include "fs.h"
#include "net.h"
#include "ntos.h"
#include "proc.h"

enum { PG_SYSTEM, PG_PERSONAL, PG_ACCOUNTS, PG_TIME, PG_NETWORK, PG_APPS, PG_ABOUT, PG_COUNT };
static const struct { const char *name; int icon; } pages[PG_COUNT] = {
    { "System", ICON_COMPUTER }, { "Personalization", ICON_DESKTOP }, { "Accounts", ICON_USERS },
    { "Time & language", ICON_DATETIME }, { "Network & Internet", ICON_NETHOOD }, { "Apps", ICON_PROGRAMS },
    { "About", ICON_INFO },
};

#define NAV_W 210
#define ROW 30
#define LIST_ROWS 9

typedef struct {
    int page;
    int list_top;                   /* the page's list, scrolled */
    int pressed;                    /* a button held down: its number, or 0 */
} st_t;

/* ---- drawing helpers ------------------------------------------------------------------- */

static int px0(window_t *w) { return NAV_W + 28; }
static int pw(window_t *w) { return w->cw - NAV_W - 56; }

static void heading(window_t *w, const char *title)
{
    gfx_text_font(&font_large, px0(w), 20, title, COL_BLACK);
}

static void subheading(window_t *w, int y, const char *s) { gfx_text_bold(px0(w), y, s, COL_BLACK); }

static void flat_button(int x, int y, int bw, const char *label, bool down)
{
    gfx_fill(x, y, bw, 30, down ? 0xB0B0B0 : 0xCCCCCC);
    gfx_text_center(x, y + (30 - FONT_H) / 2, bw, label, COL_BLACK, COL_NONE);
}

/* a list of rows with one chosen, scrolled by list_top */
static void rows(window_t *w, int y, const char *const *items, int n, int sel, int visible)
{
    st_t *s = w->data;
    int x = px0(w), lw = MIN(pw(w), 420);
    gfx_rect(x, y, lw, visible * ROW + 2, 0xCCCCCC);
    for (int i = 0; i < visible && s->list_top + i < n; i++) {
        int k = s->list_top + i, ry = y + 1 + i * ROW;
        if (k == sel)
            gfx_fill(x + 1, ry, lw - 2, ROW, 0xCCE4F7);
        gfx_set_view(w->cx + x + 10, w->cy + ry, lw - 30, ROW);
        gfx_text_ellipsis(0, (ROW - FONT_H) / 2, lw - 30, items[k], false, COL_BLACK);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
        if (k == sel)
            gfx_fill(x + 1, ry + 4, 3, ROW - 8, theme.highlight);
    }
    if (n > visible)
        ui_scrollbar(x + lw - SCROLLBAR_W - 1, y + 1, visible * ROW, n, visible, s->list_top);
}

static int row_hit(window_t *w, int mx, int my, int y, int n, int visible)
{
    st_t *s = w->data;
    int x = px0(w), lw = MIN(pw(w), 420);
    if (n > visible) {
        int pos = ui_scrollbar_click(mx, my, x + lw - SCROLLBAR_W - 1, y + 1, visible * ROW, n, visible, s->list_top);
        if (pos >= 0) {
            s->list_top = pos;
            return -2;
        }
    }
    if (mx < x || mx >= x + lw || my < y + 1 || my >= y + 1 + visible * ROW)
        return -1;
    int k = s->list_top + (my - y - 1) / ROW;
    return k < n ? k : -1;
}

static void label_value(window_t *w, int y, const char *label, const char *value)
{
    gfx_text(px0(w), y, label, 0x606060, COL_NONE);
    gfx_text(px0(w) + 170, y, value, COL_BLACK, COL_NONE);
}

/* ---- the pages ----------------------------------------------------------------------------- */

static char mode_names[16][40];
static const char *mode_list[16];

static void page_system(window_t *w)
{
    st_t *s = w->data;
    heading(w, "Display");
    subheading(w, 64, "Display resolution");
    int cur = -1;
    for (int i = 0; i < gfx_mode_count && i < 16; i++) {
        ksnprintf(mode_names[i], sizeof mode_names[i], "%d x %d%s", gfx_modes[i][0], gfx_modes[i][1],
                  gfx_modes[i][0] == 1024 && gfx_modes[i][1] == 768 ? " (recommended)" : "");
        mode_list[i] = mode_names[i];
        if (gfx_modes[i][0] == scr_w && gfx_modes[i][1] == scr_h)
            cur = i;
    }
    rows(w, 86, mode_list, gfx_mode_count, cur, 8);
    char buf[96];
    ksnprintf(buf, sizeof buf, "Display adapter: %s", gfx_driver_name());
    gfx_text(px0(w), 86 + 8 * ROW + 10, buf, 0x606060, COL_NONE);
    subheading(w, 86 + 8 * ROW + 40, "Storage");
    char used[24], total[24];
    format_size(fs_bytes_used(), used, sizeof used);
    format_size(fs_bytes_total(), total, sizeof total);
    int by = 86 + 8 * ROW + 64, bw = MIN(pw(w), 420);
    uint64_t t = fs_bytes_total();
    int fillw = t ? (int)(fs_bytes_used() * (uint64_t)bw / t) : 0;
    gfx_fill(px0(w), by, bw, 10, 0xE6E6E6);
    gfx_fill(px0(w), by, MAX(fillw, 2), 10, theme.highlight);
    ksnprintf(buf, sizeof buf, "Local Disk (C:)  %s used of %s - %s", used, total, fs_disk_status());
    gfx_text(px0(w), by + 16, buf, 0x606060, COL_NONE);
    (void)s;
}

static void page_personal(window_t *w)
{
    heading(w, "Personalization");
    subheading(w, 64, "Colors");
    static const char *names[64];
    int n = MIN(theme_count, 64);
    for (int i = 0; i < n; i++)
        names[i] = theme_name(i);
    rows(w, 86, names, n, theme_index(), 7);
    subheading(w, 86 + 7 * ROW + 20, "Background");
    int x = px0(w), y = 86 + 7 * ROW + 44;
    for (int i = 0; i < wallpaper_count; i++) {
        int bx = x + (i % 4) * 104, byy = y + (i / 4) * 34;
        bool on = i == wallpaper_index();
        gfx_fill(bx, byy, 98, 28, on ? theme.highlight : 0xE6E6E6);
        gfx_text_center(bx, byy + (28 - FONT_H) / 2, 98, wallpaper_names[i], on ? COL_WHITE : COL_BLACK, COL_NONE);
    }
}

static void page_accounts(window_t *w)
{
    st_t *s = w->data;
    heading(w, "Accounts");
    subheading(w, 64, "Your info");
    user_picture(px0(w), 90, 64, current_user_picture());
    gfx_text_font(&font_large_bold, px0(w) + 80, 100, current_user_name(), COL_BLACK);
    gfx_text(px0(w) + 80, 128, users_installed() ? "Local account" : "Running from the CD", 0x606060, COL_NONE);
    subheading(w, 180, "Other users on this PC");
    int y = 206;
    for (int i = 0; i < users_count() && i < 6; i++) {
        user_t *u = users_get(i);
        gfx_fill(px0(w), y, 36, 36, 0xE8E8E8);
        user_picture(px0(w) + 4, y + 4, 28, u->picture);
        gfx_text(px0(w) + 46, y + 4, u->name, COL_BLACK, COL_NONE);
        gfx_text(px0(w) + 46, y + 20, u->hash ? "Password protected" : "No password", 0x808080, COL_NONE);
        y += 44;
    }
    flat_button(px0(w), y + 10, 200, "Add someone to this PC", s->pressed == 1);
}

static void page_time(window_t *w)
{
    st_t *s = w->data;
    heading(w, "Date & time");
    rtc_time_t t;
    local_time(&t);
    char buf[64];
    int h = t.hour % 12;
    ksnprintf(buf, sizeof buf, "%d:%02d %s", h ? h : 12, t.min, t.hour < 12 ? "AM" : "PM");
    gfx_text_font(&font_huge, px0(w), 60, buf, COL_BLACK);
    ksnprintf(buf, sizeof buf, "%s, %s %d, %d", rtc_day_names[t.weekday], rtc_month_names[t.month - 1], t.day, t.year);
    gfx_text(px0(w), 100, buf, 0x606060, COL_NONE);
    subheading(w, 130, "Time zone");
    static const char *names[64];
    int n = MIN(zone_count(), 64);
    for (int i = 0; i < n; i++)
        names[i] = zone_name(i);
    rows(w, 152, names, n, zone_find(tz_minutes), LIST_ROWS);
    ui_checkbox(px0(w), 152 + LIST_ROWS * ROW + 16, "Show the clock on the taskbar", taskbar_clock);
    (void)s;
}

static void page_network(window_t *w)
{
    st_t *s = w->data;
    heading(w, "Status");
    char buf[64];
    if (!net_if) {
        gfx_text(px0(w), 70, "No network adapter was found.", COL_BLACK, COL_NONE);
        return;
    }
    bool up = net_if->ip != 0;
    icon_draw(ICON_NETHOOD, px0(w), 64);
    gfx_text_font(&font_large_bold, px0(w) + 44, 66, up ? "You're connected" : "Not connected", COL_BLACK);
    int y = 120;
    label_value(w, y, "Adapter", net_if->name);
    mac_to_str(net_if->mac, buf);
    label_value(w, y += 24, "Physical address", buf);
    ip_to_str(net_if->ip, buf);
    label_value(w, y += 24, "IPv4 address", up ? buf : "-");
    ip_to_str(net_if->gateway, buf);
    label_value(w, y += 24, "Default gateway", up ? buf : "-");
    ip_to_str(net_if->dns, buf);
    label_value(w, y += 24, "DNS server", up ? buf : "-");
    ksnprintf(buf, sizeof buf, "%u sent, %u received", (unsigned)net_if->tx_packets, (unsigned)net_if->rx_packets);
    label_value(w, y += 24, "Packets", buf);
    label_value(w, y += 24, "Security", "TLS 1.3 for https (certificates not checked)");
    flat_button(px0(w), y + 40, 180, "Open Network", s->pressed == 1);
}

static const char *app_rows[64];
static char app_text[64][96];

static void page_apps(window_t *w)
{
    heading(w, "Apps & features");
    gfx_text(px0(w), 60, "Double-click an app to open it.", 0x606060, COL_NONE);
    for (int i = 0; i < app_count && i < 64; i++) {
        ksnprintf(app_text[i], sizeof app_text[i], "%s - %s", app_table[i].name, app_table[i].description);
        app_rows[i] = app_text[i];
    }
    rows(w, 84, app_rows, MIN(app_count, 64), -1, 12);
}

static void page_about(window_t *w)
{
    st_t *s = w->data;
    heading(w, "About");
    subheading(w, 64, "Device specifications");
    char name[64] = "RIBOS-PC", cpu[64], buf[96];
    file_t *f = fs_find("$System/Computer name.txt");
    if (f && f->data)
        strlcpy(name, (const char *)f->data, MIN(sizeof name, f->size + 1));
    arch_cpu_describe(cpu, sizeof cpu);
    int y = 92;
    label_value(w, y, "Device name", name);
    label_value(w, y += 24, "Processor", cpu);
    ksnprintf(buf, sizeof buf, "%d", cpu_count());
    label_value(w, y += 24, "Processors", buf);
    ksnprintf(buf, sizeof buf, "%u MB", (unsigned)(boot_info.mem_kb / 1024));
    label_value(w, y += 24, "Installed RAM", buf);
    ksnprintf(buf, sizeof buf, "%s, %s-based PC", arch_name(), !strcmp(arch_name(), "arm64") ? "ARM64" : "x86");
    label_value(w, y += 24, "System type", buf);
    ksnprintf(buf, sizeof buf, "%d by %d, %s", scr_w, scr_h, gfx_driver_name());
    label_value(w, y += 24, "Display", buf);
    subheading(w, y += 44, "RibOS specifications");
    label_value(w, y += 28, "Edition", "RibOS 10");
    label_value(w, y += 24, "Version", "10.0 (OS build 19045)");
    ksnprintf(buf, sizeof buf, "%d running (.sys, from System32\\drivers)", ntos_running_count());
    label_value(w, y += 24, "Drivers", buf);
    label_value(w, y += 24, "Programs", "RibOS apps, Windows ARM64 and x64 .exe files");
    flat_button(px0(w), y + 40, 160, "Rename this PC", s->pressed == 1);
}

static void paint(window_t *w)
{
    st_t *s = w->data;
    gfx_fill(0, 0, NAV_W, w->ch, 0xF2F2F2);
    gfx_fill(NAV_W, 0, w->cw - NAV_W, w->ch, COL_WHITE);
    gfx_text_font(&font_large, 18, 16, "Settings", COL_BLACK);
    for (int i = 0; i < PG_COUNT; i++) {
        int y = 64 + i * 40;
        if (i == s->page) {
            gfx_fill(0, y, NAV_W, 40, 0xE0E0E0);
            gfx_fill(0, y + 8, 4, 24, theme.highlight);
        }
        icon_draw_small(pages[i].icon, 18, y + 12);
        gfx_text(46, y + (40 - FONT_H) / 2, pages[i].name, COL_BLACK, COL_NONE);
    }
    switch (s->page) {
    case PG_SYSTEM:   page_system(w); break;
    case PG_PERSONAL: page_personal(w); break;
    case PG_ACCOUNTS: page_accounts(w); break;
    case PG_TIME:     page_time(w); break;
    case PG_NETWORK:  page_network(w); break;
    case PG_APPS:     page_apps(w); break;
    case PG_ABOUT:    page_about(w); break;
    }
}

/* ---- doing things ---------------------------------------------------------------------- */

static char new_user[32];

static void got_password(void *ctx, bool ok, const char *pw)
{
    if (!ok)
        return;
    if (!users_add(new_user, pw, (int)(rand32() % USER_PICTURES)))
        wm_message_icon("Accounts", "That name is already used, or isn't allowed.", ICON_WARNING);
    wm_invalidate();
}

static void got_user(void *ctx, bool ok, const char *name)
{
    if (!ok || !name[0])
        return;
    strlcpy(new_user, name, sizeof new_user);
    wm_prompt_secret("Add a user", "A password (or leave it empty):", got_password, NULL);
}

static void got_pc_name(void *ctx, bool ok, const char *name)
{
    if (ok && name[0]) {
        fs_write("$System/Computer name.txt", name, strlen(name));
        wm_message_icon("Rename this PC", "The new name is used from the next start.", ICON_INFO);
    }
    wm_invalidate();
}

/* where a page's list starts, and how many rows it shows */
static bool page_list(window_t *w, int page, int *y, int *n, int *visible)
{
    switch (page) {
    case PG_SYSTEM:   *y = 86;  *n = gfx_mode_count; *visible = 8; return true;
    case PG_PERSONAL: *y = 86;  *n = MIN(theme_count, 64); *visible = 7; return true;
    case PG_TIME:     *y = 152; *n = MIN(zone_count(), 64); *visible = LIST_ROWS; return true;
    case PG_APPS:     *y = 84;  *n = MIN(app_count, 64); *visible = 12; return true;
    }
    return false;
}

static int button_y(window_t *w)
{
    st_t *s = w->data;
    switch (s->page) {
    case PG_ACCOUNTS: return 206 + MIN(users_count(), 6) * 44 + 10;
    case PG_NETWORK:  return 120 + 6 * 24 + 40;
    case PG_ABOUT:    return 92 + 4 * 24 + 44 + 28 + 3 * 24 + 40;
    }
    return -1000;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    st_t *s = w->data;
    if (ev == EV_UP) {
        int was = s->pressed;
        s->pressed = 0;
        if (was == 1 && ui_hit(x, y, px0(w), button_y(w), 200, 30)) {
            if (s->page == PG_ACCOUNTS) wm_prompt("Add a user", "The new user's name:", "", got_user, NULL);
            if (s->page == PG_NETWORK)  app_run("NETWORK.EXE", NULL);
            if (s->page == PG_ABOUT)    wm_prompt("Rename this PC", "A name for this PC:", "", got_pc_name, NULL);
        }
        wm_invalidate();
        return;
    }
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (x < NAV_W) {
        int i = (y - 64) / 40;
        if (y >= 64 && i < PG_COUNT && i != s->page) {
            s->page = i;
            s->list_top = 0;
        }
        wm_invalidate();
        return;
    }
    int ly, n, visible;
    if (page_list(w, s->page, &ly, &n, &visible)) {
        int k = row_hit(w, x, y, ly, n, visible);
        if (k >= 0) {
            switch (s->page) {
            case PG_SYSTEM:
                gfx_cursor_set_busy(true);
                if (!wm_set_screen(gfx_modes[k][0], gfx_modes[k][1]))
                    wm_message_icon("Display", "This display can't change its size: it is the one the computer's "
                                    "firmware set up. In UTM, set the VM's display to virtio-gpu-pci.", ICON_INFO);
                else
                    settings_save();
                gfx_cursor_set_busy(false);
                break;
            case PG_PERSONAL:
                theme_apply(k);
                settings_save();
                break;
            case PG_TIME:
                tz_minutes = zone_minutes(k);
                settings_save();
                break;
            case PG_APPS:
                if (ev == EV_DBLCLICK)
                    app_run(app_table[k].file, NULL);
                break;
            }
        }
    }
    if (s->page == PG_PERSONAL) {                   /* the wallpaper buttons */
        int bx0 = px0(w), by0 = 86 + 7 * ROW + 44;
        for (int i = 0; i < wallpaper_count; i++)
            if (ui_hit(x, y, bx0 + (i % 4) * 104, by0 + (i / 4) * 34, 98, 28)) {
                gfx_cursor_set_busy(true);
                wallpaper_apply(i);
                gfx_cursor_set_busy(false);
                settings_save();
            }
    }
    if (s->page == PG_TIME && ui_hit(x, y, px0(w), 152 + LIST_ROWS * ROW + 16, 260, 18)) {
        taskbar_clock = !taskbar_clock;
        settings_save();
    }
    if (ui_hit(x, y, px0(w), button_y(w), 200, 30))
        s->pressed = 1;
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    st_t *s = w->data;
    if (k == KEY_UP && s->page > 0) s->page--, s->list_top = 0;
    if (k == KEY_DOWN && s->page < PG_COUNT - 1) s->page++, s->list_top = 0;
    wm_invalidate();
}

static void tick(window_t *w)
{
    st_t *s = w->data;
    static int last_min = -1;
    rtc_time_t t;
    local_time(&t);
    if (s->page == PG_TIME && t.min != last_min) {
        last_min = t.min;
        wm_invalidate();
    }
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *settings_launch(const char *arg)
{
    window_t *w = wm_create("Settings", ICON_SETTINGS);
    if (!w)
        return NULL;
    st_t *s = kzalloc(sizeof *s);
    if (!s) {
        wm_close(w);
        return NULL;
    }
    w->data = s;
    for (int i = 0; arg && i < PG_COUNT; i++)
        if (!strcasecmp(arg, pages[i].name))
            s->page = i;
    w->bg = COL_WHITE;
    w->min_w = 640;
    w->min_h = 440;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    wm_set_client_size(w, MIN(780, scr_w - 40), MIN(560, wm_work_h() - 60));
    wm_center(w);
    return w;
}
