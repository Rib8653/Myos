/* RibOS - Setup: what starts when RibOS boots from its CD. You can try
 * RibOS straight from the CD, or install it on the computer's hard disk:
 * Setup asks a few questions, partitions the disk and copies RibOS onto it
 * (kernel/install.c), and the computer then starts from the disk. */
#include "wm_internal.h"
#include "apps.h"
#include "install.h"
#include "fs.h"

enum { S_WELCOME, S_LICENSE, S_DISK, S_USER, S_REGION, S_READY, S_INSTALL, S_DONE, S_ERROR };
enum { F_NAME, F_PASSWORD, F_COMPUTER, F_COUNT };

#define MAX_DISKS 8
#define PW 520                      /* the wizard panel */
#define PH 380
#define BTN_W 84
#define BTN_H 24

static struct {
    bool on;
    int page;
    bool install;                   /* on the first page: install (else try) */
    bool accept;
    blockdev_t *disks[MAX_DISKS];
    int ndisks, disk;
    char field[F_COUNT][32];
    int focus, picture;
    int zone, zone_top;
    install_t st;
    bool have_source;
    int percent;
    int pressed;                    /* 0 back, 1 next */
} su;

static const char *const steps[] = { "Collecting information", "Preparing the disk", "Installing RibOS",
                                     "Finishing installation" };

static const char license[] =
    "RibOS is free software, written from scratch as a learning project. You may use it, copy it, change it "
    "and share it.\n\n"
    "It comes with no warranty: installing RibOS erases the disk you choose. Install it on a virtual machine "
    "(such as UTM on a Mac) or on a computer whose disk you do not need.\n\n"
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
    su.install = true;
    su.pressed = -1;
    strlcpy(su.field[F_COMPUTER], "RIBOS-PC", sizeof su.field[0]);
    su.zone = zone_find(tz_minutes);
    su.zone_top = MAX(su.zone - 3, 0);
    su.picture = (int)(rand32() % USER_PICTURES);
    find_disks();
    su.have_source = install_find_source(&su.st);
    menu_close();
    wm_invalidate();
}

static void leave_to_desktop(void)
{
    su.on = false;
    if (users_installed())
        logon_start();
    else
        logon_auto();
    wm_invalidate();
}

/* ---- layout ---------------------------------------------------------------------- */

static int panel_x(void) { return MAX(scr_w - PW - 30, 250); }
static int panel_y(void) { return MAX((scr_h - PH) / 2, 70); }

static void button_xy(int i, int *x, int *y)
{
    *x = panel_x() + PW - (2 - i) * (BTN_W + 8) - 6;
    *y = panel_y() + PH - BTN_H - 12;
}

static const char *next_label(void)
{
    switch (su.page) {
    case S_WELCOME: return su.install ? "Next >" : "Start";
    case S_READY:   return "Install";
    case S_DONE:    return "Restart";
    case S_ERROR:   return "Close";
    default:        return "Next >";
    }
}

static bool can_next(void)
{
    switch (su.page) {
    case S_LICENSE: return su.accept;
    case S_DISK:    return su.disk >= 0 && su.have_source;
    case S_USER:    return su.field[F_NAME][0] != 0;
    case S_INSTALL: return false;
    default:        return true;
    }
}

static bool can_back(void) { return su.page > S_WELCOME && su.page < S_INSTALL; }

static int field_y(int f) { return panel_y() + 92 + f * 44; }

/* ---- drawing ------------------------------------------------------------------------ */

static void wrap(int x, int y, int w, const char *text, uint32_t c, int line_h)
{
    int len = strlen(text), pos = 0;
    while (pos < len) {
        int end = pos, space = -1;
        while (end < len && text[end] != '\n' && gfx_text_width_n(text + pos, end - pos + 1) <= w) {
            if (text[end] == ' ')
                space = end;
            end++;
        }
        if (end < len && text[end] != '\n' && space > pos)
            end = space;
        gfx_text_n(x, y, text + pos, end - pos, c, COL_NONE);
        y += line_h;
        pos = end;
        if (pos < len && (text[pos] == ' ' || text[pos] == '\n'))
            pos++;
    }
}

static void page_header(int x, int y, const char *title, const char *subtitle, int icon)
{
    gfx_fill(x + 1, y + 1, PW - 2, 58, COL_WHITE);
    gfx_text_bold(x + 16, y + 12, title, COL_BLACK);
    gfx_text(x + 28, y + 32, subtitle, 0x404040, COL_NONE);
    icon_draw(icon, x + PW - 48, y + 13);
    ui_etched_hline(x + 1, y + 59, PW - 2);
}

