/* RibOS - the table of built-in programs. */
#include "apps.h"
#include "fs.h"

const app_t app_table[] = {
    { "Program Manager", "PROGMAN.EXE", ICON_PROGMAN, "Start programs from program groups", progman_launch, true },
    { "File Manager", "FILEMAN.EXE", ICON_FILEMAN, "Organise your files", filemgr_launch, true },
    { "Control Panel", "CONTROL.EXE", ICON_CONTROL, "Colours, desktop, mouse and clock", control_launch, true },
    { "Notepad",      "NOTEPAD.EXE",  ICON_NOTEPAD,  "Write and edit text files",       notepad_launch,  false },
    { "Paint",        "PAINT.EXE",    ICON_PAINT,    "Draw pictures in 16 colours",     paint_launch,    false },
    { "Calculator",   "CALC.EXE",     ICON_CALC,     "A pocket calculator",             calc_launch,     true },
    { "Clock",        "CLOCK.EXE",    ICON_CLOCK,    "Shows the time",                  clock_launch,    true },
    { "Terminal",     "TERMINAL.EXE", ICON_TERMINAL, "Command prompt",                  terminal_launch, false },
    { "Patience",     "PATIENCE.EXE", ICON_PATIENCE, "The classic solo card game",      patience_launch, true },
    { "Mines",        "MINES.EXE",    ICON_MINES,    "Find the mines without stepping on one", mines_launch, true },
    { "Reversi",      "REVERSI.EXE",  ICON_REVERSI,  "Play the classic disc game",      reversi_launch,  true },
    { "Network",      "NETWORK.EXE",  ICON_NETWORK,  "Network status and tools",        netapp_launch,   true },
    { "System",       "SYSTEM.EXE",   ICON_SYSTEM,   "About this computer",             sysinfo_launch,  true },
};
const int app_count = ARRAY_SIZE(app_table);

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
                wm_restore(w);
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

window_t *app_open_file(const char *filename)
{
    const char *ext = strrchr(filename, '.');
    if (ext && !strcasecmp(ext, ".EXE"))
        return app_run(filename, NULL);
    if (ext && !strcasecmp(ext, ".PIC"))
        return app_run("PAINT.EXE", filename);
    return app_run("NOTEPAD.EXE", filename);
}

void format_size(uint32_t bytes, char *buf, size_t n)
{
    if (bytes < 10 * 1024)
        ksnprintf(buf, n, "%u bytes", (unsigned)bytes);
    else if (bytes < 10 * 1024 * 1024)
        ksnprintf(buf, n, "%u KB", (unsigned)(bytes / 1024));
    else
        ksnprintf(buf, n, "%u MB", (unsigned)(bytes / (1024 * 1024)));
}

void format_uptime(uint32_t ms, char *buf, size_t n)
{
    uint32_t s = ms / 1000;
    ksnprintf(buf, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
}
