/* RibOS - user accounts and the Welcome (log-on) screen.
 *
 * Accounts live in "$System/Users.ini", one per line: name|password
 * hash|picture. With no accounts (RibOS started from the CD and not
 * installed) there is just "Guest", with no password. The password hash is
 * not cryptography; it only keeps the password from being stored as text. */
#include "wm_internal.h"
#include "apps.h"
#include "fs.h"
#include "proc.h"

#define USERS_FILE "$System/Users.ini"
#define MAX_USERS  8

static user_t users[MAX_USERS];
static int nusers;
static int current = -1;
static bool active;
static int sel = -1;
static char password[32];
static bool wrong;
static uint32_t welcome_until;          /* showing "welcome" after logging on */
static int arrow_down;

uint32_t password_hash(const char *pw)
{
    if (!pw || !*pw)
        return 0;
    uint32_t h = 0x811C9DC5u;
    for (const char *s = "RibOS:"; *s; s++)
        h = (h ^ (uint8_t)*s) * 16777619u;
    for (; *pw; pw++)
        h = (h ^ (uint8_t)*pw) * 16777619u;
    return h ? h : 1;
}

/* ---- the accounts ---------------------------------------------------------------- */

void users_load(void)
{
    nusers = 0;
    file_t *f = fs_find(USERS_FILE);
    if (f && f->data) {
        const char *p = (const char *)f->data, *end = p + f->size;
        while (p < end && nusers < MAX_USERS) {
            const char *nl = memchr(p, '\n', end - p);
            if (!nl)
                nl = end;
            char line[96];
            int n = MIN((int)(nl - p), (int)sizeof line - 1);
            memcpy(line, p, n);
            line[n] = 0;
            p = nl + 1;
            char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : NULL;
            if (!a || !b || a == line)
                continue;
            *a = 0;
            user_t *u = &users[nusers++];
            strlcpy(u->name, line, sizeof u->name);
            u->hash = (uint32_t)strtol(a + 1, NULL, 16);
            u->picture = atoi(b + 1);
        }
    }
    if (!nusers) {
        strlcpy(users[0].name, "Guest", sizeof users[0].name);
        users[0].hash = 0;
        users[0].picture = 0;
        nusers = 1;
    }
}

bool users_installed(void) { return fs_find(USERS_FILE) != NULL; }

void users_save(void)
{
    char buf[MAX_USERS * 64];
    int n = 0;
    for (int i = 0; i < nusers; i++)
        n += ksnprintf(buf + n, sizeof buf - n, "%s|%x|%d\n", users[i].name, (unsigned)users[i].hash, users[i].picture);
    fs_write(USERS_FILE, buf, n);
}

int users_count(void) { return nusers; }
user_t *users_get(int i) { return i >= 0 && i < nusers ? &users[i] : NULL; }
int users_current(void) { return current; }

bool users_add(const char *name, const char *pw, int picture)
{
    if (!name[0] || strchr(name, '|') || strlen(name) >= sizeof users[0].name)
        return false;
    if (nusers == 1 && !users_installed() && !strcmp(users[0].name, "Guest"))
        nusers = 0;                         /* the stand-in goes */
    if (nusers >= MAX_USERS)
        return false;
    for (int i = 0; i < nusers; i++)
        if (!strcasecmp(users[i].name, name))
            return false;
    user_t *u = &users[nusers++];
    strlcpy(u->name, name, sizeof u->name);
    u->hash = password_hash(pw);
    u->picture = picture;
    users_save();
    return true;
}

bool users_remove(int i)
{
    if (i < 0 || i >= nusers || nusers == 1 || i == current)
        return false;
    memmove(&users[i], &users[i + 1], (nusers - i - 1) * sizeof(user_t));
    nusers--;
    if (current > i)
        current--;
    users_save();
    return true;
}

const char *current_user_name(void) { return current >= 0 ? users[current].name : "Guest"; }
int current_user_picture(void) { return current >= 0 ? users[current].picture : 0; }

/* ---- the Welcome screen -------------------------------------------------------------- */

bool logon_active(void) { return active || welcome_until; }

void logon_start(void)
{
    users_load();
    active = true;
    current = -1;
    sel = nusers == 1 ? 0 : -1;
    password[0] = 0;
    wrong = false;
    menu_close();
    tooltip_hide();
    wm_invalidate();
}

void logon_auto(void)
{
    users_load();
    current = 0;
    active = false;
    wm_invalidate();
}

static void log_on(int i)
{
    current = i;
    active = false;
    password[0] = 0;
    welcome_until = timer_ms() + 1200;
    wm_invalidate();
}

static int band_h(void) { return scr_h / 8; }

static void tile_rect(int i, int *x, int *y, int *w, int *h)
{
    int tiles_h = nusers * 96;
    *x = scr_w / 2 + 30;
    *y = (scr_h - tiles_h) / 2 + i * 96;
    *w = scr_w / 2 - 60;
    *h = 88;
}

