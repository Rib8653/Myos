/* RibOS - the shell: what is on the Start menu and what its commands do,
 * running what is typed into Run, and the list of recent documents. */
#include "apps.h"
#include "../gui/wm_internal.h"
#include "fs.h"
#include "proc.h"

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

/* ---- the XP look's Start menu (see gui/startmenu.c) ---------------------------- */

#define MAX_SAMPLES 32
static char sample_paths[MAX_SAMPLES][FS_PATH_MAX];
static char sample_names[MAX_SAMPLES][FS_NAME_MAX + 1];
static int nsamples;
static menu_item_t sample_items[MAX_SAMPLES];
static menu_t samples_menu = { "", sample_items, 0 };
static menu_item_t xp_access_items[16], xp_games_items[3], xp_all_items[16], xp_items[48];
static menu_t xp_access_menu = { "", xp_access_items, 16 };
static menu_t xp_games_menu = { "", xp_games_items, 3 };
static menu_t xp_all_menu = { "", xp_all_items, 0 };
static menu_t xp_menu = { "", xp_items, 0 };

static menu_item_t winsample_items[MAX_SAMPLES];
static menu_t winsamples_menu = { "", winsample_items, 0 };
static menu_item_t win64sample_items[MAX_SAMPLES];
static menu_t win64samples_menu = { "", win64sample_items, 0 };

/* the programs in one folder: their menu items, numbered from nsamples on */
static int add_samples(const char *dir, menu_item_t *items, int icon)
{
    file_t *list[MAX_SAMPLES];
    int n = fs_list(dir, list, MAX_SAMPLES, false), count = 0;
    for (int i = 0; i < n && nsamples < MAX_SAMPLES; i++) {
        const char *base = fs_basename(list[i]->name), *dot = strrchr(base, '.');
        if (list[i]->dir || !dot || strcasecmp(dot, ".exe"))
            continue;
        strlcpy(sample_paths[nsamples], list[i]->name, FS_PATH_MAX);
        size_t len = MIN((size_t)(dot - base), (size_t)FS_NAME_MAX);
        memcpy(sample_names[nsamples], base, len);
        sample_names[nsamples][len] = 0;
        if (strstr(dir, "(x64)"))           /* the same programs built for x64 */
            strlcat(sample_names[nsamples], " (x64)", sizeof sample_names[nsamples]);
        items[count++] = (menu_item_t){ sample_names[nsamples], CMD_START_PROG + nsamples, NULL, icon, 0 };
        nsamples++;
    }
    if (!count)
        items[count++] = (menu_item_t){ "(Empty)", 0, NULL, ICON_NONE, MI_DISABLED };
    return count;
}

static void load_samples(void)
{
    nsamples = 0;
    samples_menu.count = add_samples(PROGRAMS_DIR, sample_items, ICON_APP);
    winsamples_menu.count = add_samples(WIN_PROGRAMS_DIR, winsample_items, ICON_EXE);
    static menu_item_t system_items[MAX_SAMPLES];   /* winver, systeminfo: found by searching */
    add_samples("Windows/System32", system_items, ICON_EXE);
    win64samples_menu.count = add_samples(WIN64_PROGRAMS_DIR, win64sample_items, ICON_EXE);
}

