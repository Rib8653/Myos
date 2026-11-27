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
window_t    *app_run(const char *name_or_file, const char *arg);
window_t    *app_open_file(const char *filename);   /* by extension */

window_t *progman_launch(const char *arg);
window_t *filemgr_launch(const char *arg);
window_t *control_launch(const char *arg);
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

void files_changed(void);         /* the set of files changed: refresh File Manager */

/* text helpers shared by the programs */
void format_size(uint32_t bytes, char *buf, size_t n);
void format_uptime(uint32_t ms, char *buf, size_t n);