static void arrow_rect(int *x, int *y)
{
    int tx, ty, tw, th;
    tile_rect(sel, &tx, &ty, &tw, &th);
    *x = tx + 72 + 170;
    *y = ty + 56;
}

static void draw_turn_off_button(int x, int y)
{
    icon_draw(ICON_POWER, x, y);
    gfx_text_font(&font_large, x + 40, y + 4, "Turn off RibOS", COL_WHITE);
}

void logon_draw(void)
{
    gfx_reset_view();
    int bh = band_h();
    if (theme.aero) {                       /* the wallpaper's blue light, without the logo */
        static uint32_t *bg;
        static int bg_w, bg_h;
        if (!bg || bg_w != scr_w || bg_h != scr_h) {
            kfree(bg);
            bg = kmalloc(scr_w * scr_h * 4);
            bg_w = scr_w;
            bg_h = scr_h;
            if (bg)
                paint_seven_ex(bg, scr_w, scr_h, false);
        }
        if (bg)
            gfx_blit(0, 0, scr_w, scr_h, bg, scr_w);
        else
            gfx_fill(0, 0, scr_w, scr_h, 0x103A6E);
        gfx_fill_alpha(0, 0, scr_w, scr_h, 0x062040, 70);
        if (welcome_until) {
            int w = gfx_font_width(&font_huge, "Welcome");
            gfx_text_font(&font_huge, (scr_w - w) / 2 + 2, scr_h / 2 - 18, "Welcome", 0x06203A);
            gfx_text_font(&font_huge, (scr_w - w) / 2, scr_h / 2 - 20, "Welcome", COL_WHITE);
            return;
        }
    } else if (welcome_until) {
        gfx_gradient(0, 0, scr_w, scr_h, 0x5A7EDC, 0x4B6CD3);
        gfx_fill(0, 0, scr_w, bh, 0x00309C);
        gfx_fill(0, scr_h - bh, scr_w, bh, 0x00309C);
        int w = gfx_font_width(&font_huge, "welcome");
        gfx_text_font(&font_huge, (scr_w - w) / 2 + 2, scr_h / 2 - 18, "welcome", 0x23408E);
        gfx_text_font(&font_huge, (scr_w - w) / 2, scr_h / 2 - 20, "welcome", COL_WHITE);
        return;
    }
    if (!theme.aero) {
    gfx_fill(0, 0, scr_w, bh, 0x00309C);
    gfx_gradient(0, bh, scr_w, scr_h - 2 * bh, 0x5A7EDC, 0x5072D8);
    for (int x = 0; x < scr_w; x++) {                   /* soft lines between the bands */
        int t = 256 - ABS_DIFF(x * 2, scr_w) * 256 / scr_w;
        gfx_pixel(x, bh, color_mix(0x00309C, COL_WHITE, t * 3 / 4));
        gfx_pixel(x, scr_h - bh, color_mix(0x003399, 0xF29C38, t));
    }
    gfx_gradient(0, scr_h - bh + 1, scr_w, bh - 1, 0x2850C8, 0x002A90);
    for (int y = bh + 20; y < scr_h - bh - 20; y++) {   /* the divider */
        int t = 256 - ABS_DIFF((y - bh) * 2, scr_h - 2 * bh) * 256 / (scr_h - 2 * bh);
        gfx_pixel(scr_w / 2, y, color_mix(0x5A7EDC, COL_WHITE, t * 3 / 4));
    }
    }
    /* the left half: the name and an invitation */
    int ly = scr_h / 2 - 50, right = scr_w / 2 - 30;
    int wr = gfx_font_width(&font_huge, "RibOS");
    logo_draw(right - wr - 70, ly - 6, 56);
    gfx_text_font(&font_huge, right - wr - 4, ly + 4, "RibOS", COL_WHITE);
    gfx_text_font(&font_large_bold, right - 2, ly - 2, theme.aero ? "7" : "xp", 0xF7A13A);
    const char *hint = "To begin, click your user name";
    gfx_text_font(&font_large, right - gfx_font_width(&font_large, hint), ly + 64, hint, COL_WHITE);
    /* the users */
    for (int i = 0; i < nusers; i++) {
        int x, y, w, h;
        tile_rect(i, &x, &y, &w, &h);
        bool on = i == sel;
        if (on && theme.aero) {
            gfx_glass_round(x - 6, y - 4, w, h + 8, 0x6AA8E8, 110, 5, 5);
            gfx_round_outline_alpha(x - 6, y - 4, w, h + 8, 5, COL_WHITE, 140);
        } else if (on) {
            gfx_gradient(x - 6, y - 4, w, h + 8, 0x1E50C8, 0x5A7EDC);
            ui_round_outline(x - 6, y - 4, w, h + 8, 0x7A9AE8);
        }
        gfx_fill(x, y + 4, 56, 56, COL_WHITE);
        ui_round_outline(x - 1, y + 3, 58, 58, on ? 0xF7C873 : 0xA9C0F5);
        user_picture(x + 4, y + 8, 48, users[i].picture);
        gfx_text_font(&font_large, x + 72, y + 8, users[i].name, COL_WHITE);
        if (on && users[i].hash) {
            gfx_text(x + 72, y + 32, "Type your password", 0xDDE6FA, COL_NONE);
            int fx = x + 72, fy = y + 66;
            gfx_fill(fx, fy - 10, 164, 24, COL_WHITE);
            ui_round_outline(fx - 1, fy - 11, 166, 26, 0x2B4EA8);
            for (int k = 0; password[k] && k < 20; k++)
                gfx_fill_circle(fx + 10 + k * 9, fy + 2, 3, COL_BLACK);
            int ax, ay;
            arrow_rect(&ax, &ay);
            gfx_gradient(ax, ay - 1, 24, 24, arrow_down ? 0x2A8A2A : 0x5EC85E, arrow_down ? 0x5EC85E : 0x2A8A2A);
            ui_round_outline(ax, ay - 1, 24, 24, COL_WHITE);
            for (int k = 0; k < 6; k++)
                gfx_vline(ax + 10 + k, ay + 5 + k, 12 - 2 * k, COL_WHITE);
            gfx_fill(ax + 5, ay + 9, 6, 4, COL_WHITE);
            if (wrong) {
                gfx_text(x + 72, y + 92, "Did you forget your password? Please type", 0xFFF2A0, COL_NONE);
                gfx_text(x + 72, y + 108, "it again, minding capital letters.", 0xFFF2A0, COL_NONE);
            }
        }
    }
    draw_turn_off_button(24, scr_h - bh + (bh - 32) / 2);
    const char *note = users_installed() ? "After you log on, you can add or change accounts in Control Panel."
                                         : "RibOS is running from the CD. Click Guest to start.";
    gfx_text(scr_w - 24 - gfx_text_width(note), scr_h - bh + (bh - FONT_H) / 2, note, COL_WHITE, COL_NONE);
}