static const menu_t *xp_start_menu(void)
{
    load_samples();
    xp_games_items[0] = app_item("MINES.EXE");
    xp_games_items[1] = app_item("PATIENCE.EXE");
    xp_games_items[2] = app_item("REVERSI.EXE");
    int a = 0;
    xp_access_items[a++] = app_item("CALC.EXE");
    xp_access_items[a++] = app_item("CLOCK.EXE");
    xp_access_items[a++] = app_item("TERMINAL.EXE");
    xp_access_items[a++] = app_item("EXPLORER.EXE");
    xp_access_items[a++] = app_item("NOTEPAD.EXE");
    xp_access_items[a++] = app_item("PAINT.EXE");
    xp_access_items[a++] = app_item("SYSTEM.EXE");
    xp_access_items[a++] = app_item("WELCOME.EXE");
    static const char *const more[] = { "STICKY.EXE", "SNIP.EXE", "WORDPAD.EXE", "GADGETS.EXE", "IEXPLORE.EXE" };
    for (unsigned k = 0; k < ARRAY_SIZE(more); k++)
        if (app_find(more[k]) && a < 16)
            xp_access_items[a++] = app_item(more[k]);
    xp_access_menu.count = a;
    int n = 0;
    xp_all_items[n++] = (menu_item_t){ "Accessories", 0, &xp_access_menu, ICON_PROGRAMS, 0 };
    xp_all_items[n++] = (menu_item_t){ "Games", 0, &xp_games_menu, ICON_PROGRAMS, 0 };
    xp_all_items[n++] = (menu_item_t){ "RibOS Samples", 0, &samples_menu, ICON_PROGRAMS, 0 };
    xp_all_items[n++] = (menu_item_t){ "Windows Samples", 0, &winsamples_menu, ICON_PROGRAMS, 0 };
    xp_all_items[n++] = (menu_item_t){ "Windows Samples (x64)", 0, &win64samples_menu, ICON_PROGRAMS, 0 };
    xp_all_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
    if (app_find("IEXPLORE.EXE"))
        xp_all_items[n++] = app_item("IEXPLORE.EXE");
    xp_all_items[n++] = app_item("TERMINAL.EXE");
    xp_all_items[n++] = app_item("EXPLORER.EXE");
    xp_all_items[n++] = app_item("NETWORK.EXE");
    xp_all_items[n++] = app_item("HELP.EXE");
    xp_all_items[n++] = app_item("TASKMGR.EXE");
    xp_all_menu.count = n;

    n = 0;
    menu_item_t it = app_item("EXPLORER.EXE");
    it.label = "Explorer\nBrowse files and folders";
    it.flags = MI_PINNED;
    xp_items[n++] = it;
    it = app_item("TERMINAL.EXE");
    it.label = "Command Prompt\nType commands";
    it.flags = MI_PINNED;
    xp_items[n++] = it;
    xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
    xp_items[n++] = app_item("NOTEPAD.EXE");
    xp_items[n++] = app_item("PAINT.EXE");
    xp_items[n++] = app_item("PATIENCE.EXE");
    xp_items[n++] = app_item("CALC.EXE");
    for (int i = 0; i < nsamples && i < 2; i++)
        if (sample_items[i].cmd)
            xp_items[n++] = (menu_item_t){ sample_names[i], CMD_START_PROG + i, NULL, ICON_APP, 0 };
    xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
    xp_items[n++] = (menu_item_t){ "All Programs", 0, &xp_all_menu, ICON_NONE, MI_ALLPROG };
    xp_items[n++] = (menu_item_t){ "Documents", CMD_START_DOCS, NULL, ICON_DOCUMENTS, MI_RIGHT | MI_DEFAULT };
    xp_items[n++] = (menu_item_t){ "My Recent Documents", 0, &docs_menu, ICON_DOCUMENTS, MI_RIGHT | MI_DEFAULT };
    xp_items[n++] = (menu_item_t){ "Computer", CMD_START_COMPUTER, NULL, ICON_COMPUTER, MI_RIGHT | MI_DEFAULT };
    xp_items[n++] = (menu_item_t){ "Network", CMD_START_NETWORK, NULL, ICON_NETHOOD, MI_RIGHT | MI_DEFAULT };
    xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Control Panel", CMD_START_CONTROL, NULL, ICON_CONTROL, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Task Manager", CMD_START_TASKMGR, NULL, ICON_SYSTEM, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Help and Support", CMD_START_HELP, NULL, ICON_HELP, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Search", CMD_START_FIND, NULL, ICON_FIND, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Run...", CMD_START_RUN, NULL, ICON_RUN, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Log Off", CMD_START_LOGOFF, NULL, ICON_KEY, MI_FOOTER };
    xp_items[n++] = (menu_item_t){ "Turn Off Computer", CMD_START_SHUTDOWN, NULL, ICON_POWER, MI_FOOTER };
    xp_menu.count = n;
    return &xp_menu;
}

/* ---- the Aero look's Start menu (gui/startmenu.c draws it) --------------------------- */

static int add_app(menu_item_t *items, int n, const char *file, const char *label)
{
    const app_t *a = app_find(file);
    if (!a)
        return n;
    items[n] = app_item(file);
    if (label)
        items[n].label = label;
    return n + 1;
}

static bool matches(const char *text, const char *q)
{
    size_t n = strlen(q);
    for (const char *t = text; *t; t++)
        if ((t == text || t[-1] == ' ' || t[-1] == '/') && !strncasecmp(t, q, n))
            return true;
    return false;
}

