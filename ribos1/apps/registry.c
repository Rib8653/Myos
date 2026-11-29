/* RibOS - the table of built-in programs. */
#include "apps.h"
#include "fs.h"
#include "proc.h"

const app_t app_table[] = {
    { "Explorer",     "EXPLORER.EXE", ICON_EXPLORER, "Browse your files and folders",   explorer_launch, false },
    { "Control Panel", "CONTROL.EXE", ICON_CONTROL,  "Display, mouse, clock and taskbar settings", control_launch, false },
    { "Find",         "FIND.EXE",     ICON_FIND,     "Find files and folders",          find_launch,     false },
    { "RibOS Help",   "HELP.EXE",     ICON_HELP,     "How to use RibOS",                help_launch,     true },
    { "Notepad",      "NOTEPAD.EXE",  ICON_NOTEPAD,  "Write and edit text files",       notepad_launch,  false },
    { "Paint",        "PAINT.EXE",    ICON_PAINT,    "Draw pictures in 16 colours",     paint_launch,    false },
    { "Calculator",   "CALC.EXE",     ICON_CALC,     "A pocket calculator",             calc_launch,     true },
    { "Clock",        "CLOCK.EXE",    ICON_CLOCK,    "Shows the time",                  clock_launch,    true },
    { "Command Prompt", "TERMINAL.EXE", ICON_TERMINAL, "Type commands",                terminal_launch, false },
    { "Patience",     "PATIENCE.EXE", ICON_PATIENCE, "The classic solo card game",      patience_launch, true },
    { "Mines",        "MINES.EXE",    ICON_MINES,    "Find the mines without stepping on one", mines_launch, true },
    { "Reversi",      "REVERSI.EXE",  ICON_REVERSI,  "Play the classic disc game",      reversi_launch,  true },
    { "Network",      "NETWORK.EXE",  ICON_NETWORK,  "Network status and tools",        netapp_launch,   true },
    { "System Information", "SYSTEM.EXE", ICON_SYSTEM, "About this computer",           sysinfo_launch,  true },
    { "Welcome",      "WELCOME.EXE",  ICON_LOGO,     "Tips for getting started",        welcome_launch,  true },
    { "Task Manager", "TASKMGR.EXE",  ICON_SYSTEM,   "See and end running programs",    taskmgr_launch,  true },
    { "Internet Explorer", "IEXPLORE.EXE", ICON_IE,  "Browse the web",                  iexplore_launch, false },
    { "Sticky Notes", "STICKY.EXE",   ICON_STICKY,   "Little notes on the desktop",     sticky_launch,   false },
    { "Snipping Tool", "SNIP.EXE",    ICON_SNIP,     "Capture part of the screen",      snip_launch,     false },
    { "Desktop Gadgets", "GADGETS.EXE", ICON_GADGETS, "A clock, a CPU meter and a calendar", gadgets_launch, true },
    { "WordPad",      "WORDPAD.EXE",  ICON_WORDPAD,  "Write documents with bold, colours and sizes", wordpad_launch, false },
    { "Photo Viewer", "PHOTOS.EXE",   ICON_PICTURES, "Look at pictures",                photos_launch,   false },
    { "Calendar",     "CALENDAR.EXE", ICON_DATETIME, "Your days, weeks and events",     calendar_launch, true },
    { "Settings",     "SETTINGS.EXE", ICON_SETTINGS, "Display, colours, accounts, time and more", settings_launch, true },
    { "Blocks",       "BLOCKS.EXE",   ICON_GAMES,    "Fit the falling shapes into full rows", blocks_launch, true },
    { "Sudoku",       "SUDOKU.EXE",   ICON_GAMES,    "Fill the grid with 1 to 9",       sudoku_launch,   true },
    { "Media Player", "MEDIAPLAYER.EXE", ICON_MUSIC, "Play music and sounds",           mediaplayer_launch, true },
    { "App Catalog",  "CATALOG.EXE",  ICON_PROGRAMS, "Find, open and pin every program", catalog_launch, true },
};
const int app_count = ARRAY_SIZE(app_table);

