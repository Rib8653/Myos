/* RibOS - Setup, in two parts.
 *
 * From the CD: the RibOS Setup window asks for a language, offers "Install
 * now" (or trying RibOS from the CD), shows the license, asks which kind of
 * installation and which drive, then partitions the drive and copies RibOS
 * onto it (kernel/install.c) while a list shows how far it has got.
 *
 * After the restart, from the hard disk: the first-run screens (OOBE, "out of
 * box experience") ask for a time zone, the keyboard, the account (name,
 * password, picture) and the computer's name, then say hello and go to the
 * desktop. Setup leaves "$System/OOBE.txt" on the disk to ask for them. */
#include "wm_internal.h"
#include "apps.h"
#include "install.h"
#include "fs.h"

#define OOBE_FILE "$System/OOBE.txt"

enum {
    /* Setup, from the CD */
    S_LANG, S_START, S_LICENSE, S_TYPE, S_DISK, S_INSTALL, S_DONE, S_ERROR,
    /* the first start from the disk */
    O_REGION, O_KEYBOARD, O_NAME, O_PASSWORD, O_CONFIRM, O_PICTURE, O_PC, O_READY,
};
enum { F_NAME, F_PASSWORD, F_CONFIRM, F_COMPUTER, F_COUNT };

#define MAX_DISKS 8
#define SW 620                      /* the Setup window */
#define SH 440
#define NB_W 96                     /* its Next button */
#define NB_H 28

static struct {
    bool on;
    int page;
    bool accept;
    blockdev_t *disks[MAX_DISKS];
    int ndisks, disk;
    char field[F_COUNT][32];
    int picture;
    int zone, zone_top;
    install_t st;
    bool have_source;
    int percent;
    int pressed;                    /* the button held down: 1 next, 2 back, 3 the big one */
    bool mismatch;                  /* the passwords differ */
    const char *note;               /* a remark under the drive list */
    uint32_t ready_at;              /* O_READY: when it began */
    int ctl_y;                      /* OOBE: where the page's list or pictures were drawn */
} su;

static const char license[] =
    "RIBOS LICENSE TERMS\n\n"
    "RibOS is free software, written from scratch as a learning project. You may use it, copy it, change it "
    "and share it.\n\n"
    "It comes with no warranty. Installing RibOS erases the drive you choose: install it on a virtual machine "
    "(such as UTM on a Mac) or on a computer whose drive you do not need.\n\n"
    "Windows programs: RibOS runs programs made for Windows with its own DLLs, written from scratch. ARM64 "
    "programs run directly; x64 programs run through RibOS's x64 interpreter, ribx64.dll.\n\n"
    "The interface font is derived from DejaVu Sans (free software, Bitstream Vera license).";

bool setup_active(void) { return su.on; }

static void find_disks(void)
{
    su.ndisks = install_targets(su.disks, MAX_DISKS);
    su.disk = su.ndisks ? 0 : -1;
}

void setup_start(void)
{
    memset(&su, 0, sizeof su);
    su.on = true;
    su.page = S_LANG;
    su.pressed = -1;
    su.zone = zone_find(tz_minutes);
    find_disks();
    su.have_source = install_find_source(&su.st);
    menu_close();
    wm_invalidate();
}

bool oobe_pending(void) { return fs_find(OOBE_FILE) != NULL; }

void oobe_start(void)
{
    memset(&su, 0, sizeof su);
    su.on = true;
    su.page = O_REGION;
    su.pressed = -1;
    strlcpy(su.field[F_COMPUTER], "RIBOS-PC", sizeof su.field[0]);
    su.zone = zone_find(tz_minutes);
    su.zone_top = MAX(su.zone - 3, 0);
    su.picture = (int)(rand32() % USER_PICTURES);
    users_load();
    menu_close();
    wm_invalidate();
}

static bool is_oobe(void) { return su.page >= O_REGION; }

static void leave_to_desktop(void)
{
    su.on = false;
    if (users_installed())
        logon_start();
    else
        logon_auto();
    wm_invalidate();
}

/* ---- shared drawing -------------------------------------------------------------------- */