static void choice(int x, int y, int w, int icon, const char *title, const char *text, bool on)
{
    gfx_fill(x, y, w, 70, on ? 0xE3ECFD : COL_WHITE);
    ui_round_outline(x, y, w, 70, on ? 0x316AC5 : 0xC5C2B2);
    icon_draw(icon, x + 14, y + 18);
    ui_radio(x + w - 30, y + 26, "", on);
    gfx_text_bold(x + 60, y + 14, title, 0x0A246A);
    wrap(x + 60, y + 34, w - 110, text, 0x404040, 15);
}

static void field(int f, const char *label, bool secret)
{
    int x = panel_x() + 24, y = field_y(f);
    gfx_text(x, y + 3, label, COL_BLACK, COL_NONE);
    char shown[32];
    strlcpy(shown, su.field[f], sizeof shown);
    if (secret)
        for (int i = 0; shown[i]; i++)
            shown[i] = '*';
    ui_edit(x + 130, y, 220, shown, su.focus == f ? (int)strlen(shown) : -1);
}

static void draw_page(void)
{
    int x = panel_x(), y = panel_y();
    int bx = x + 24, by = y + 76;
    char buf[160];
    switch (su.page) {
    case S_WELCOME:
        page_header(x, y, "Welcome to RibOS XP Setup", "You can install RibOS, or try it first.", ICON_SETUP);
        choice(bx, by, PW - 48, ICON_SETUP, "Install RibOS XP on this computer",
               "Puts RibOS on the hard disk, so the computer starts it without the CD.", su.install);
        choice(bx, by + 84, PW - 48, ICON_LOGO, "Try RibOS XP without installing",
               "Runs RibOS from the CD. Nothing on the computer changes.", !su.install);
        gfx_text(bx, by + 186, "To choose, click an option, then click the button below.", 0x404040, COL_NONE);
        break;
    case S_LICENSE:
        page_header(x, y, "License Agreement", "Please read this before you go on.", ICON_README);
        ui_sunken(bx, by, PW - 48, 170, COL_WHITE);
        wrap(bx + 8, by + 6, PW - 64, license, COL_BLACK, 16);
        ui_radio(bx, by + 184, "I accept this agreement", su.accept);
        ui_radio(bx, by + 206, "I don't accept this agreement", !su.accept);
        break;
    case S_DISK:
        page_header(x, y, "Where do you want to install RibOS?", "Choose a disk.", ICON_DRIVE);
        if (!su.have_source) {
            wrap(bx, by, PW - 48, "Setup cannot find the RibOS CD it needs to copy RibOS from. Start the computer "
                                  "from the RibOS XP CD (ribos-arm64.iso) and run Setup again.", 0xA00000, 16);
            break;
        }
        if (!su.ndisks) {
            wrap(bx, by, PW - 48, "There is no disk to install RibOS on (it needs one of at least 128 MB).\n\n"
                                  "In UTM: shut down this virtual machine, open its settings, choose Drives > "
                                  "New Drive (VirtIO, 1 GB or more), save, and start it again from the CD.",
                 COL_BLACK, 16);
            break;
        }
        {
            const char *names[MAX_DISKS];
            static char labels[MAX_DISKS][96];
            for (int i = 0; i < su.ndisks; i++) {
                ksnprintf(labels[i], sizeof labels[i], "%s - %u MB%s", su.disks[i]->name,
                          (unsigned)(su.disks[i]->sectors / 2048),
                          install_has_ribos(su.disks[i]) ? "  (RibOS is installed here)" : "");
                names[i] = labels[i];
            }
            ui_list(bx, by, PW - 48, 120, names, su.ndisks, su.disk, 0);
            icon_draw_small(ICON_WARNING, bx, by + 136);
            wrap(bx + 22, by + 136, PW - 70, "Everything on the disk you choose will be erased. RibOS uses the whole "
                                             "disk: 64 MB to start from, and the rest for your files.", COL_BLACK, 16);
        }
        break;
    case S_USER:
        page_header(x, y, "Personalize RibOS", "Who will use this computer?", ICON_USERS);
        field(F_NAME, "Your name:", false);
        field(F_PASSWORD, "Password (optional):", true);
        field(F_COMPUTER, "Computer name:", false);
        gfx_text(bx, field_y(3) + 3, "Picture:", COL_BLACK, COL_NONE);
        for (int i = 0; i < USER_PICTURES; i++) {
            int px = bx + 130 + i * 50, py = field_y(3) - 4;
            gfx_fill(px - 2, py - 2, 44, 44, i == su.picture ? 0x316AC5 : COL_WHITE);
            user_picture(px, py, 40, i);
        }
        break;
    case S_REGION: {
        page_header(x, y, "Date and Time Settings", "Where are you?", ICON_DATETIME);
        rtc_time_t t;
        local_time(&t);
        int h = t.hour % 12;
        ksnprintf(buf, sizeof buf, "The clock says %d:%02d %s, %s %d, %d (adjusted for the zone you choose).",
                  h ? h : 12, t.min, t.hour < 12 ? "AM" : "PM", rtc_month_names[t.month - 1], t.day, t.year);
        wrap(bx, by, PW - 48, buf, COL_BLACK, 16);
        gfx_text(bx, by + 40, "Time zone:", COL_BLACK, COL_NONE);
        const char *names[64];
        int n = MIN(zone_count(), 64);
        for (int i = 0; i < n; i++)
            names[i] = zone_name(i);
        ui_list(bx, by + 60, PW - 48 - SCROLLBAR_W, 184, names, n, su.zone, su.zone_top);
        ui_scrollbar(bx + PW - 48 - SCROLLBAR_W, by + 60, 184, n, 10, su.zone_top);
        break;
    }
    case S_READY:
        page_header(x, y, "Ready to Install", "Setup has everything it needs.", ICON_SETUP);
        ksnprintf(buf, sizeof buf, "Disk: %s", su.disk >= 0 ? su.disks[su.disk]->name : "-");
        gfx_text(bx, by, buf, COL_BLACK, COL_NONE);
        ksnprintf(buf, sizeof buf, "Your name: %s%s", su.field[F_NAME], su.field[F_PASSWORD][0] ? " (with a password)" : "");
        gfx_text(bx, by + 22, buf, COL_BLACK, COL_NONE);
        ksnprintf(buf, sizeof buf, "Computer name: %s", su.field[F_COMPUTER]);
        gfx_text(bx, by + 44, buf, COL_BLACK, COL_NONE);
        ksnprintf(buf, sizeof buf, "Time zone: %s", zone_name(su.zone));
        gfx_text(bx, by + 66, buf, COL_BLACK, COL_NONE);
        wrap(bx, by + 110, PW - 48, "Click Install to begin. It takes about a minute; then the computer restarts "
                                    "from the hard disk.", COL_BLACK, 16);
        break;
    case S_INSTALL:
        page_header(x, y, "Installing RibOS", "Please wait while Setup copies RibOS to your computer.", ICON_SETUP);
        ksnprintf(buf, sizeof buf, "%s...", su.percent < 10 ? "Preparing the disk" : su.percent < 80 ?
                  "Copying the files RibOS starts from" : su.percent < 100 ? "Saving your files and settings" : "Done");
        gfx_text(bx, by + 10, buf, COL_BLACK, COL_NONE);
        ui_sunken(bx, by + 36, PW - 48, 22, COL_WHITE);
        for (int i = 0; i < (PW - 54) * su.percent / 100 / 10; i++)
            gfx_gradient(bx + 3 + i * 10, by + 39, 8, 16, 0x6CDB6C, 0x2E9A2E);
        wrap(bx, by + 90, PW - 48, "RibOS XP: a fresh look, a Start menu with your favourite programs at hand, "
                                   "programs loaded from the disk that run side by side, and your files kept safe "
                                   "on the hard disk.", 0x0A246A, 16);
        break;
    case S_DONE:
        page_header(x, y, "Completing RibOS XP Setup", "RibOS is installed.", ICON_LOGO);
        wrap(bx, by, PW - 48, "RibOS XP is now on your hard disk.\n\n"
                              "Before you restart, remove the CD so the computer starts from the disk: in UTM, "
                              "click the CD/DVD button in the toolbar and choose Eject (or clear the drive in "
                              "the VM's settings).\n\n"
                              "Then click Restart.", COL_BLACK, 16);
        break;
    case S_ERROR:
        page_header(x, y, "Setup could not finish", "Something went wrong.", ICON_ERROR);
        wrap(bx, by, PW - 48, su.st.error, COL_BLACK, 16);
        wrap(bx, by + 60, PW - 48, "The disk may now be unusable for other systems. You can still try RibOS from "
                                   "the CD: click Close.", COL_BLACK, 16);
        break;
    }
    if (can_back()) {
        int bxx, byy;
        button_xy(0, &bxx, &byy);
        ui_button(bxx, byy, BTN_W, BTN_H, "< Back", su.pressed == 0, false);
    }
    if (su.page != S_INSTALL) {
        int bxx, byy;
        button_xy(1, &bxx, &byy);
        if (can_next())
            ui_button(bxx, byy, BTN_W, BTN_H, next_label(), su.pressed == 1, true);
        else
            ui_button_disabled(bxx, byy, BTN_W, BTN_H, next_label());
    }
}