/* taskbar pins, kept in RIBOS.INI as a list of file names */
bool taskbar_is_pinned(const app_t *a)
{
    size_t n = strlen(a->file);
    for (const char *p = taskbar_pins; *p;) {
        const char *e = strchr(p, ',');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len == n && !strncasecmp(p, a->file, n))
            return true;
        if (!e)
            break;
        p = e + 1;
    }
    return false;
}

void taskbar_pin(const app_t *a, bool on)
{
    char out[sizeof taskbar_pins] = "";
    const char *p = taskbar_pins;
    while (*p) {
        const char *e = strchr(p, ',');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        bool drop = len == strlen(a->file) && !strncasecmp(p, a->file, len);
        if (!drop && len && strlen(out) + len + 2 < sizeof out) {
            if (out[0])
                strcat(out, ",");
            size_t o = strlen(out);
            memcpy(out + o, p, len);
            out[o + len] = 0;
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (on && strlen(out) + strlen(a->file) + 2 < sizeof out) {
        if (out[0])
            strcat(out, ",");
        strcat(out, a->file);
    }
    strlcpy(taskbar_pins, out, sizeof taskbar_pins);
    settings_save();
    wm_invalidate();
}

const app_t *app_find(const char *name)
{
    for (int i = 0; i < app_count; i++) {
        const app_t *a = &app_table[i];
        size_t n = strlen(a->file) - 4;     /* without .EXE */
        if (!strcasecmp(name, a->name) || !strcasecmp(name, a->file) ||
            (strlen(name) == n && !strncasecmp(name, a->file, n)))
            return a;
    }
    return NULL;
}

window_t *app_run(const char *name, const char *arg)
{
    const app_t *a = app_find(name);
    if (!a)
        return NULL;
    if (a->single) {
        for (int i = 0; i < wm_count(); i++) {
            window_t *w = wm_get(i);
            if (w->app == a) {
                wm_switch_to(w);
                return w;
            }
        }
    }
    window_t *w = a->launch(arg);
    if (w)
        w->app = a;
    wm_invalidate();
    return w;
}

static const char *extension(const char *path)
{
    const char *base = fs_basename(path), *dot = strrchr(base, '.');
    return dot ? dot : "";
}

window_t *app_open_file(const char *path)
{
    const char *ext = extension(path);
    if (fs_is_dir(path))
        return explorer_open(path);
    if (!strcasecmp(ext, ".EXE")) {
        if (fs_find(path) && proc_check(path) != PROG_NOT_FOUND) {
            proc_spawn(path, NULL, NULL);
            return NULL;
        }
        return app_run(fs_basename(path), NULL);
    }
    if (!strcasecmp(ext, ".DLL")) {
        char msg[200];
        ksnprintf(msg, sizeof msg, "%s is a DLL: it holds code that Windows programs use, and cannot be opened by "
                                   "itself.", fs_basename(path));
        wm_message_icon(fs_basename(path), msg, ICON_INFO);
        return NULL;
    }
    shell_note_document(path);
    if (!strcasecmp(ext, ".PIC"))
        return app_run("PAINT.EXE", path);
    if (!strcasecmp(ext, ".BMP"))
        return app_run("PHOTOS.EXE", path);
    if (!strcasecmp(ext, ".WAV"))
        return app_run("MEDIAPLAYER.EXE", path);
    if (!strcasecmp(ext, ".HTM") || !strcasecmp(ext, ".HTML")) {
        char url[FS_PATH_MAX + 16];
        ksnprintf(url, sizeof url, "file:///%s", path);
        return app_run("IEXPLORE.EXE", url);
    }
    if (!strcasecmp(ext, ".RTF") || !strcasecmp(ext, ".WRI"))
        if (app_find("WORDPAD.EXE"))
            return app_run("WORDPAD.EXE", path);
    if (!strcasecmp(ext, ".NOTE") && app_find("STICKY.EXE"))
        return app_run("STICKY.EXE", NULL);
    return app_run("NOTEPAD.EXE", path);
}

int app_file_icon(const char *path)
{
    const char *ext = extension(path);
    if (!strcasecmp(ext, ".PIC"))
        return ICON_PICTURE;
    if (!strcasecmp(ext, ".EXE")) {
        const app_t *a = app_find(fs_basename(path));
        if (a)
            return a->icon;
        return proc_check(path) == PROG_OK && fs_find(path) && fs_find(path)->data[0] == 'M' ? ICON_EXE : ICON_APP;
    }
    if (!strcasecmp(ext, ".INI"))
        return ICON_SETTINGS;
    if (!strcasecmp(ext, ".WAV"))
        return ICON_MUSIC;
    if (!strcasecmp(ext, ".DLL"))
        return ICON_DLL;
    if (!strcasecmp(ext, ".HTM") || !strcasecmp(ext, ".HTML"))
        return ICON_IE;
    if (!strcasecmp(ext, ".RTF") || !strcasecmp(ext, ".WRI"))
        return ICON_WORDPAD;
    if (!strcasecmp(ext, ".PNG") || !strcasecmp(ext, ".JPG") || !strcasecmp(ext, ".BMP") || !strcasecmp(ext, ".GIF"))
        return ICON_PICTURES;
    return ICON_FILE;
}

const char *app_file_type(const char *path)
{
    const char *ext = extension(path);
    if (!strcasecmp(ext, ".TXT")) return "Text Document";
    if (!strcasecmp(ext, ".PIC")) return "Paint Picture";
    if (!strcasecmp(ext, ".EXE")) return "Application";
    if (!strcasecmp(ext, ".DLL")) return "Application Extension";
    if (!strcasecmp(ext, ".HTM") || !strcasecmp(ext, ".HTML")) return "HTML Document";
    if (!strcasecmp(ext, ".RTF")) return "Rich Text Document";
    if (!strcasecmp(ext, ".BMP")) return "Bitmap Image";
    if (!strcasecmp(ext, ".INI")) return "Configuration Settings";
    return "File";
}

/* folder windows show any change at once */
void files_changed(void)
{
    wm_desktop_refresh();
    for (int i = 0; i < wm_count(); i++) {
        window_t *w = wm_get(i);
        if (w->app && !strcmp(w->app->file, "EXPLORER.EXE") && w->on_command)
            w->on_command(w, CMD_REFRESH);
    }
    wm_invalidate();
}

void format_size(uint64_t bytes, char *buf, size_t n)
{
    if (bytes < 10 * 1024)
        ksnprintf(buf, n, "%u bytes", (unsigned)bytes);
    else if (bytes < 10 * 1024 * 1024)
        ksnprintf(buf, n, "%u KB", (unsigned)(bytes / 1024));
    else if (bytes < 10ull * 1024 * 1024 * 1024)
        ksnprintf(buf, n, "%u MB", (unsigned)(bytes / (1024 * 1024)));
    else
        ksnprintf(buf, n, "%u.%u GB", (unsigned)(bytes >> 30), (unsigned)((bytes >> 20) % 1024 * 10 / 1024));
}

void format_date(uint32_t secs, char *buf, size_t n)
{
    rtc_time_t t;
    rtc_from_unix((uint64_t)secs + (int64_t)tz_minutes * 60, &t);
    int h = t.hour % 12;
    ksnprintf(buf, n, "%d/%d/%02d %d:%02d %s", t.month, t.day, t.year % 100, h ? h : 12, t.min, t.hour < 12 ? "AM" : "PM");
}

void format_uptime(uint32_t ms, char *buf, size_t n)
{
    uint32_t s = ms / 1000;
    ksnprintf(buf, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
}