static void submit(void)
{
    if (sel < 0)
        return;
    if (password_hash(password) == users[sel].hash) {
        log_on(sel);
    } else {
        wrong = true;
        password[0] = 0;
    }
    wm_invalidate();
}

void logon_press(void)
{
    if (welcome_until)
        return;
    int bh = band_h();
    if (ui_hit(ptr_x, ptr_y, 24, scr_h - bh + (bh - 32) / 2, 220, 32)) {
        wm_shutdown_dialog();
        return;
    }
    if (sel >= 0 && users[sel].hash) {
        int ax, ay;
        arrow_rect(&ax, &ay);
        if (ui_hit(ptr_x, ptr_y, ax, ay - 1, 24, 24)) {
            submit();
            return;
        }
    }
    for (int i = 0; i < nusers; i++) {
        int x, y, w, h;
        tile_rect(i, &x, &y, &w, &h);
        if (ui_hit(ptr_x, ptr_y, x - 6, y - 4, w, h + 8)) {
            if (sel != i) {
                password[0] = 0;
                wrong = false;
            }
            sel = i;
            if (!users[i].hash)
                log_on(i);
            wm_invalidate();
            return;
        }
    }
}

void logon_key(int key, int mods)
{
    (void)mods;
    if (welcome_until)
        return;
    int len = strlen(password);
    if (key == KEY_UP || key == KEY_DOWN) {
        sel = CLAMP(sel + (key == KEY_UP ? -1 : 1), 0, nusers - 1);
        password[0] = 0;
        wrong = false;
    } else if (key == KEY_ENTER) {
        if (sel >= 0 && !users[sel].hash)
            log_on(sel);
        else
            submit();
    } else if (key == KEY_ESC) {
        password[0] = 0;
        sel = nusers == 1 ? 0 : -1;
    } else if (key == KEY_BACKSPACE) {
        if (len)
            password[len - 1] = 0;
    } else if (key >= 32 && key < 127 && len < (int)sizeof password - 1 && sel >= 0) {
        password[len] = key;
        password[len + 1] = 0;
    }
    wm_invalidate();
}

static void tour(void) { app_run("HELP.EXE", "Welcome to RibOS 7"); }

void logon_tick(void)
{
    if (welcome_until && (int32_t)(timer_ms() - welcome_until) >= 0) {
        welcome_until = 0;
        wm_invalidate();
        wm_balloon("Welcome to RibOS 7", "Click here to find out what is new, or click Start to begin.", tour);
    }
}

/* Log Off: every window and program closes, and the Welcome screen returns */
void wm_log_off(void)
{
    while (proc_count())
        proc_kill(proc_get(0));
    for (int i = wm_count() - 1; i >= 0; i--)
        wm_destroy(wm_get(i));
    settings_save();
    logon_start();
}