void setup_draw(void)
{
    gfx_reset_view();
    gfx_fill(0, 0, scr_w, 56, 0x00309C);
    gfx_gradient(0, 56, scr_w, scr_h - 56 - 40, 0x5A7EDC, 0x3A5FCD);
    gfx_fill(0, scr_h - 40, scr_w, 40, 0x00309C);
    for (int x = 0; x < scr_w; x++)
        gfx_pixel(x, 56, color_mix(0x00309C, 0xF29C38, 256 - ABS_DIFF(x * 2, scr_w) * 256 / scr_w));
    logo_draw(16, 10, 36);
    gfx_text_font(&font_large_bold, 62, 15, "RibOS", COL_WHITE);
    gfx_text_font(&font_large, 62 + gfx_font_width(&font_large_bold, "RibOS "), 15, "XP Setup", 0xC8D6F8);

    /* the steps, down the left */
    int sy = 110, step = su.page <= S_READY ? 0 : su.page == S_INSTALL ? (su.percent < 10 ? 1 : 2) : 3;
    for (int i = 0; i < 4; i++) {
        bool now = i == step, done = i < step;
        gfx_fill_circle(30, sy + i * 34 + 8, 5, now ? 0xF7A13A : done ? 0x8FB0F0 : 0x4A6AC8);
        gfx_circle(30, sy + i * 34 + 8, 5, 0xC8D6F8);
        if (now)
            gfx_text_bold(44, sy + i * 34, steps[i], COL_WHITE);
        else
            gfx_text(44, sy + i * 34, steps[i], done ? 0xC8D6F8 : 0x9DB2EC, COL_NONE);
    }
    int left = 4 - step;
    char buf[64];
    ksnprintf(buf, sizeof buf, "Setup will complete in about %d minute%s.", MAX(left / 2, 1), left > 2 ? "s" : "");
    gfx_text(20, sy + 4 * 34 + 20, buf, 0xC8D6F8, COL_NONE);

    /* the wizard */
    int x = panel_x(), y = panel_y();
    gfx_fill(x + 4, y + 4, PW, PH, 0x23408E);
    gfx_fill(x, y, PW, PH, theme.face);
    gfx_rect(x, y, PW, PH, 0x0A246A);
    draw_page();
}