/* text in a font, wrapped to a width; returns the y below it */
static int wrap_font(const big_font_t *f, int x, int y, int w, const char *text, uint32_t c, int line_h)
{
    int len = strlen(text), pos = 0;
    char line[160];
    while (pos < len) {
        int end = pos, space = -1;
        while (end < len && text[end] != '\n') {
            int n = MIN(end - pos + 1, (int)sizeof line - 1);
            memcpy(line, text + pos, n);
            line[n] = 0;
            if ((f ? gfx_font_width(f, line) : gfx_text_width(line)) > w)
                break;
            if (text[end] == ' ')
                space = end;
            end++;
        }
        if (end < len && text[end] != '\n' && space > pos)
            end = space;
        if (end == pos)
            end = pos + 1;
        int n = MIN(end - pos, (int)sizeof line - 1);
        memcpy(line, text + pos, n);
        line[n] = 0;
        if (f)
            gfx_text_font(f, x, y, line, c);
        else
            gfx_text(x, y, line, c, COL_NONE);
        y += line_h;
        pos = end;
        if (pos < len && (text[pos] == ' ' || text[pos] == '\n'))
            pos++;
    }
    return y;
}

static int wrap(int x, int y, int w, const char *text, uint32_t c) { return wrap_font(NULL, x, y, w, text, c, 16); }

/* a flat button: accent-coloured for the main one */
static void flat_button(int x, int y, int w, int h, const char *label, bool primary, bool down, bool enabled)
{
    uint32_t bg = !enabled ? 0xCCCCCC : primary ? (down ? 0x005A9E : 0x0078D7) : (down ? 0xB0B0B0 : 0xCCCCCC);
    uint32_t fg = !enabled ? 0x8A8A8A : primary ? COL_WHITE : COL_BLACK;
    gfx_fill(x, y, w, h, bg);
    gfx_text_center(x, y + (h - FONT_H) / 2, w, label, fg, COL_NONE);
}

/* a 32x32 icon shown larger: drawn in place, read back, then scaled up over it */
static void big_icon(int icon, int x, int y, int size)
{
    static uint32_t buf[32 * 32];
    int ix = x + (size - 32) / 2, iy = y + (size - 32) / 2;
    icon_draw(icon, ix, iy);
    for (int j = 0; j < 32; j++)
        for (int i = 0; i < 32; i++)
            buf[j * 32 + i] = gfx_get_pixel(ix + i, iy + j);
    gfx_blit_scaled(x, y, size, size, buf, 32, 32);
}

/* ---- Setup, from the CD ------------------------------------------------------------------ */

static int win_x(void) { return MAX((scr_w - SW) / 2, 0); }
static int win_y(void) { return MAX((scr_h - SH) / 2, 0); }
static void next_xy(int *x, int *y) { *x = win_x() + SW - 24 - NB_W; *y = win_y() + SH - 20 - NB_H; }
static void install_xy(int *x, int *y) { *x = win_x() + (SW - 180) / 2; *y = win_y() + 230; }
static int content_x(void) { return win_x() + 40; }
static int content_y(void) { return win_y() + TITLE_H + 50; }

static bool has_next(void)
{
    return su.page == S_LANG || su.page == S_LICENSE || su.page == S_DISK || su.page == S_DONE || su.page == S_ERROR;
}

static bool can_next(void)
{
    switch (su.page) {
    case S_LICENSE: return su.accept;
    case S_DISK:    return su.disk >= 0 && su.have_source;
    default:        return true;
    }
}

static bool can_back(void) { return su.page > S_LANG && su.page < S_INSTALL; }

static const char *next_label(void)
{
    switch (su.page) {
    case S_DONE:  return "Restart now";
    case S_ERROR: return "Close";
    default:      return "Next";
    }
}

static void select_box(int x, int y, int w, const char *label, const char *value)
{
    gfx_text(x, y, label, COL_BLACK, COL_NONE);
    int bx = x + 210;
    gfx_fill(bx, y - 4, w - 210, 24, COL_WHITE);
    gfx_rect(bx, y - 4, w - 210, 24, 0x7A7A7A);
    gfx_text(bx + 6, y, value, COL_BLACK, COL_NONE);
    ui_arrow(bx + w - 210 - 12, y + 6, 1, 0x333333);
}