static const menu_item_t ten_power_items[] = {
    { "Sign out", CMD_START_LOGOFF, NULL, ICON_KEY, 0 },
    { "Shut down", CMD_START_SHUTDOWN, NULL, ICON_POWER, 0 },
};
static const menu_t ten_power_menu = MENU("", ten_power_items);

static void aero_fill_menu(const char *q)
{
    load_samples();
    int n = 0;
    if (!q || !*q) {
        n = add_app(xp_items, n, "IEXPLORE.EXE", "Internet Explorer");
        n = add_app(xp_items, n, "TERMINAL.EXE", NULL);
        if (n)
            xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
        n = add_app(xp_items, n, "STICKY.EXE", NULL);
        n = add_app(xp_items, n, "SNIP.EXE", NULL);
        n = add_app(xp_items, n, "PAINT.EXE", NULL);
        n = add_app(xp_items, n, "CALC.EXE", NULL);
        n = add_app(xp_items, n, "WORDPAD.EXE", NULL);
        n = add_app(xp_items, n, "PATIENCE.EXE", NULL);
        n = add_app(xp_items, n, "NOTEPAD.EXE", NULL);
    } else {
        /* programs whose name, file or description has a word starting with what was typed */
        /* names first: "calendar" should find Calendar before Gadgets (which has one) */
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < app_count && n < 9; i++) {
                const app_t *a = &app_table[i];
                char file[16];
                strlcpy(file, a->file, sizeof file);
                char *dot = strchr(file, '.');
                if (dot)
                    *dot = 0;
                bool by_name = matches(a->name, q) || !strncasecmp(file, q, strlen(q));
                if (pass == 0 ? by_name : !by_name && matches(a->description, q))
                    xp_items[n++] = app_item(a->file);
            }
        for (int i = 0; i < nsamples && n < 9; i++)
            if (matches(sample_names[i], q))
                xp_items[n++] = (menu_item_t){ sample_names[i], CMD_START_PROG + i, NULL,
                                               strstr(sample_paths[i], "Windows") ? ICON_EXE : ICON_APP, 0 };
        for (int i = 0; i < nrecent && n < 9; i++)
            if (matches(fs_basename(recent[i]), q))
                xp_items[n++] = (menu_item_t){ fs_basename(recent[i]), CMD_START_DOC + i, NULL, app_file_icon(recent[i]), 0 };
        if (!n)
            xp_items[n++] = (menu_item_t){ "No items match your search.", 0, NULL, ICON_NONE, MI_DISABLED };
    }
    xp_items[n++] = (menu_item_t){ "All Programs", 0, &xp_all_menu, ICON_NONE, MI_ALLPROG };
    xp_items[n++] = (menu_item_t){ current_user_name(), CMD_START_USER, NULL, ICON_DOCUMENTS, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Documents", CMD_START_DOCS, NULL, ICON_DOCUMENTS, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Pictures", CMD_START_PICTURES, NULL, ICON_PICTURES, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Music", CMD_START_MUSIC, NULL, ICON_MUSIC, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Games", 0, &xp_games_menu, ICON_GAMES, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Recent Items", 0, &docs_menu, ICON_DOCUMENTS, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Computer", CMD_START_COMPUTER, NULL, ICON_COMPUTER, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Control Panel", CMD_START_CONTROL, NULL, ICON_CONTROL, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Network", CMD_START_NETWORK, NULL, ICON_NETHOOD, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Help and Support", CMD_START_HELP, NULL, ICON_HELP, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Run...", CMD_START_RUN, NULL, ICON_RUN, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Shut down", CMD_START_SHUTDOWN, NULL, ICON_POWER, MI_FOOTER };
    xp_items[n++] = (menu_item_t){ "Log off", CMD_START_LOGOFF, NULL, ICON_KEY, MI_FOOTER };
    xp_menu.count = n;
}

/* RibOS 10: a list of programs, tiles in two groups, and a rail of places
 * down the left edge; typing shows what matches instead */