/* ---- behaviour ---------------------------------------------------------------------- */

static void finish_install(void)
{
    /* the answers become RibOS's settings and accounts; install_step then
     * copies all files to the new partition */
    tz_minutes = zone_minutes(su.zone);
    settings_save();
    users_add(su.field[F_NAME], su.field[F_PASSWORD], su.picture);
    fs_write("$System/Computer name.txt", su.field[F_COMPUTER], strlen(su.field[F_COMPUTER]));
}

static void next(void)
{
    if (!can_next())
        return;
    switch (su.page) {
    case S_WELCOME:
        if (!su.install) {
            leave_to_desktop();
            return;
        }
        su.page = S_LICENSE;
        break;
    case S_DISK:   su.page = S_USER; break;
    case S_USER:   su.page = S_REGION; break;
    case S_REGION: su.page = S_READY; break;
    case S_READY:
        su.st.disk = su.disks[su.disk];
        su.st.stage = 0;
        su.percent = 0;
        finish_install();
        su.page = S_INSTALL;
        break;
    case S_DONE:
        wm_end_session(true);
    case S_ERROR:
        leave_to_desktop();
        return;
    default:
        su.page++;
        break;
    }
    wm_invalidate();
}

static void back(void)
{
    if (can_back())
        su.page = su.page == S_USER ? S_DISK : su.page - 1;
    wm_invalidate();
}