/* the drive table: name, total size, free space, type */
static const int col_x[4] = { 0, 280, 380, 470 };
static void drive_row(int x, int y, int i, bool header)
{
    char name[64], total[24], free_[24];
    const char *type = "";
    if (header) {
        static const char *const h[4] = { "Name", "Total size", "Free space", "Type" };
        for (int k = 0; k < 4; k++)
            gfx_text(x + 34 + col_x[k], y, h[k], 0x555555, COL_NONE);
        return;
    }
    uint32_t mb = (uint32_t)(su.disks[i]->sectors / 2048);
    bool rib = install_has_ribos(su.disks[i]);
    ksnprintf(name, sizeof name, rib ? "Drive %d Partition 2: RibOS" : "Drive %d Unallocated Space", i);
    if (mb >= 10240)
        ksnprintf(total, sizeof total, "%u.%u GB", mb / 1024, mb % 1024 * 10 / 1024);
    else
        ksnprintf(total, sizeof total, "%u MB", mb);
    strlcpy(free_, rib ? "0.0 MB" : total, sizeof free_);
    type = rib ? "Primary" : "";
    icon_draw_small(ICON_DRIVE, x + 8, y - 1);
    gfx_text(x + 34 + col_x[0], y, name, COL_BLACK, COL_NONE);
    gfx_text(x + 34 + col_x[1], y, total, COL_BLACK, COL_NONE);
    gfx_text(x + 34 + col_x[2], y, free_, COL_BLACK, COL_NONE);
    gfx_text(x + 34 + col_x[3], y, type, COL_BLACK, COL_NONE);
}

static const char *const drive_actions[] = { "Refresh", "Delete", "Format", "New", "Load driver", "Extend" };