static void ten_fill_menu(const char *q)
{
    aero_fill_menu(q);
    int n = 0;
    menu_item_t keep[48];
    int nk = 0;
    for (int i = 0; i < xp_menu.count; i++)        /* the list part of the Aero menu */
        if (!(xp_items[i].flags & (MI_RIGHT | MI_FOOTER | MI_ALLPROG)) && strcmp(xp_items[i].label, "-"))
            keep[nk++] = xp_items[i];
    if (!q || !*q) {
        nk = 0;
        static const char *const list[] = { "EXPLORER.EXE", "TERMINAL.EXE", "IEXPLORE.EXE", "NOTEPAD.EXE",
                                            "WORDPAD.EXE", "PAINT.EXE", "CALC.EXE", "SNIP.EXE", "TASKMGR.EXE" };
        for (unsigned k = 0; k < ARRAY_SIZE(list); k++)
            nk = add_app(keep, nk, list[k], NULL);
    }
    for (int i = 0; i < nk; i++)
        xp_items[n++] = keep[i];
    xp_items[n++] = (menu_item_t){ "All apps", 0, &xp_all_menu, ICON_PROGRAMS, MI_ALLPROG };
    if (!q || !*q) {
        static const struct { const char *group, *files[6]; } groups[2] = {
            { "Get things done", { "IEXPLORE.EXE", "EXPLORER.EXE", "WORDPAD.EXE", "STICKY.EXE", "CALC.EXE", "CONTROL.EXE" } },
            { "Play and explore", { "PATIENCE.EXE", "MINES.EXE", "REVERSI.EXE", "PAINT.EXE", "HELP.EXE", "GADGETS.EXE" } },
        };
        for (int g = 0; g < 2; g++) {
            xp_items[n++] = (menu_item_t){ groups[g].group, 0, NULL, ICON_NONE, MI_GROUP | MI_DISABLED };
            for (int k = 0; k < 6; k++) {
                int before = n;
                n = add_app(xp_items, n, groups[g].files[k], NULL);
                if (n > before)
                    xp_items[n - 1].flags |= MI_TILE;
            }
        }
    }
    xp_items[n++] = (menu_item_t){ current_user_name(), CMD_START_USER, NULL, ICON_USERS, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Documents", CMD_START_DOCS, NULL, ICON_DOCUMENTS, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Pictures", CMD_START_PICTURES, NULL, ICON_PICTURES, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Settings", CMD_START_CONTROL, NULL, ICON_CONTROL, MI_RIGHT };
    xp_items[n++] = (menu_item_t){ "Power", 0, &ten_power_menu, ICON_POWER, MI_FOOTER };
    xp_menu.count = n;
}

const menu_t *shell_start_search(const char *q)
{
    if (theme.ten) {
        ten_fill_menu(q);
        return &xp_menu;
    }
    aero_fill_menu(q);
    return &xp_menu;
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
    if (theme.aero) {
        xp_start_menu();                    /* for All Programs and its submenus */
        start_search_clear();
        if (theme.ten)
            ten_fill_menu("");
        else
            aero_fill_menu("");
        return &xp_menu;
    }
    if (theme.xp)
        return xp_start_menu();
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
    char prog[FS_PATH_MAX];
    if (proc_find(s, "", prog) && proc_check(prog) == PROG_OK) {
        proc_spawn(prog, arg, NULL);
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
    if (cmd >= CMD_START_PROG && cmd < CMD_START_PROG + nsamples) {
        proc_spawn(sample_paths[cmd - CMD_START_PROG], NULL, NULL);
        return;
    }
    switch (cmd) {
    case CMD_START_LOGOFF:    if (theme.aero) wm_log_off(); else wm_log_off_dialog(); break;
    case CMD_START_DOCS:
    case CMD_START_USER:      explorer_open("Documents"); break;
    case CMD_START_PICTURES:  fs_mkdir("Documents/Pictures"); explorer_open("Documents/Pictures"); break;
    case CMD_START_MUSIC:     fs_mkdir("Documents/Music"); explorer_open("Documents/Music"); break;
    case CMD_START_COMPUTER:  app_run("EXPLORER.EXE", "Computer"); break;
    case CMD_START_NETWORK:   app_run("NETWORK.EXE", NULL); break;
    case CMD_START_TASKMGR:   app_run("TASKMGR.EXE", NULL); break;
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
    case CMD_TASKBAR_TASKMGR: app_run("TASKMGR.EXE", NULL); break;
    default:
        if (cmd >= CMD_DESK_ARRANGE && cmd < CMD_SHELL_LAST)
            desktop_command(cmd);
        break;
    }
}
