/* RibOS - the built-in programs. */
#pragma once
#include "gui.h"

typedef struct app {
    const char *name;       /* "Notepad" */
    const char *file;       /* "NOTEPAD.EXE" */
    int         icon;
    const char *description;
    window_t *(*launch)(const char *arg);
    bool        single;     /* only one copy may run */
} app_t;

extern const app_t app_table[];
extern const int app_count;

const app_t *app_find(const char *name_or_file);
bool taskbar_is_pinned(const app_t *a);
void taskbar_pin(const app_t *a, bool on);      /* saved in RIBOS.INI */
window_t    *app_run(const char *name_or_file, const char *arg);
window_t    *app_open_file(const char *path);       /* with the program for its type */
int          app_file_icon(const char *path);
const char  *app_file_type(const char *path);       /* "Text Document" */

window_t *explorer_launch(const char *arg);
window_t *control_launch(const char *arg);
window_t *find_launch(const char *arg);
window_t *help_launch(const char *arg);
window_t *mines_launch(const char *arg);
window_t *patience_launch(const char *arg);
window_t *notepad_launch(const char *arg);
window_t *paint_launch(const char *arg);
window_t *calc_launch(const char *arg);
window_t *clock_launch(const char *arg);
window_t *terminal_launch(const char *arg);
window_t *reversi_launch(const char *arg);
window_t *netapp_launch(const char *arg);
window_t *sysinfo_launch(const char *arg);
window_t *welcome_launch(const char *arg);
window_t *taskmgr_launch(const char *arg);
window_t *iexplore_launch(const char *arg);
window_t *sticky_launch(const char *arg);
window_t *snip_launch(const char *arg);
window_t *gadgets_launch(const char *arg);
window_t *wordpad_launch(const char *arg);
window_t *photos_launch(const char *arg);
window_t *calendar_launch(const char *arg);
window_t *settings_launch(const char *arg);
window_t *blocks_launch(const char *arg);
window_t *sudoku_launch(const char *arg);
window_t *catalog_launch(const char *arg);
window_t *mediaplayer_launch(const char *arg);

/* Explorer: a folder window, or the two-pane view with the folder tree.
 * Special places: "::Computer", "::Control Panel", "$Trash". */
window_t *explorer_open(const char *path);
window_t *explorer_explore(const char *path);

void files_changed(void);         /* files changed: refresh the desktop and folder windows */
#define CMD_REFRESH 0x7D00        /* what files_changed() sends folder windows */
void shell_run(const char *command);
void shell_note_document(const char *path);       /* for Start > Documents */

/* time zones (control.c) */
int         zone_count(void);
const char *zone_name(int i);
int         zone_minutes(int i);
int         zone_find(int minutes);

/* text helpers shared by the programs */
void format_size(uint64_t bytes, char *buf, size_t n);
void format_uptime(uint32_t ms, char *buf, size_t n);
void format_date(uint32_t unix_secs, char *buf, size_t n);   /* "11/27/26 3:05 PM" */
