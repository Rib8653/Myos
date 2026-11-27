/* RibOS - the shell: what is on the Start menu and what its commands do,
 * running what is typed into Run, and the list of recent documents. */
#include "apps.h"
#include "../gui/wm_internal.h"
#include "fs.h"

static int app_index(const char *file)
{
    for (int i = 0; i < app_count; i++)
        if (!strcasecmp(app_table[i].file, file))
            return i;
    return 0;
}

/* the menus are filled in when the Start menu opens, because the commands
 * depend on where programs sit in app_table */
static menu_item_t games_items[3], accessories_items[6], programs_items[5];
static menu_t games_menu = { "", games_items, 3 };
static menu_t accessories_menu = { "", accessories_items, 6 };
static menu_t programs_menu = { "", programs_items, 5 };

#define MAX_RECENT 10
static char recent[MAX_RECENT][FS_PATH_MAX];
static int nrecent;
static menu_item_t docs_items[MAX_RECENT];
static menu_t docs_menu = { "", docs_items, 1 };

static const menu_item_t settings_items[] = {
    { "Control Panel", CMD_START_CONTROL, NULL, ICON_CONTROL, 0 },
    { "Taskbar...", CMD_START_TASKBAR, NULL, ICON_TASKBAR, 0 },
};
static const menu_t settings_menu = MENU("", settings_items);
static const menu_item_t find_items[] = {
    { "Files or Folders...", CMD_START_FIND, NULL, ICON_FIND, 0 },
};
static const menu_t find_menu = MENU("", find_items);

static menu_item_t start_items[] = {
    { "Programs", 0, &programs_menu, ICON_PROGRAMS, 0 },
    { "Documents", 0, &docs_menu, ICON_DOCUMENTS, 0 },
    { "Settings", 0, &settings_menu, ICON_SETTINGS, 0 },
    { "Find", 0, &find_menu, ICON_FIND, 0 },
    { "Help", CMD_START_HELP, NULL, ICON_HELP, 0 },
    { "Run...", CMD_START_RUN, NULL, ICON_RUN, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Shut Down...", CMD_START_SHUTDOWN, NULL, ICON_SHUTDOWN, 0 },
};
static const menu_t start_menu = MENU("", start_items);

static menu_item_t app_item(const char *file)
{
    int i = app_index(file);
    return (menu_item_t){ app_table[i].name, CMD_START_APP + i, NULL, app_table[i].icon, 0 };
}

const menu_t *shell_start_menu(void)
{
    games_items[0] = app_item("MINES.EXE");
    games_items[1] = app_item("PATIENCE.EXE");
    games_items[2] = app_item("REVERSI.EXE");
    accessories_items[0] = (menu_item_t){ "Games", 0, &games_menu, ICON_PROGRAMS, 0 };
    accessories_items[1] = app_item("CALC.EXE");
    accessories_items[2] = app_item("CLOCK.EXE");
    accessories_items[3] = app_item("NOTEPAD.EXE");
    accessories_items[4] = app_item("PAINT.EXE");
    accessories_items[5] = app_item("SYSTEM.EXE");
    programs_items[0] = (menu_item_t){ "Accessories", 0, &accessories_menu, ICON_PROGRAMS, 0 };
    programs_items[1] = app_item("TERMINAL.EXE");
    programs_items[2] = app_item("EXPLORER.EXE");
    programs_items[3] = app_item("NETWORK.EXE");
    programs_items[4] = app_item("HELP.EXE");
    if (!nrecent) {
        docs_items[0] = (menu_item_t){ "(Empty)", 0, NULL, ICON_NONE, MI_DISABLED };
        docs_menu.count = 1;
    } else {
        for (int i = 0; i < nrecent; i++)
            docs_items[i] = (menu_item_t){ fs_basename(recent[i]), CMD_START_DOC + i, NULL, app_file_icon(recent[i]), 0 };
        docs_menu.count = nrecent;
    }
    return &start_menu;
}

void shell_note_document(const char *path)
{
    char p[FS_PATH_MAX];
    fs_normalize(path, p);
    for (int i = 0; i < nrecent; i++)
        if (!strcasecmp(recent[i], p)) {
            memmove(recent[i], recent[i + 1], (nrecent - i - 1) * FS_PATH_MAX);
            nrecent--;
            break;
        }
    if (nrecent == MAX_RECENT)
        nrecent--;
    memmove(recent[1], recent[0], nrecent * FS_PATH_MAX);
    strlcpy(recent[0], p, FS_PATH_MAX);
    nrecent++;
}

void shell_run(const char *cmd)
{
    char line[FS_PATH_MAX], path[FS_PATH_MAX];
    strlcpy(line, cmd, sizeof line);
    char *s = line;
    while (*s == ' ')
        s++;
    if (*s == '"') {                            /* "a name with spaces" */
        s++;
        char *q = strchr(s, '"');
        if (q)
            *q = 0;
    }
    char *arg = NULL;
    if (app_find(s) == NULL && !fs_find(s)) {   /* PROGRAM ARGUMENT */
        char *sp = strchr(s, ' ');
        if (sp) {
            *sp = 0;
            arg = sp + 1;
        }
    }
    if (app_find(s)) {
        app_run(s, arg);
        return;
    }
    fs_normalize(s, path);
    if (fs_is_dir(path)) {
        explorer_open(path);
        return;
    }
    if (fs_find(path)) {
        app_open_file(path);
        return;
    }
    char msg[200];
    ksnprintf(msg, sizeof msg, "Cannot find the file '%s' (or one of its components). Make sure the path and "
                               "file name are correct.", s);
    wm_message_icon(cmd, msg, ICON_ERROR);
}

void shell_command(int cmd)
{
    if (cmd >= CMD_START_APP && cmd < CMD_START_APP + app_count) {
        app_run(app_table[cmd - CMD_START_APP].file, NULL);
        return;
    }
    if (cmd >= CMD_START_DOC && cmd < CMD_START_DOC + nrecent) {
        char p[FS_PATH_MAX];
        strlcpy(p, recent[cmd - CMD_START_DOC], sizeof p);
        if (fs_find(p))
            app_open_file(p);
        else
            wm_message_icon("Documents", "That document has been moved or deleted.", ICON_WARNING);
        return;
    }
    switch (cmd) {
    case CMD_START_RUN:       wm_run_dialog(); break;
    case CMD_START_SHUTDOWN:  wm_shutdown_dialog(); break;
    case CMD_START_HELP:      app_run("HELP.EXE", NULL); break;
    case CMD_START_FIND:      app_run("FIND.EXE", NULL); break;
    case CMD_START_CONTROL:   app_run("CONTROL.EXE", NULL); break;
    case CMD_START_TASKBAR:
    case CMD_TASKBAR_PROPS:   app_run("CONTROL.EXE", "Taskbar"); break;
    case CMD_TASKBAR_CASCADE: wm_cascade(); break;
    case CMD_TASKBAR_TILE_H:  wm_tile(false); break;
    case CMD_TASKBAR_TILE_V:  wm_tile(true); break;
    case CMD_TASKBAR_MINALL:  wm_minimize_all(); break;
    default:
        if (cmd >= CMD_DESK_ARRANGE && cmd < CMD_SHELL_LAST)
            desktop_command(cmd);
        break;
    }
}