static void setup_page(void)
{
    int x = content_x(), y = content_y(), w = SW - 80;
    char buf[160];
    switch (su.page) {
    case S_LANG:
        logo_draw(win_x() + SW / 2 - 110, y - 18, 40);
        gfx_text_font(&font_huge, win_x() + SW / 2 - 60, y - 14, "RibOS", 0x0063B1);
        select_box(x + 40, y + 70, w - 80, "Language to install:", "English (United States)");
        select_box(x + 40, y + 110, w - 80, "Time and currency format:", "English (United States)");
        select_box(x + 40, y + 150, w - 80, "Keyboard or input method:", "US");
        wrap(x + 40, y + 210, w - 80, "Enter your language and other preferences and click \"Next\" to continue.", COL_BLACK);
        break;
    case S_START: {
        logo_draw(win_x() + SW / 2 - 130, y + 40, 56);
        gfx_text_font(&font_huge, win_x() + SW / 2 - 60, y + 52, "RibOS", 0x0063B1);
        int bx, by;
        install_xy(&bx, &by);
        flat_button(bx, by, 180, 40, "Install now", true, su.pressed == 3, true);
        gfx_text(x - 16, win_y() + SH - 40, "Try RibOS without installing", 0x0063B1, COL_NONE);
        gfx_hline(x - 16, win_y() + SH - 40 + FONT_H, gfx_text_width("Try RibOS without installing"), 0x0063B1);
        break;
    }
    case S_LICENSE:
        gfx_text_font(&font_large, x, y - 30, "Applicable notices and license terms", COL_BLACK);
        gfx_fill(x, y + 4, w, 230, COL_WHITE);
        gfx_rect(x, y + 4, w, 230, 0xABADB3);
        wrap(x + 10, y + 12, w - 20, license, COL_BLACK);
        ui_checkbox(x, y + 250, "I accept the license terms", su.accept);
        break;
    case S_TYPE:
        gfx_text_font(&font_large, x, y - 30, "Which type of installation do you want?", COL_BLACK);
        gfx_text_bold(x + 20, y + 10, "Upgrade: Install RibOS and keep files, settings, and applications", 0x8A8A8A);
        wrap(x + 20, y + 30, w - 40, "Not available: RibOS can't upgrade an earlier RibOS yet, so there is nothing "
                                     "to keep.", 0x8A8A8A);
        gfx_text_bold(x + 20, y + 100, "Custom: Install RibOS only (advanced)", 0x0063B1);
        wrap(x + 20, y + 120, w - 40, "Choose the drive to install RibOS on. Everything on that drive is erased: "
                                      "RibOS makes a partition to start from and one for your files.", COL_BLACK);
        if (su.pressed == 3)
            gfx_rect(x + 10, y + 92, w - 20, 70, 0x0078D7);
        break;
    case S_DISK: {
        gfx_text_font(&font_large, x, y - 30, "Where do you want to install RibOS?", COL_BLACK);
        int ty = y + 4, th = 150;
        gfx_fill(x, ty, w, th, COL_WHITE);
        gfx_rect(x, ty, w, th, 0xABADB3);
        drive_row(x, ty + 6, 0, true);
        gfx_hline(x + 1, ty + 24, w - 2, 0xE0E0E0);
        for (int i = 0; i < su.ndisks; i++) {
            int ry = ty + 28 + i * 24;
            if (i == su.disk)
                gfx_fill(x + 1, ry, w - 2, 22, 0xCCE8FF);
            drive_row(x, ry + 4, i, false);
        }
        int ax = x;
        for (unsigned k = 0; k < ARRAY_SIZE(drive_actions); k++) {
            gfx_text(ax, ty + th + 12, drive_actions[k], 0x0063B1, COL_NONE);
            ax += gfx_text_width(drive_actions[k]) + 28;
        }
        int ny = ty + th + 40;
        if (!su.have_source) {
            icon_draw_small(ICON_WARNING, x, ny);
            wrap(x + 22, ny, w - 22, "Setup can't find the RibOS CD to copy RibOS from. Start the computer from "
                                     "the RibOS CD (ribos-arm64.iso) and run Setup again.", 0xA00000);
        } else if (!su.ndisks) {
            icon_draw_small(ICON_WARNING, x, ny);
            wrap(x + 22, ny, w - 22, "We couldn't find any drives (RibOS needs one of at least 128 MB). In UTM: shut "
                                     "down, open the VM's settings, choose Drives > New Drive (VirtIO, 1 GB or more), "
                                     "save, and start again from the CD.", COL_BLACK);
        } else {
            icon_draw_small(ICON_WARNING, x, ny);
            wrap(x + 22, ny, w - 22, su.note ? su.note : "Everything on the selected drive will be erased.", COL_BLACK);
        }
        break;
    }
    case S_INSTALL: {
        gfx_text_font(&font_large, x, y - 30, "Installing RibOS", COL_BLACK);
        gfx_text(x, y + 4, "Status", COL_BLACK, COL_NONE);
        static const char *const items[5] = { "Copying RibOS files", "Getting files ready for installation",
                                              "Installing features", "Installing drivers", "Finishing up" };
        static const int until[5] = { 10, 80, 90, 99, 101 };
        for (int i = 0; i < 5; i++) {
            int iy = y + 34 + i * 26;
            bool done = su.percent >= until[i], now = !done && (i == 0 || su.percent >= until[i - 1]);
            if (done)
                for (int k = 0; k < 6; k++) {               /* a tick */
                    gfx_pixel(x + 20 + k, iy + 7 + (k < 3 ? k : 4 - (k - 2)) - (k >= 3 ? 2 * (k - 3) - 1 : 0), 0x107C10);
                    gfx_pixel(x + 20 + k, iy + 8 + (k < 3 ? k : 4 - (k - 2)) - (k >= 3 ? 2 * (k - 3) - 1 : 0), 0x107C10);
                }
            if (i == 1 && now)
                ksnprintf(buf, sizeof buf, "%s (%d%%)", items[i], CLAMP((su.percent - 10) * 100 / 70, 0, 99));
            else
                strlcpy(buf, items[i], sizeof buf);
            if (now)
                gfx_text_bold(x + 36, iy, buf, COL_BLACK);
            else
                gfx_text(x + 36, iy, buf, done ? COL_BLACK : 0x8A8A8A, COL_NONE);
        }
        wrap(x, y + 180, w, "Your computer will restart when this is done. RibOS 10: flat windows, a Start menu "
                            "with tiles, Windows programs from ARM64 and x64 PCs, and drivers loaded from "
                            ".sys files.", 0x555555);
        break;
    }
    case S_DONE:
        gfx_text_font(&font_large, x, y - 30, "RibOS needs to restart to continue", COL_BLACK);
        wrap(x, y + 4, w, "RibOS is installed. After the restart it asks a few questions, then you can start "
                          "using it.\n\n"
                          "First remove the CD, so the computer starts from the drive: in UTM, click the CD/DVD "
                          "button in the toolbar and choose Eject (or clear the drive in the VM's settings).\n\n"
                          "Then click Restart now.", COL_BLACK);
        break;
    case S_ERROR:
        gfx_text_font(&font_large, x, y - 30, "RibOS Setup couldn't finish", COL_BLACK);
        wrap(x, y + 4, w, su.st.error, COL_BLACK);
        wrap(x, y + 60, w, "The drive may now be unusable for other systems. You can still try RibOS from the CD: "
                           "click Close.", COL_BLACK);
        break;
    }
}