void setup_tick(void)
{
    if (!su.on || su.page != S_INSTALL)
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
    int x = ptr_x, y = ptr_y, px = panel_x(), py = panel_y();
    int bx = px + 24, by = py + 76;
    for (int i = 0; i < 2; i++) {
        int bxx, byy;
        button_xy(i, &bxx, &byy);
        if (ui_hit(x, y, bxx, byy, BTN_W, BTN_H) && (i == 0 ? can_back() : (can_next() && su.page != S_INSTALL))) {
            su.pressed = i;
            wm_invalidate();
            return;
        }
    }
    switch (su.page) {
    case S_WELCOME:
        if (ui_hit(x, y, bx, by, PW - 48, 70)) su.install = true;
        if (ui_hit(x, y, bx, by + 84, PW - 48, 70)) su.install = false;
        if (wm_is_double() && ui_hit(x, y, bx, by, PW - 48, 154))
            next();
        break;
    case S_LICENSE:
        if (ui_hit(x, y, bx, by + 184, 260, 20)) su.accept = true;
        if (ui_hit(x, y, bx, by + 206, 260, 20)) su.accept = false;
        break;
    case S_DISK: {
        int i = ui_list_hit(x, y, bx, by, PW - 48, 120, su.ndisks, 0);
        if (i >= 0)
            su.disk = i;
        break;
    }
    case S_USER:
        for (int f = 0; f < F_COUNT; f++)
            if (ui_hit(x, y, bx + 130, field_y(f), 220, 22))
                su.focus = f;
        for (int i = 0; i < USER_PICTURES; i++)
            if (ui_hit(x, y, bx + 130 + i * 50, field_y(3) - 4, 40, 40))
                su.picture = i;
        break;
    case S_REGION: {
        int n = MIN(zone_count(), 64);
        int pos = ui_scrollbar_click(x, y, bx + PW - 48 - SCROLLBAR_W, by + 60, 184, n, 10, su.zone_top);
        if (pos >= 0) {
            su.zone_top = pos;
            break;
        }
        int i = ui_list_hit(x, y, bx, by + 60, PW - 48 - SCROLLBAR_W, 184, n, su.zone_top);
        if (i >= 0)
            su.zone = i;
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
    int bxx, byy;
    button_xy(was, &bxx, &byy);
    if (!ui_hit(ptr_x, ptr_y, bxx, byy, BTN_W, BTN_H))
        return;
    if (was == 0)
        back();
    else
        next();
}

void setup_key(int key, int mods)
{
    if (key == KEY_ENTER) {
        next();
        return;
    }
    if (key == KEY_ESC) {
        back();
        return;
    }
    switch (su.page) {
    case S_WELCOME:
        if (key == KEY_UP || key == KEY_DOWN)
            su.install = !su.install;
        if (key == 't' || key == 'T') {                 /* shortcuts: Try, Install */
            su.install = false;
            next();
            return;
        }
        if (key == 'i' || key == 'I')
            su.install = true;
        break;
    case S_LICENSE:
        if (key == 'a' || key == 'A' || key == KEY_UP)
            su.accept = true;
        if (key == 'd' || key == 'D' || key == KEY_DOWN)
            su.accept = false;
        break;
    case S_DISK:
        if (key == KEY_UP && su.disk > 0) su.disk--;
        if (key == KEY_DOWN && su.disk < su.ndisks - 1) su.disk++;
        break;
    case S_USER: {
        if (key == KEY_TAB) {
            su.focus = (su.focus + ((mods & MOD_SHIFT) ? F_COUNT - 1 : 1)) % F_COUNT;
            break;
        }
        char *f = su.field[su.focus];
        int len = strlen(f);
        if (key == KEY_BACKSPACE && len)
            f[len - 1] = 0;
        else if (key >= 32 && key < 127 && key != '|' && len < 30)
            f[len] = key, f[len + 1] = 0;
        break;
    }
    case S_REGION:
        if (key == KEY_UP && su.zone > 0) su.zone--;
        if (key == KEY_DOWN && su.zone < zone_count() - 1) su.zone++;
        if (su.zone < su.zone_top) su.zone_top = su.zone;
        if (su.zone >= su.zone_top + 10) su.zone_top = su.zone - 9;
        break;
    }
    wm_invalidate();
}