static void setup_window_draw(void)
{
    /* a deep blue to violet background, and the Setup window on it */
    for (int y = 0; y < scr_h; y++)
        gfx_hline(0, y, scr_w, color_mix(0x0A2F6B, 0x3A1360, y * 256 / MAX(scr_h, 1)));
    int x = win_x(), y = win_y();
    wm_paint_window(x, y, SW, SH, "RibOS Setup", ICON_SETUP, true);
    gfx_fill(x + 1, y + TITLE_H + 1, SW - 2, SH - TITLE_H - 2, COL_WHITE);
    if (can_back()) {                                   /* a back arrow, top left */
        int ax = x + 12, ay = y + TITLE_H + 14;
        gfx_hline(ax, ay + 6, 14, 0x333333);
        for (int k = 0; k < 6; k++) {
            gfx_pixel(ax + k, ay + 6 - k, 0x333333);
            gfx_pixel(ax + k, ay + 6 + k, 0x333333);
        }
    }
    setup_page();
    if (has_next()) {
        int nx, ny;
        next_xy(&nx, &ny);
        int nw = su.page == S_DONE ? NB_W + 20 : NB_W;
        flat_button(nx - (nw - NB_W), ny, nw, NB_H, next_label(), true, su.pressed == 1, can_next());
    }
}

/* ---- the first start: OOBE ------------------------------------------------------------- */

#define O_BG 0x00305E

static const char *const keyboards[] = { "US", "US-International (as US)" };

static int col_r(void) { return scr_w / 2 + 10; }               /* the right half's left edge */
static int o_top(void) { return MAX(scr_h / 2 - 170, 60); }
static void o_button_xy(int i, int *x, int *y) { *x = scr_w - 40 - (i + 1) * 110; *y = scr_h - 60; }

static const char *o_primary(void) { return su.page == O_REGION || su.page == O_KEYBOARD ? "Yes" : "Next"; }
static bool o_has_skip(void) { return su.page == O_PASSWORD || su.page == O_PC; }

static bool o_can_next(void)
{
    switch (su.page) {
    case O_NAME:    return su.field[F_NAME][0] != 0;
    case O_CONFIRM: return su.field[F_CONFIRM][0] != 0;
    case O_PC:      return su.field[F_COMPUTER][0] != 0;
    default:        return true;
    }
}

static int o_field(void)
{
    switch (su.page) {
    case O_NAME:     return F_NAME;
    case O_PASSWORD: return F_PASSWORD;
    case O_CONFIRM:  return F_CONFIRM;
    case O_PC:       return F_COMPUTER;
    default:         return -1;
    }
}

static void o_steps(void)
{
    static const char *const steps[3] = { "Basics", "Account", "Finish" };
    int now = su.page <= O_KEYBOARD ? 0 : su.page <= O_PICTURE ? 1 : 2;
    int x = 40;
    for (int i = 0; i < 3; i++) {
        gfx_text(x, 24, steps[i], i == now ? COL_WHITE : 0x9FB8D8, COL_NONE);
        if (i == now)
            gfx_fill(x, 24 + FONT_H + 4, gfx_text_width(steps[i]), 2, COL_WHITE);
        x += gfx_text_width(steps[i]) + 30;
    }
}

static void o_page(void)
{
    int lx = scr_w / 4, ly = o_top() + 140, r = MIN(scr_w / 6, 110);
    int x = col_r(), y = o_top(), w = scr_w - x - 40;
    /* the picture on the left */
    gfx_fill_circle(lx, ly, r, 0x0F4C85);
    gfx_circle(lx, ly, r, 0x3A78B8);
    static const int icons[] = { ICON_DATETIME, ICON_SETTINGS, ICON_USERS, ICON_KEY, ICON_KEY, ICON_PICTURES, ICON_COMPUTER };
    int icon = icons[CLAMP(su.page - O_REGION, 0, 6)];
    big_icon(icon, lx - r * 5 / 8, ly - r * 5 / 8, r * 5 / 4);

    const char *title = "", *text = "";
    switch (su.page) {
    case O_REGION:   title = "Let's start with your time zone. Is this right?"; break;
    case O_KEYBOARD: title = "Is this the right keyboard layout?";
                     text = "RibOS has the US layout. Other layouts can be added later."; break;
    case O_NAME:     title = "Who's going to use this PC?"; text = "What name do you want to use?"; break;
    case O_PASSWORD: title = "Create a password you'll remember";
                     text = "Make sure to pick something you'll be able to remember. Or click Skip for an account "
                            "with no password."; break;
    case O_CONFIRM:  title = "Confirm your password"; text = "Type your password again."; break;
    case O_PICTURE:  title = "Choose a picture for your account"; text = "It shows on the sign-in screen and in Start."; break;
    case O_PC:       title = "Name this PC"; text = "Other computers on your network see this name."; break;
    }
    y = wrap_font(&font_large_bold, x, y, w, title, COL_WHITE, 28) + 8;
    if (text[0])
        y = wrap(x, y, w, text, 0xDCE8F4) + 12;
    su.ctl_y = y;
    int f = o_field();
    if (f >= 0) {
        char shown[32];
        strlcpy(shown, su.field[f], sizeof shown);
        if (f == F_PASSWORD || f == F_CONFIRM)
            for (int i = 0; shown[i]; i++)
                shown[i] = '*';
        int fw = MIN(w, 300);
        gfx_fill(x, y, fw, 30, COL_WHITE);
        gfx_rect(x, y, fw, 30, 0x0078D7);
        if (shown[0])
            gfx_text(x + 8, y + (30 - FONT_H) / 2, shown, COL_BLACK, COL_NONE);
        else
            gfx_text(x + 8, y + (30 - FONT_H) / 2, f == F_NAME ? "Name" : f == F_COMPUTER ? "PC name" : "Password",
                     0x7A7A7A, COL_NONE);
        gfx_vline(x + 9 + gfx_text_width(shown), y + 7, FONT_H, COL_BLACK);
        if (su.mismatch && f == F_CONFIRM)
            gfx_text(x, y + 40, "The passwords don't match. Type it again.", 0xFFD0D0, COL_NONE);
    }
    if (su.page == O_REGION) {
        const char *names[64];
        int n = MIN(zone_count(), 64), lh = MIN(240, scr_h - y - 90);
        for (int i = 0; i < n; i++)
            names[i] = zone_name(i);
        ui_list(x, y, MIN(w, 340) - SCROLLBAR_W, lh, names, n, su.zone, su.zone_top);
        ui_scrollbar(x + MIN(w, 340) - SCROLLBAR_W, y, lh, n, lh / 16, su.zone_top);
    } else if (su.page == O_KEYBOARD) {
        ui_list(x, y, MIN(w, 340), 60, keyboards, 2, 0, 0);
    } else if (su.page == O_PICTURE) {
        for (int i = 0; i < USER_PICTURES; i++) {
            int px = x + (i % 3) * 70, py = y + (i / 3) * 70;
            gfx_fill(px - 3, py - 3, 62, 62, i == su.picture ? COL_WHITE : 0x0F4C85);
            gfx_fill(px, py, 56, 56, 0xE8E8E8);
            user_picture(px + 4, py + 4, 48, i);
        }
    }
    int bx, by;
    o_button_xy(0, &bx, &by);
    flat_button(bx, by, 100, 32, o_primary(), true, su.pressed == 1, o_can_next());
    if (o_has_skip()) {
        o_button_xy(1, &bx, &by);
        flat_button(bx, by, 100, 32, "Skip", false, su.pressed == 2, true);
    }
}

static const char *const ready_lines[] = { "Hi.", "We're setting things up for you", "This won't take long",
                                           "Let's start" };
#define READY_STEP 1400

static void o_ready(void)
{
    int k = CLAMP((int)(timer_ms() - su.ready_at) / READY_STEP, 0, 3);
    uint32_t bg = color_mix(0x00305E, 0x2A1458, k * 60);
    gfx_fill(0, 0, scr_w, scr_h, bg);
    const char *t = ready_lines[k];
    int tw = gfx_font_width(&font_huge, t);
    gfx_text_font(&font_huge, (scr_w - tw) / 2, scr_h / 2 - 20, t, COL_WHITE);
    if (k == 1 || k == 2) {
        const char *s = "Don't turn off your PC";
        gfx_text((scr_w - gfx_text_width(s)) / 2, scr_h / 2 + 40, s, 0xC8D4E8, COL_NONE);
    }
    wm_invalidate();
}

static void oobe_draw(void)
{
    if (su.page == O_READY) {
        o_ready();
        return;
    }
    gfx_fill(0, 0, scr_w, scr_h, O_BG);
    o_steps();
    o_page();
}

static void oobe_finish(void)
{
    tz_minutes = zone_minutes(su.zone);
    users_add(su.field[F_NAME], su.field[F_PASSWORD], su.picture);
    fs_write("$System/Computer name.txt", su.field[F_COMPUTER], strlen(su.field[F_COMPUTER]));
    fs_delete(OOBE_FILE);
    settings_save();
    su.on = false;
    users_load();
    logon_as(users_count() - 1);
}

/* ---- behaviour ---------------------------------------------------------------------- */

void setup_draw(void)
{
    gfx_reset_view();
    if (is_oobe())
        oobe_draw();
    else
        setup_window_draw();
}

static void begin_install(void)
{
    /* the disk gets the CD's files, settings and a note asking for the
     * first-run questions; install_step copies it all */
    settings_save();
    fs_write(OOBE_FILE, "first start\n", 12);
    su.st.disk = su.disks[su.disk];
    su.st.stage = 0;
    su.percent = 0;
    su.page = S_INSTALL;
}

static void next(void)
{
    if (is_oobe()) {
        if (!o_can_next())
            return;
        su.mismatch = false;
        switch (su.page) {
        case O_PASSWORD:
            su.page = su.field[F_PASSWORD][0] ? O_CONFIRM : O_PICTURE;
            break;
        case O_CONFIRM:
            if (strcmp(su.field[F_PASSWORD], su.field[F_CONFIRM])) {
                su.mismatch = true;
                su.field[F_CONFIRM][0] = 0;
                break;
            }
            su.page = O_PICTURE;
            break;
        case O_PC:
            su.page = O_READY;
            su.ready_at = timer_ms();
            break;
        case O_READY:
            break;
        default:
            su.page++;
            break;
        }
        wm_invalidate();
        return;
    }
    if (!can_next())
        return;
    switch (su.page) {
    case S_LANG:    su.page = S_START; break;
    case S_START:   su.page = S_LICENSE; break;
    case S_LICENSE: su.page = S_TYPE; break;
    case S_TYPE:    su.page = S_DISK; break;
    case S_DISK:    begin_install(); break;
    case S_DONE:
        wm_end_session(true);
        /* fall through */
    case S_ERROR:
        fs_delete(OOBE_FILE);
        leave_to_desktop();
        return;
    }
    wm_invalidate();
}

static void skip(void)
{
    if (su.page == O_PASSWORD) {
        su.field[F_PASSWORD][0] = 0;
        su.page = O_PICTURE;
    } else if (su.page == O_PC) {
        strlcpy(su.field[F_COMPUTER], "RIBOS-PC", sizeof su.field[0]);
        su.page = O_READY;
        su.ready_at = timer_ms();
    }
    wm_invalidate();
}

static void back(void)
{
    if (is_oobe()) {
        if (su.page > O_REGION && su.page < O_READY)
            su.page = su.page == O_PICTURE && !su.field[F_PASSWORD][0] ? O_PASSWORD : su.page - 1;
    } else if (can_back()) {
        su.page--;
    }
    wm_invalidate();
}

void setup_tick(void)
{
    if (!su.on)
        return;
    if (su.page == O_READY) {
        if (timer_ms() - su.ready_at > 4 * READY_STEP)
            oobe_finish();
        return;
    }
    if (su.page != S_INSTALL)
        return;
    uint32_t start = timer_ms();
    while (timer_ms() - start < 60) {           /* work for a moment, then let the screen update */
        int p = install_step(&su.st);
        if (p < 0) {
            su.page = S_ERROR;
            break;
        }
        su.percent = p;
        if (p >= 100) {
            su.page = S_DONE;
            break;
        }
    }
    wm_invalidate();
}

void setup_press(void)
{
    int x = ptr_x, y = ptr_y;
    su.pressed = -1;
    if (is_oobe()) {
        int bx, by;
        o_button_xy(0, &bx, &by);
        if (ui_hit(x, y, bx, by, 100, 32) && o_can_next())
            su.pressed = 1;
        o_button_xy(1, &bx, &by);
        if (o_has_skip() && ui_hit(x, y, bx, by, 100, 32))
            su.pressed = 2;
        int cx = col_r(), w = scr_w - cx - 40;
        if (su.page == O_REGION) {
            int top = su.ctl_y;
            int n = MIN(zone_count(), 64), lh = MIN(240, scr_h - top - 90);
            int pos = ui_scrollbar_click(x, y, cx + MIN(w, 340) - SCROLLBAR_W, top, lh, n, lh / 16, su.zone_top);
            if (pos >= 0)
                su.zone_top = pos;
            else {
                int i = ui_list_hit(x, y, cx, top, MIN(w, 340) - SCROLLBAR_W, lh, n, su.zone_top);
                if (i >= 0)
                    su.zone = i;
            }
        } else if (su.page == O_PICTURE) {
            int top = su.ctl_y;
            for (int i = 0; i < USER_PICTURES; i++)
                if (ui_hit(x, y, cx + (i % 3) * 70, top + (i / 3) * 70, 56, 56))
                    su.picture = i;
        }
        wm_invalidate();
        return;
    }
    int nx, ny;
    next_xy(&nx, &ny);
    int nw = su.page == S_DONE ? NB_W + 20 : NB_W;
    if (has_next() && can_next() && ui_hit(x, y, nx - (nw - NB_W), ny, nw, NB_H)) {
        su.pressed = 1;
        wm_invalidate();
        return;
    }
    if (can_back() && ui_hit(x, y, win_x() + 4, win_y() + TITLE_H + 6, 30, 28)) {
        back();
        return;
    }
    int cx = content_x(), cy = content_y(), w = SW - 80;
    switch (su.page) {
    case S_START: {
        int bx, by;
        install_xy(&bx, &by);
        if (ui_hit(x, y, bx, by, 180, 40))
            su.pressed = 3;
        if (ui_hit(x, y, cx - 16, win_y() + SH - 42, gfx_text_width("Try RibOS without installing"), 20))
            leave_to_desktop();
        break;
    }
    case S_LICENSE:
        if (ui_hit(x, y, cx, cy + 248, 220, 20))
            su.accept = !su.accept;
        break;
    case S_TYPE:
        if (ui_hit(x, y, cx + 10, cy + 92, w - 20, 70))
            su.pressed = 3;
        break;
    case S_DISK: {
        int ty = cy + 4;
        for (int i = 0; i < su.ndisks; i++)
            if (ui_hit(x, y, cx, ty + 28 + i * 24, w, 22)) {
                su.disk = i;
                if (wm_is_double())
                    next();
            }
        int ax = cx;
        for (unsigned k = 0; k < ARRAY_SIZE(drive_actions); k++) {
            int aw = gfx_text_width(drive_actions[k]);
            if (ui_hit(x, y, ax, ty + 150 + 10, aw, 20)) {
                if (k == 0) {
                    find_disks();
                    su.note = NULL;
                } else {
                    su.note = "RibOS Setup uses the whole drive and makes its own partitions, so there is no need "
                              "to delete, format or make them here.";
                }
            }
            ax += aw + 28;
        }
        break;
    }
    }
    wm_invalidate();
}

void setup_release(void)
{
    int was = su.pressed;
    su.pressed = -1;
    wm_invalidate();
    if (was < 0)
        return;
    if (is_oobe()) {
        int bx, by;
        o_button_xy(was == 1 ? 0 : 1, &bx, &by);
        if (!ui_hit(ptr_x, ptr_y, bx, by, 100, 32))
            return;
        if (was == 1)
            next();
        else
            skip();
        return;
    }
    if (was == 3) {                         /* Install now, or Custom */
        if (su.page == S_START) {
            int bx, by;
            install_xy(&bx, &by);
            if (ui_hit(ptr_x, ptr_y, bx, by, 180, 40))
                next();
        } else if (su.page == S_TYPE) {
            next();
        }
        return;
    }
    int nx, ny;
    next_xy(&nx, &ny);
    int nw = su.page == S_DONE ? NB_W + 20 : NB_W;
    if (ui_hit(ptr_x, ptr_y, nx - (nw - NB_W), ny, nw, NB_H))
        next();
}

void setup_key(int key, int mods)
{
    if (key == KEY_ENTER) {
        if (su.page == S_TYPE || su.page == S_START || su.page == S_LANG || is_oobe() || has_next())
            next();
        return;
    }
    if (key == KEY_ESC) {
        back();
        return;
    }
    int f = is_oobe() ? o_field() : -1;
    if (f >= 0) {
        char *s = su.field[f];
        int len = strlen(s);
        if (key == KEY_BACKSPACE && len)
            s[len - 1] = 0;
        else if (key >= 32 && key < 127 && key != '|' && len < 30)
            s[len] = key, s[len + 1] = 0;
        su.mismatch = false;
        wm_invalidate();
        return;
    }
    switch (su.page) {
    case S_START:
        if (key == 't' || key == 'T')               /* Try RibOS */
            leave_to_desktop();
        break;
    case S_LICENSE:
        if (key == ' ' || key == 'a' || key == 'A')
            su.accept = !su.accept;
        break;
    case S_DISK:
        if (key == KEY_UP && su.disk > 0) su.disk--;
        if (key == KEY_DOWN && su.disk < su.ndisks - 1) su.disk++;
        break;
    case O_REGION:
        if (key == KEY_UP && su.zone > 0) su.zone--;
        if (key == KEY_DOWN && su.zone < zone_count() - 1) su.zone++;
        if (su.zone < su.zone_top) su.zone_top = su.zone;
        if (su.zone >= su.zone_top + 12) su.zone_top = su.zone - 11;
        break;
    case O_PICTURE:
        if (key == KEY_LEFT) su.picture = (su.picture + USER_PICTURES - 1) % USER_PICTURES;
        if (key == KEY_RIGHT) su.picture = (su.picture + 1) % USER_PICTURES;
        break;
    }
    (void)mods;
    wm_invalidate();
}
