/* RibOS - Explorer: folder windows, and the two-pane view with the folder
 * tree. It also shows the special places: Computer (the drives), Control
 * Panel (the settings pages) and the Trash. */
#include "apps.h"
#include "fs.h"
#include "drivers.h"

#define MAX_ITEMS FS_MAX_FILES
#define MAX_TREE  64
#define TB_H      30
#define SB_H      20
#define TREE_W    180
#define LARGE_W   78
#define LARGE_H   70
#define SMALL_W   150
#define ROW_H     18
#define HEADER_H  18

#define COMPUTER "::Computer"
#define CONTROL  "::Control Panel"

enum { V_LARGE, V_SMALL, V_LIST, V_DETAILS };
enum { K_FILE, K_DIR, K_DRIVE, K_CDROM, K_APPLET };

enum {
    CMD_OPEN = 1, CMD_EXPLORE, CMD_NEW_FOLDER, CMD_NEW_TEXT, CMD_DELETE, CMD_RENAME, CMD_PROPERTIES,
    CMD_RESTORE, CMD_EMPTY, CMD_CLOSE, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_SELECT_ALL, CMD_TOOLBAR,
    CMD_STATUSBAR, CMD_LARGE, CMD_SMALL, CMD_LIST, CMD_DETAILS, CMD_REFRESH_VIEW, CMD_UP, CMD_ABOUT,
    CMD_BACK = 40, CMD_FORWARD, CMD_GO, CMD_APP,
};

#define TASK_W 176          /* the XP look's task pane */
#define HIST 8

static const menu_item_t new_items[] = {
    { "Folder", CMD_NEW_FOLDER, NULL, ICON_FOLDER, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Text Document", CMD_NEW_TEXT, NULL, ICON_FILE, 0 },
};
static const menu_t new_menu = MENU("", new_items);
static const menu_item_t file_items[] = {
    { "Open\tEnter", CMD_OPEN, NULL, ICON_NONE, MI_DEFAULT },
    { "Explore", CMD_EXPLORE, NULL, ICON_NONE, 0 },
    { "New", 0, &new_menu, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Restore", CMD_RESTORE, NULL, ICON_NONE, 0 },
    { "Empty Trash", CMD_EMPTY, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Delete\tDel", CMD_DELETE, NULL, ICON_NONE, 0 },
    { "Rename\tF2", CMD_RENAME, NULL, ICON_NONE, 0 },
    { "Properties", CMD_PROPERTIES, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Close", CMD_CLOSE, NULL, ICON_NONE, 0 },
};
static const menu_item_t edit_items[] = {
    { "Cut\tCtrl+X", CMD_CUT, NULL, ICON_NONE, 0 },
    { "Copy\tCtrl+C", CMD_COPY, NULL, ICON_NONE, 0 },
    { "Paste\tCtrl+V", CMD_PASTE, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Select All\tCtrl+A", CMD_SELECT_ALL, NULL, ICON_NONE, 0 },
};
static const menu_item_t view_items[] = {
    { "Toolbar", CMD_TOOLBAR, NULL, ICON_NONE, 0 },
    { "Status Bar", CMD_STATUSBAR, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Large Icons", CMD_LARGE, NULL, ICON_NONE, MI_RADIO },
    { "Small Icons", CMD_SMALL, NULL, ICON_NONE, MI_RADIO },
    { "List", CMD_LIST, NULL, ICON_NONE, MI_RADIO },
    { "Details", CMD_DETAILS, NULL, ICON_NONE, MI_RADIO },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Up One Level\tBackspace", CMD_UP, NULL, ICON_NONE, 0 },
    { "Refresh\tF5", CMD_REFRESH_VIEW, NULL, ICON_NONE, 0 },
};
static const menu_item_t help_items[] = {
    { "Help Topics", CMD_ABOUT + 1, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "About RibOS", CMD_ABOUT, NULL, ICON_NONE, 0 },
};
static const menu_t menus[] = {
    MENU("File", file_items), MENU("Edit", edit_items), MENU("View", view_items), MENU("Help", help_items),
};

typedef struct {
    char name[FS_NAME_MAX + 1];
    char path[FS_PATH_MAX];
    char where[FS_PATH_MAX];        /* the Trash: where it came from */
    int kind, icon;
    uint32_t size, mtime;
} item_t;

typedef struct {
    char path[FS_PATH_MAX];
    char label[FS_NAME_MAX + 1];
    int depth, icon;
} node_t;

typedef struct {
    char path[FS_PATH_MAX];
    bool explore;
    int view;
    bool toolbar, statusbar;
    item_t items[MAX_ITEMS];
    bool sel[MAX_ITEMS];
    int n, focus, scroll;
    node_t tree[MAX_TREE];
    int ntree, tree_scroll;
    int tool_down;                  /* toolbar button held, -1 none */
    char back[HIST][FS_PATH_MAX], fwd[HIST][FS_PATH_MAX];
    int nback, nfwd;
    struct { int x, y, w, h, cmd; char arg[FS_PATH_MAX]; } links[12];
    int nlinks;
    int sb_drag;                    /* dragging the scroll bar thumb */
} ex_t;

/* the clipboard of Cut and Copy */
static char clip[16][FS_PATH_MAX];
static int nclip;
static bool clip_cut;

static bool is_trash(ex_t *e) { return !strcasecmp(e->path, FS_TRASH); }
static bool is_special(ex_t *e) { return !strncmp(e->path, "::", 2) || is_trash(e); }

static void place_name(const char *path, char *out, size_t n)
{
    if (!strcmp(path, COMPUTER)) strlcpy(out, "Computer", n);
    else if (!strcmp(path, CONTROL)) strlcpy(out, "Control Panel", n);
    else if (!strcasecmp(path, FS_TRASH)) strlcpy(out, "Trash", n);
    else if (!path[0]) strlcpy(out, "RibOS (C:)", n);
    else strlcpy(out, fs_basename(path), n);
}

static int place_icon(const char *path)
{
    if (!strcmp(path, COMPUTER)) return ICON_COMPUTER;
    if (!strcmp(path, CONTROL)) return ICON_CONTROL;
    if (!strcasecmp(path, FS_TRASH)) return fs_trash_count() ? ICON_TRASH_FULL : ICON_TRASH;
    if (!path[0]) return ICON_DRIVE;
    return ICON_FOLDER_OPEN;
}

/* ---- loading ------------------------------------------------------------------ */

static item_t *add(ex_t *e, const char *name, const char *path, int kind, int icon)
{
    if (e->n >= MAX_ITEMS)
        return NULL;
    item_t *it = &e->items[e->n];
    memset(it, 0, sizeof *it);
    strlcpy(it->name, name, sizeof it->name);
    strlcpy(it->path, path, sizeof it->path);
    it->kind = kind;
    it->icon = icon;
    e->sel[e->n] = false;
    e->n++;
    return it;
}

static bool has_cdrom(void)
{
    for (int i = 0; i < block_count(); i++)
        if (block_get(i)->readonly)
            return true;
    return false;
}

static void build_tree(ex_t *e);

static void load(ex_t *e)
{
    e->n = 0;
    if (!strcmp(e->path, COMPUTER)) {
        add(e, "RibOS (C:)", "", K_DRIVE, ICON_DRIVE);
        if (has_cdrom())
            add(e, "CD-ROM (D:)", "", K_CDROM, ICON_CDROM);
        add(e, "Control Panel", CONTROL, K_DIR, ICON_CONTROL);
    } else if (!strcmp(e->path, CONTROL)) {
        add(e, "Date/Time", "Date/Time", K_APPLET, ICON_DATETIME);
        add(e, "Display", "Display", K_APPLET, ICON_DESKTOP);
        add(e, "Mouse", "Mouse", K_APPLET, ICON_MOUSE);
        add(e, "Network", "NETWORK.EXE", K_APPLET, ICON_NETWORK);
        add(e, "System", "SYSTEM.EXE", K_APPLET, ICON_SYSTEM);
        add(e, "Taskbar", "Taskbar", K_APPLET, ICON_TASKBAR);
        add(e, "User Accounts", "User Accounts", K_APPLET, ICON_USERS);
    } else {
        file_t *list[MAX_ITEMS];
        int n = fs_list(e->path, list, MAX_ITEMS, is_trash(e));
        for (int i = 0; i < n; i++) {
            file_t *f = list[i];
            char name[FS_PATH_MAX];
            if (is_trash(e)) {
                fs_trash_origin(f->name, name);
            } else {
                strlcpy(name, f->name, sizeof name);
            }
            item_t *it = add(e, fs_basename(name), f->name, f->dir ? K_DIR : K_FILE,
                             f->dir ? ICON_FOLDER : app_file_icon(f->name));
            if (!it)
                break;
            it->size = f->dir ? 0 : f->size;
            it->mtime = f->mtime;
            if (is_trash(e)) {
                char dir[FS_PATH_MAX];
                fs_dirname(name, dir);
                fs_display_path(dir, it->where, sizeof it->where);
            }
        }
    }
    e->focus = e->n ? 0 : -1;
    e->scroll = 0;
    if (e->explore)
        build_tree(e);
}

static void tree_add(ex_t *e, const char *path, const char *label, int depth, int icon)
{
    if (e->ntree >= MAX_TREE)
        return;
    node_t *t = &e->tree[e->ntree++];
    strlcpy(t->path, path, sizeof t->path);
    strlcpy(t->label, label, sizeof t->label);
    t->depth = depth;
    t->icon = icon;
}

static void tree_folders(ex_t *e, const char *dir, int depth)
{
    file_t *list[MAX_ITEMS];
    int n = fs_list(dir, list, MAX_ITEMS, false);
    for (int i = 0; i < n; i++) {
        if (!list[i]->dir)
            continue;
        bool open = !strcasecmp(e->path, list[i]->name);
        tree_add(e, list[i]->name, fs_basename(list[i]->name), depth, open ? ICON_FOLDER_OPEN : ICON_FOLDER);
        tree_folders(e, list[i]->name, depth + 1);
    }
}

static void build_tree(ex_t *e)
{
    e->ntree = 0;
    tree_add(e, COMPUTER, "Computer", 0, ICON_COMPUTER);
    tree_add(e, "", "RibOS (C:)", 1, ICON_DRIVE);
    tree_folders(e, "", 2);
    tree_add(e, CONTROL, "Control Panel", 1, ICON_CONTROL);
    tree_add(e, FS_TRASH, "Trash", 0, fs_trash_count() ? ICON_TRASH_FULL : ICON_TRASH);
}

static void retitle(window_t *w)
{
    ex_t *e = w->data;
    char name[FS_NAME_MAX + 16], title[80];
    place_name(e->path, name, sizeof name);
    if (e->explore)
        ksnprintf(title, sizeof title, "Exploring - %s", name);
    else
        strlcpy(title, name, sizeof title);
    wm_set_title(w, title);
    w->icon = e->explore ? ICON_EXPLORER : place_icon(e->path);
}

static void push_hist(char (*stack)[FS_PATH_MAX], int *n, const char *path)
{
    if (*n == HIST) {
        memmove(stack[0], stack[1], (HIST - 1) * FS_PATH_MAX);
        (*n)--;
    }
    strlcpy(stack[(*n)++], path, FS_PATH_MAX);
}

static void go_to(window_t *w, const char *path)
{
    ex_t *e = w->data;
    strlcpy(e->path, path, sizeof e->path);
    load(e);
    retitle(w);
    wm_invalidate();
}

static void go(window_t *w, const char *path)
{
    ex_t *e = w->data;
    if (strcasecmp(e->path, path)) {
        push_hist(e->back, &e->nback, e->path);
        e->nfwd = 0;
    }
    strlcpy(e->path, path, sizeof e->path);
    load(e);
    retitle(w);
    wm_invalidate();
}

/* ---- geometry ----------------------------------------------------------------- */

static void pane(window_t *w, int *x, int *y, int *pw, int *ph)
{
    ex_t *e = w->data;
    *x = e->explore ? TREE_W + 4 : theme.xp ? TASK_W : 0;
    *y = e->toolbar ? TB_H : 0;
    *pw = w->cw - *x;
    *ph = w->ch - *y - (e->statusbar ? SB_H : 0);
}

/* the inside of the pane, less the scroll bar */
static void view_rect(window_t *w, int *x, int *y, int *vw, int *vh)
{
    int px, py, pw, ph;
    pane(w, &px, &py, &pw, &ph);
    *x = px + 2;
    *y = py + 2;
    *vw = pw - 4 - SCROLLBAR_W;
    *vh = ph - 4;
}

static int columns(window_t *w)
{
    ex_t *e = w->data;
    int x, y, vw, vh;
    view_rect(w, &x, &y, &vw, &vh);
    if (e->view == V_LARGE)
        return MAX(vw / LARGE_W, 1);
    if (e->view == V_SMALL)
        return MAX(vw / SMALL_W, 1);
    return 1;
}

/* where item i sits inside the scrolled content */
static void item_rect(window_t *w, int i, int *x, int *y, int *iw, int *ih)
{
    ex_t *e = w->data;
    int cols = columns(w);
    switch (e->view) {
    case V_LARGE:
        *x = (i % cols) * LARGE_W;
        *y = (i / cols) * LARGE_H + 4;
        *iw = LARGE_W;
        *ih = LARGE_H;
        break;
    case V_SMALL:
        *x = (i % cols) * SMALL_W + 2;
        *y = (i / cols) * ROW_H + 2;
        *iw = SMALL_W;
        *ih = ROW_H;
        break;
    default:
        *x = 2;
        *y = i * ROW_H + 2 + (e->view == V_DETAILS ? HEADER_H : 0);
        *iw = e->view == V_DETAILS ? 520 : SMALL_W + 60;
        *ih = ROW_H;
        break;
    }
}

static int content_h(window_t *w)
{
    ex_t *e = w->data;
    if (!e->n)
        return 0;
    int x, y, iw, ih;
    item_rect(w, e->n - 1, &x, &y, &iw, &ih);
    return y + ih + 4;
}

static int name_w(const item_t *it, int max)
{
    return MIN(gfx_text_width(it->name), max);
}

static int item_at(window_t *w, int mx, int my)
{
    ex_t *e = w->data;
    int vx, vy, vw, vh;
    view_rect(w, &vx, &vy, &vw, &vh);
    if (!ui_hit(mx, my, vx, vy, vw, vh))
        return -2;
    int cx = mx - vx, cy = my - vy + e->scroll;
    for (int i = 0; i < e->n; i++) {
        int x, y, iw, ih;
        item_rect(w, i, &x, &y, &iw, &ih);
        if (e->view == V_LARGE) {
            int lw = name_w(&e->items[i], LARGE_W - 6);
            if (ui_hit(cx, cy, x + (LARGE_W - 32) / 2, y, 32, 34) ||
                ui_hit(cx, cy, x + (LARGE_W - lw) / 2 - 2, y + 34, lw + 4, 30))
                return i;
        } else if (ui_hit(cx, cy, x, y, e->view == V_DETAILS ? 200 : 20 + name_w(&e->items[i], iw - 24) + 4, ih)) {
            return i;
        }
    }
    return -1;
}

/* ---- drawing ------------------------------------------------------------------- */

enum { T_BACK, T_FWD, T_UP, T_CUT, T_COPY, T_PASTE, T_DELETE, T_PROPS, T_LARGE, T_SMALL, T_LIST, T_DETAILS, T_COUNT };
static const int tool_cmd[T_COUNT] = { CMD_BACK, CMD_FORWARD, CMD_UP, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_DELETE,
                                       CMD_PROPERTIES, CMD_LARGE, CMD_SMALL, CMD_LIST, CMD_DETAILS };

static int tool_x(int i)
{
    int x = 4;
    if (i >= T_UP) x += 6;
    if (i >= T_CUT) x += 8;
    if (i >= T_DELETE) x += 8;
    if (i >= T_LARGE) x += 8;
    return x + i * 24;
}

#define PLACE_X (tool_x(T_DETAILS) + 32)

static void tool_glyph(int i, int x, int y, bool enabled)
{
    uint32_t k = COL_BLACK;
    switch (i) {
    case T_BACK:
    case T_FWD: {                       /* a round green arrow */
        uint32_t c = enabled ? 0x2E9A2E : 0xB8B8B0;
        gfx_fill_circle(x + 8, y + 8, 8, c);
        gfx_circle(x + 8, y + 8, 8, enabled ? 0x1E6A1E : 0x989890);
        for (int j = 0; j < 5; j++) {
            int cx = i == T_BACK ? x + 4 + j : x + 12 - j;
            gfx_vline(cx, y + 8 - j, 2 * j + 1, COL_WHITE);
        }
        gfx_fill(i == T_BACK ? x + 8 : x + 3, y + 7, 6, 3, COL_WHITE);
        break;
    }
    case T_UP:
        icon_draw_small(ICON_FOLDER, x, y);
        ui_arrow(x + 8, y + 5, 0, k);
        gfx_fill(x + 7, y + 6, 3, 6, k);
        break;
    case T_CUT:                         /* scissors */
        gfx_circle(x + 5, y + 12, 2, k);
        gfx_circle(x + 11, y + 12, 2, k);
        gfx_line(x + 6, y + 10, x + 10, y + 2, k);
        gfx_line(x + 10, y + 10, x + 6, y + 2, k);
        break;
    case T_COPY:
        gfx_fill(x + 2, y + 2, 8, 10, COL_WHITE), gfx_rect(x + 2, y + 2, 8, 10, k);
        gfx_fill(x + 6, y + 5, 8, 10, COL_WHITE), gfx_rect(x + 6, y + 5, 8, 10, k);
        break;
    case T_PASTE:                       /* a clipboard */
        gfx_fill(x + 2, y + 3, 11, 12, COL_BROWN), gfx_rect(x + 2, y + 3, 11, 12, k);
        gfx_fill(x + 5, y + 1, 5, 3, COL_SILVER), gfx_rect(x + 5, y + 1, 5, 3, k);
        gfx_fill(x + 7, y + 7, 8, 9, COL_WHITE), gfx_rect(x + 7, y + 7, 8, 9, k);
        break;
    case T_DELETE:
        for (int j = 0; j < 9; j++) {
            gfx_fill(x + 3 + j, y + 3 + j, 2, 1, COL_RED);
            gfx_fill(x + 12 - j, y + 3 + j, 2, 1, COL_RED);
        }
        break;
    case T_PROPS:
        gfx_fill(x + 2, y + 2, 12, 12, COL_WHITE), gfx_rect(x + 2, y + 2, 12, 12, k);
        gfx_fill(x + 3, y + 3, 10, 2, COL_NAVY);
        gfx_hline(x + 4, y + 7, 7, k), gfx_hline(x + 4, y + 9, 7, k), gfx_hline(x + 4, y + 11, 5, k);
        break;
    case T_LARGE:
        for (int j = 0; j < 4; j++)
            gfx_fill(x + 2 + (j % 2) * 7, y + 2 + (j / 2) * 7, 5, 5, COL_NAVY);
        break;
    case T_SMALL:
        for (int j = 0; j < 6; j++)
            gfx_fill(x + 2 + (j % 2) * 7, y + 3 + (j / 2) * 4, 2, 2, COL_NAVY), gfx_hline(x + 5 + (j % 2) * 7, y + 4 + (j / 2) * 4, 3, k);
        break;
    case T_LIST:
        for (int j = 0; j < 4; j++)
            gfx_fill(x + 2, y + 2 + j * 3, 2, 2, COL_NAVY), gfx_hline(x + 5, y + 3 + j * 3, 8, k);
        break;
    case T_DETAILS:
        for (int j = 0; j < 4; j++)
            gfx_fill(x + 1, y + 2 + j * 3, 2, 2, COL_NAVY), gfx_hline(x + 4, y + 3 + j * 3, 4, k),
                gfx_hline(x + 10, y + 3 + j * 3, 4, k);
        break;
    }
}

static void draw_toolbar(window_t *w)
{
    ex_t *e = w->data;
    ui_etched_hline(0, 0, w->cw);
    ui_etched_hline(0, TB_H - 2, w->cw);
    /* the place box, with the whole path */
    char name[FS_PATH_MAX + 16];
    if (is_special(e) || !e->path[0])
        place_name(e->path, name, sizeof name);
    else
        fs_display_path(e->path, name, sizeof name);
    int bw = w->cw - PLACE_X - 6;
    if (bw > 80) {
        gfx_text(PLACE_X, 7, "Address", theme.shadow, COL_NONE);
        int bx = PLACE_X + 50;
        bw -= 50;
        ui_sunken(bx, 4, bw, 22, theme.window);
        icon_draw_small(place_icon(e->path), bx + 4, 7);
        gfx_set_view(w->cx + bx + 24, w->cy + 4, bw - 28, 22);
        gfx_text_ellipsis(0, 3, bw - 28, name, false, theme.window_text);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
    for (int i = 0; i < T_COUNT; i++) {
        int x = tool_x(i);
        if (x + 23 > w->cw)
            break;
        bool down = (i == T_LARGE && e->view == V_LARGE) || (i == T_SMALL && e->view == V_SMALL) ||
                    (i == T_LIST && e->view == V_LIST) || (i == T_DETAILS && e->view == V_DETAILS);
        ui_tool_button(x, 4, 23, 22, ICON_NONE, e->tool_down == i, down);
        int off = (e->tool_down == i || down) ? 1 : 0;
        bool enabled = i == T_BACK ? e->nback > 0 : i == T_FWD ? e->nfwd > 0 : true;
        tool_glyph(i, x + 3 + off, 7 + off, enabled);
    }
}

static void draw_tree(window_t *w)
{
    ex_t *e = w->data;
    int y0 = e->toolbar ? TB_H : 0, h = w->ch - y0 - (e->statusbar ? SB_H : 0);
    ui_sunken(0, y0, TREE_W, h, theme.window);
    gfx_set_view(w->cx + 2, w->cy + y0 + 2, TREE_W - 4, h - 4);
    for (int i = 0; i < e->ntree; i++) {
        node_t *t = &e->tree[i];
        int x = 4 + t->depth * 18, y = 2 + i * ROW_H - e->tree_scroll;
        if (t->depth) {                         /* dotted lines to the parent */
            for (int k = 0; k < 9; k += 2)
                gfx_pixel(x - 10 + k, y + 8, theme.shadow);
            for (int k = -10; k < 8; k += 2)
                gfx_pixel(x - 10, y + k, theme.shadow);
        }
        icon_draw_small(t->icon, x, y);
        bool cur = !strcasecmp(t->path, e->path);
        int tw = gfx_text_width(t->label);
        if (cur)
            gfx_fill(x + 18, y, tw + 4, ROW_H - 1, theme.highlight);
        gfx_text(x + 20, y, t->label, cur ? theme.highlight_text : theme.window_text, COL_NONE);
    }
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
}

static void draw_status(window_t *w)
{
    ex_t *e = w->data;
    int y = w->ch - SB_H + 2;
    int nsel = 0;
    uint32_t bytes = 0, all = 0;
    for (int i = 0; i < e->n; i++) {
        all += e->items[i].size;
        if (e->sel[i])
            nsel++, bytes += e->items[i].size;
    }
    char left[64], right[48], size[32];
    if (nsel)
        ksnprintf(left, sizeof left, "%d object(s) selected", nsel);
    else
        ksnprintf(left, sizeof left, "%d object(s)", e->n);
    format_size(nsel ? bytes : all, size, sizeof size);
    if (!strcmp(e->path, COMPUTER) || !strcmp(e->path, CONTROL))
        right[0] = 0;
    else
        strlcpy(right, size, sizeof right);
    int split = MAX(w->cw - 160, 120);
    ui_bevel_thin(0, y, split - 2, SB_H - 2, false);
    ui_bevel_thin(split, y, w->cw - split, SB_H - 2, false);
    gfx_text(4, y + 1, left, theme.button_text, COL_NONE);
    gfx_text(split + 4, y + 1, right, theme.button_text, COL_NONE);
}

static void draw_items(window_t *w)
{
    ex_t *e = w->data;
    int px, py, pw, ph, vx, vy, vw, vh;
    pane(w, &px, &py, &pw, &ph);
    view_rect(w, &vx, &vy, &vw, &vh);
    ui_sunken(px, py, pw, ph, theme.window);
    ui_scrollbar(vx + vw, vy, vh, content_h(w), vh, e->scroll);
    gfx_set_view(w->cx + vx, w->cy + vy, vw, vh);
    if (e->view == V_DETAILS) {
        static const char *const heads[] = { "Name", "Size", "Type", "Modified" };
        const char *const *h = heads;
        static const char *const trash_heads[] = { "Name", "Size", "Original Location", "Deleted" };
        if (is_trash(e))
            h = trash_heads;
        int cx[5] = { 0, 200, 280, 420, 560 };
        for (int c = 0; c < 4; c++) {
            gfx_fill(cx[c], 0, cx[c + 1] - cx[c], HEADER_H, theme.face);
            ui_bevel_thin(cx[c], 0, cx[c + 1] - cx[c], HEADER_H, true);
            gfx_text(cx[c] + 5, 1, h[c], theme.button_text, COL_NONE);
        }
    }
    bool active = wm_focused() == w;
    for (int i = 0; i < e->n; i++) {
        item_t *it = &e->items[i];
        int x, y, iw, ih;
        item_rect(w, i, &x, &y, &iw, &ih);
        y -= e->scroll;
        if (y + ih < 0 || y > vh)
            continue;
        bool on = e->sel[i];
        bool cut = clip_cut && nclip && !is_special(e);
        if (cut)
            for (int c = 0; c < nclip && cut; c++)
                cut = strcasecmp(clip[c], it->path) != 0;
        if (e->view == V_LARGE) {
            icon_draw_ex(it->icon, x + (LARGE_W - 32) / 2, y, on);
            ui_icon_label(x + LARGE_W / 2, y + 36, LARGE_W - 6, it->name, on, theme.window_text, COL_NONE);
            if (i == e->focus && active && !on)
                ui_focus_rect(x + 2, y + 34, LARGE_W - 4, 16);
            continue;
        }
        icon_draw_small_ex(it->icon, x, y + 1, on);
        int max = e->view == V_DETAILS ? 176 : iw - 24;
        int tw = name_w(it, max);
        if (on)
            gfx_fill(x + 18, y, tw + 4, ih, theme.highlight);
        gfx_set_view(w->cx + vx + x + 20, w->cy + vy + y, max, ih);
        gfx_text_ellipsis(0, 1, max, it->name, false, on ? theme.highlight_text : theme.window_text);
        gfx_set_view(w->cx + vx, w->cy + vy, vw, vh);
        if (i == e->focus && active)
            ui_focus_rect(x + 18, y, tw + 4, ih);
        if (e->view == V_DETAILS) {
            char size[32], date[32];
            if (it->kind == K_FILE) {
                format_size(it->size, size, sizeof size);
                gfx_text(272 - gfx_text_width(size), y + 1, size, theme.window_text, COL_NONE);
            }
            const char *type = it->kind == K_DIR ? "File Folder" : it->kind == K_DRIVE ? "Local Disk"
                             : it->kind == K_CDROM ? "CD-ROM Disc" : it->kind == K_APPLET ? "Settings"
                             : app_file_type(it->path);
            gfx_text(285, y + 1, is_trash(e) ? it->where : type, theme.window_text, COL_NONE);
            if (it->mtime) {
                format_date(it->mtime, date, sizeof date);
                gfx_text(425, y + 1, date, theme.window_text, COL_NONE);
            }
        }
    }
    if (!e->n) {
        const char *empty = is_trash(e) ? "The Trash is empty." : "This folder is empty.";
        gfx_text(8, (e->view == V_DETAILS ? HEADER_H : 0) + 6, empty, theme.shadow, COL_NONE);
    }
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
}

/* ---- the XP look's task pane ------------------------------------------------- */

static int first_selected(ex_t *e);
static int selected_count(ex_t *e);
#define selected_count_pub selected_count

static void add_link(ex_t *e, int x, int y, int w, int cmd, const char *arg, int icon, const char *label)
{
    if (e->nlinks >= 12)
        return;
    icon_draw_small(icon, x, y);
    gfx_text(x + 20, y, label, theme.link, COL_NONE);
    e->links[e->nlinks].x = x;
    e->links[e->nlinks].y = y;
    e->links[e->nlinks].w = w;
    e->links[e->nlinks].h = 18;
    e->links[e->nlinks].cmd = cmd;
    strlcpy(e->links[e->nlinks].arg, arg ? arg : "", FS_PATH_MAX);
    e->nlinks++;
}

static int panel(int x, int y, int w, int lines, const char *title)
{
    int h = 26 + lines * 20 + 8;
    gfx_gradient(x, y, w, 24, COL_WHITE, color_mix(theme.pane_top, COL_WHITE, 120));
    gfx_fill(x, y + 24, w, h - 24, color_mix(theme.pane_top, COL_WHITE, 200));
    gfx_pixel(x, y, theme.pane_top);
    gfx_pixel(x + w - 1, y, theme.pane_top);
    gfx_text_bold(x + 10, y + 4, title, theme.link);
    return h;
}

static void draw_taskpane(window_t *w)
{
    ex_t *e = w->data;
    int y0 = e->toolbar ? TB_H : 0, h = w->ch - y0 - (e->statusbar ? SB_H : 0);
    gfx_gradient(0, y0, TASK_W, h, theme.pane_top, theme.pane_bottom);
    e->nlinks = 0;
    int x = 10, pw = TASK_W - 20, y = y0 + 10, n = selected_count_pub(e), i = first_selected(e);
    bool files = !is_special(e);
    if (is_trash(e)) {
        y += panel(x, y, pw, 2, "Trash Tasks") + 10;
        add_link(e, x + 10, y - 10 - 48, pw - 12, CMD_EMPTY, NULL, ICON_TRASH, "Empty the Trash");
        add_link(e, x + 10, y - 10 - 28, pw - 12, CMD_RESTORE, NULL, ICON_FOLDER, n ? "Restore this item" : "Restore items");
    } else if (!strcmp(e->path, COMPUTER) || !strcmp(e->path, CONTROL)) {
        y += panel(x, y, pw, 2, "System Tasks") + 10;
        add_link(e, x + 10, y - 10 - 48, pw - 12, CMD_APP, "SYSTEM.EXE", ICON_SYSTEM, "View system information");
        add_link(e, x + 10, y - 10 - 28, pw - 12, CMD_APP, "TASKMGR.EXE", ICON_SETTINGS, "See running programs");
    } else if (files) {
        int lines = n ? 3 : 2;
        y += panel(x, y, pw, lines, "File and Folder Tasks") + 10;
        int ly = y - 10 - 8 - lines * 20;
        if (n) {
            add_link(e, x + 10, ly, pw - 12, CMD_RENAME, NULL, ICON_FILE, n == 1 ? "Rename this item" : "Rename");
            add_link(e, x + 10, ly + 20, pw - 12, CMD_COPY, NULL, ICON_DOCUMENTS, "Copy this item");
            add_link(e, x + 10, ly + 40, pw - 12, CMD_DELETE, NULL, ICON_ERROR, "Delete this item");
        } else {
            add_link(e, x + 10, ly, pw - 12, CMD_NEW_FOLDER, NULL, ICON_FOLDER, "Make a new folder");
            add_link(e, x + 10, ly + 20, pw - 12, CMD_NEW_TEXT, NULL, ICON_FILE, "Make a text document");
        }
    }
    /* other places */
    static const struct { const char *path, *name; int icon; } places[] = {
        { "::Computer", "Computer", ICON_COMPUTER }, { "Documents", "Documents", ICON_DOCUMENTS },
        { "Desktop", "Desktop", ICON_DESKTOP }, { "$Trash", "Trash", ICON_TRASH },
        { "::Control Panel", "Control Panel", ICON_CONTROL },
    };
    int nplaces = 0;
    for (int k = 0; k < 5; k++)
        nplaces += strcasecmp(places[k].path, e->path) != 0;
    int top = y;
    y += panel(x, y, pw, MIN(nplaces, 4), "Other Places") + 10;
    int ly = top + 30, shown = 0;
    for (int k = 0; k < 5 && shown < 4; k++) {
        if (!strcasecmp(places[k].path, e->path))
            continue;
        add_link(e, x + 10, ly, pw - 12, CMD_GO, places[k].path, places[k].icon, places[k].name);
        ly += 20;
        shown++;
    }
    /* details */
    top = y;
    if (top + 90 < y0 + h) {
        panel(x, y, pw, 3, "Details");
        char line1[FS_NAME_MAX + 16], line2[64], line3[48];
        if (i >= 0) {
            item_t *it = &e->items[i];
            strlcpy(line1, it->name, sizeof line1);
            strlcpy(line2, it->kind == K_DIR ? "File Folder" : it->kind == K_FILE ? app_file_type(it->path) : "",
                    sizeof line2);
            if (it->kind == K_FILE)
                format_size(it->size, line3, sizeof line3);
            else
                line3[0] = 0;
        } else {
            place_name(e->path, line1, sizeof line1);
            ksnprintf(line2, sizeof line2, "%d item(s)", e->n);
            line3[0] = 0;
        }
        gfx_set_view(w->cx + x + 8, w->cy + top + 28, pw - 14, 64);
        gfx_text_ellipsis(0, 0, pw - 16, line1, true, COL_BLACK);
        gfx_text(0, 18, line2, COL_BLACK, COL_NONE);
        gfx_text(0, 36, line3, COL_BLACK, COL_NONE);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
}

static void paint(window_t *w)
{
    ex_t *e = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    if (e->toolbar)
        draw_toolbar(w);
    if (e->explore)
        draw_tree(w);
    else if (theme.xp)
        draw_taskpane(w);
    draw_items(w);
    if (e->statusbar)
        draw_status(w);
}

/* ---- actions ---------------------------------------------------------------------- */

static int selected_count(ex_t *e)
{
    int n = 0;
    for (int i = 0; i < e->n; i++)
        n += e->sel[i];
    return n;
}

static int first_selected(ex_t *e)
{
    for (int i = 0; i < e->n; i++)
        if (e->sel[i])
            return i;
    return -1;
}

static void select_only(ex_t *e, int i)
{
    for (int k = 0; k < e->n; k++)
        e->sel[k] = k == i;
    e->focus = i;
}

static void ensure_visible(window_t *w, int i)
{
    ex_t *e = w->data;
    int vx, vy, vw, vh, x, y, iw, ih;
    view_rect(w, &vx, &vy, &vw, &vh);
    item_rect(w, i, &x, &y, &iw, &ih);
    if (e->view == V_DETAILS && y - HEADER_H < e->scroll)
        e->scroll = MAX(y - HEADER_H, 0);
    else if (y < e->scroll)
        e->scroll = y;
    if (y + ih > e->scroll + vh)
        e->scroll = y + ih - vh;
}

static void open_item(window_t *w, int i, bool explore)
{
    ex_t *e = w->data;
    if (i < 0 || i >= e->n)
        return;
    item_t *it = &e->items[i];
    char path[FS_PATH_MAX];
    strlcpy(path, it->path, sizeof path);
    switch (it->kind) {
    case K_DRIVE:
    case K_DIR:
        if (is_trash(e)) {
            wm_message_icon("Trash", "To use this folder, restore it from the Trash first.", ICON_INFO);
            return;
        }
        if (explore && !e->explore)
            explorer_explore(path);
        else
            go(w, path);
        return;
    case K_CDROM:
        wm_message_icon("CD-ROM (D:)", "This is the disc RibOS started from. RibOS cannot read CD-ROM discs yet.",
                        ICON_INFO);
        return;
    case K_APPLET:
        if (strchr(path, '.'))
            app_run(path, NULL);
        else
            app_run("CONTROL.EXE", path);
        return;
    default:
        if (is_trash(e)) {
            wm_message_icon("Trash", "To open this file, restore it from the Trash first.", ICON_INFO);
            return;
        }
        app_open_file(path);
        return;
    }
}

static void up_level(window_t *w)
{
    ex_t *e = w->data;
    if (!strcmp(e->path, COMPUTER))
        return;
    if (!e->path[0] || !strcmp(e->path, CONTROL) || is_trash(e)) {
        go(w, COMPUTER);
        return;
    }
    char parent[FS_PATH_MAX];
    fs_dirname(e->path, parent);
    go(w, parent);
}

static window_t *pending_w;
static char pending_path[FS_PATH_MAX];

static void rename_done(void *ctx, bool ok, const char *text)
{
    window_t *w = ctx;
    if (!ok || !text[0])
        return;
    if (!fs_valid_name(text)) {
        wm_message_icon("Rename", "A file name cannot contain any of these characters:\n\\ / : * ? \" < > |",
                        ICON_ERROR);
        return;
    }
    char dir[FS_PATH_MAX], to[FS_PATH_MAX];
    fs_dirname(pending_path, dir);
    fs_join(dir, text, to);
    if (!fs_rename(pending_path, to))
        wm_message_icon("Rename", "There is already a file or folder with that name.", ICON_ERROR);
    files_changed();
    (void)w;
}

static void rename_selected(window_t *w)
{
    ex_t *e = w->data;
    int i = first_selected(e);
    if (i < 0 || is_special(e) || (e->items[i].kind != K_FILE && e->items[i].kind != K_DIR))
        return;
    strlcpy(pending_path, e->items[i].path, sizeof pending_path);
    wm_prompt("Rename", "New name:", e->items[i].name, rename_done, w);
}

static void delete_done(void *ctx, bool ok)
{
    window_t *w = ctx;
    if (!ok || pending_w != w || w->dead)
        return;
    ex_t *e = w->data;
    bool trash = is_trash(e);
    for (int i = 0; i < e->n; i++)
        if (e->sel[i])
            trash ? fs_delete(e->items[i].path) : fs_trash(e->items[i].path);
    files_changed();
}

static void delete_selected(window_t *w)
{
    ex_t *e = w->data;
    int n = selected_count(e), i = first_selected(e);
    if (!n || (is_special(e) && !is_trash(e)))
        return;
    char msg[200];
    if (is_trash(e) && n == 1)
        ksnprintf(msg, sizeof msg, "Are you sure you want to delete '%s' for good?", e->items[i].name);
    else if (is_trash(e))
        ksnprintf(msg, sizeof msg, "Are you sure you want to delete these %d items for good?", n);
    else if (n == 1)
        ksnprintf(msg, sizeof msg, "Are you sure you want to send '%s' to the Trash?", e->items[i].name);
    else
        ksnprintf(msg, sizeof msg, "Are you sure you want to send these %d items to the Trash?", n);
    pending_w = w;
    wm_confirm(n == 1 && e->items[i].kind == K_DIR ? "Confirm Folder Delete" : "Confirm File Delete", msg,
               delete_done, w);
}

static void restore_selected(window_t *w)
{
    ex_t *e = w->data;
    if (!is_trash(e))
        return;
    int failed = 0;
    for (int i = 0; i < e->n; i++)
        if (e->sel[i] && !fs_restore(e->items[i].path))
            failed++;
    files_changed();
    if (failed)
        wm_message_icon("Restore", "Something with the same name is already where an item came from.", ICON_WARNING);
}

static void empty_done(void *ctx, bool ok)
{
    (void)ctx;
    if (ok) {
        fs_empty_trash();
        files_changed();
    }
}

static void new_item(window_t *w, bool folder)
{
    ex_t *e = w->data;
    if (is_special(e))
        return;
    char name[FS_NAME_MAX + 1], path[FS_PATH_MAX];
    const char *base = folder ? "New Folder" : "New Text Document";
    for (int n = 1; n < 100; n++) {
        if (n == 1)
            ksnprintf(name, sizeof name, folder ? "%s" : "%s.txt", base);
        else
            ksnprintf(name, sizeof name, folder ? "%s (%d)" : "%s (%d).txt", base, n);
        fs_join(e->path, name, path);
        if (!fs_find(path))
            break;
    }
    if (folder ? !fs_mkdir(path) : !fs_write(path, "", 0)) {
        wm_message_icon("New", "The item could not be made: the disk is full.", ICON_ERROR);
        return;
    }
    files_changed();
    for (int i = 0; i < e->n; i++)
        if (!strcasecmp(e->items[i].path, path)) {
            select_only(e, i);
            ensure_visible(w, i);
        }
    rename_selected(w);
}

static void clip_take(window_t *w, bool cut)
{
    ex_t *e = w->data;
    if (is_special(e))
        return;
    nclip = 0;
    clip_cut = cut;
    for (int i = 0; i < e->n && nclip < 16; i++)
        if (e->sel[i])
            strlcpy(clip[nclip++], e->items[i].path, FS_PATH_MAX);
    wm_invalidate();
}

static void paste(window_t *w)
{
    ex_t *e = w->data;
    if (is_special(e) || !nclip)
        return;
    int failed = 0;
    for (int i = 0; i < nclip; i++) {
        char to[FS_PATH_MAX], name[FS_NAME_MAX + 16];
        const char *base = fs_basename(clip[i]);
        fs_join(e->path, base, to);
        if (!strcasecmp(to, clip[i])) {
            if (clip_cut)
                continue;
            ksnprintf(name, sizeof name, "Copy of %s", base);   /* pasting into the same folder */
            fs_join(e->path, name, to);
        }
        bool ok = clip_cut ? fs_rename(clip[i], to) : fs_copy(clip[i], to);
        failed += !ok;
    }
    if (clip_cut)
        nclip = 0;
    files_changed();
    if (failed)
        wm_message_icon("Paste", "Some items could not be moved or copied: an item with the same name is already "
                                 "there, or the disk is full.", ICON_WARNING);
}

static void properties(window_t *w)
{
    ex_t *e = w->data;
    int i = first_selected(e);
    char msg[400], size[32], where[FS_PATH_MAX + 8], date[32];
    if (i < 0) {                                /* the folder itself */
        if (!strcmp(e->path, COMPUTER)) {
            app_run("SYSTEM.EXE", NULL);
            return;
        }
        char name[FS_NAME_MAX + 16];
        place_name(e->path, name, sizeof name);
        format_size(is_special(e) ? 0 : fs_size(e->path), size, sizeof size);
        ksnprintf(msg, sizeof msg, "%s\nType: Folder\nContains: %d item(s)\nSize: %s", name, e->n, size);
        wm_message_icon("Properties", msg, place_icon(e->path));
        return;
    }
    item_t *it = &e->items[i];
    if (it->kind == K_DRIVE) {
        char used[32], free_s[32];
        format_size(fs_bytes_used(), used, sizeof used);
        format_size(fs_bytes_total() - fs_bytes_used(), free_s, sizeof free_s);
        ksnprintf(msg, sizeof msg, "RibOS (C:)\nType: Local Disk (RibFS)\nUsed space: %s\nFree space: %s\n%s", used,
                  free_s, fs_disk_status());
        wm_message_icon("Properties", msg, ICON_DRIVE);
        return;
    }
    if (it->kind == K_APPLET || it->kind == K_CDROM) {
        open_item(w, i, false);
        return;
    }
    format_size(fs_size(it->path), size, sizeof size);
    char dir[FS_PATH_MAX];
    fs_dirname(it->path, dir);
    fs_display_path(dir, where, sizeof where);
    format_date(it->mtime, date, sizeof date);
    ksnprintf(msg, sizeof msg, "%s\nType: %s\nLocation: %s\nSize: %s\nModified: %s", it->name,
              it->kind == K_DIR ? "File Folder" : app_file_type(it->path), is_trash(e) ? it->where : where, size, date);
    wm_message_icon("Properties", msg, it->icon);
}

static void command(window_t *w, int cmd)
{
    ex_t *e = w->data;
    switch (cmd) {
    case CMD_REFRESH:
    case CMD_REFRESH_VIEW: {
        int focus = e->focus, scroll = e->scroll;
        char keep[FS_PATH_MAX] = "";
        if (focus >= 0 && focus < e->n)
            strlcpy(keep, e->items[focus].path, sizeof keep);
        if (!is_special(e) && e->path[0] && !fs_is_dir(e->path))
            strlcpy(e->path, "", sizeof e->path);      /* the folder went away */
        load(e);
        retitle(w);
        e->scroll = MIN(scroll, MAX(content_h(w) - 10, 0));
        for (int i = 0; i < e->n; i++)
            if (keep[0] && !strcasecmp(e->items[i].path, keep))
                e->focus = i;
        break;
    }
    case CMD_OPEN:       open_item(w, e->focus >= 0 && e->sel[e->focus] ? e->focus : first_selected(e), false); break;
    case CMD_EXPLORE:    open_item(w, first_selected(e), true); break;
    case CMD_NEW_FOLDER: new_item(w, true); break;
    case CMD_NEW_TEXT:   new_item(w, false); break;
    case CMD_DELETE:     delete_selected(w); break;
    case CMD_RENAME:     rename_selected(w); break;
    case CMD_PROPERTIES: properties(w); break;
    case CMD_RESTORE:    restore_selected(w); break;
    case CMD_EMPTY:
        wm_confirm("Confirm Delete", "Are you sure you want to delete everything in the Trash?", empty_done, NULL);
        break;
    case CMD_CLOSE:      wm_close(w); break;
    case CMD_CUT:        clip_take(w, true); break;
    case CMD_COPY:       clip_take(w, false); break;
    case CMD_PASTE:      paste(w); break;
    case CMD_SELECT_ALL:
        for (int i = 0; i < e->n; i++)
            e->sel[i] = true;
        break;
    case CMD_TOOLBAR:    e->toolbar = !e->toolbar; break;
    case CMD_STATUSBAR:  e->statusbar = !e->statusbar; break;
    case CMD_LARGE:      e->view = V_LARGE, e->scroll = 0; break;
    case CMD_SMALL:      e->view = V_SMALL, e->scroll = 0; break;
    case CMD_LIST:       e->view = V_LIST, e->scroll = 0; break;
    case CMD_DETAILS:    e->view = V_DETAILS, e->scroll = 0; break;
    case CMD_UP:         up_level(w); break;
    case CMD_BACK:
        if (e->nback) {
            push_hist(e->fwd, &e->nfwd, e->path);
            go_to(w, e->back[--e->nback]);
        }
        break;
    case CMD_FORWARD:
        if (e->nfwd) {
            push_hist(e->back, &e->nback, e->path);
            go_to(w, e->fwd[--e->nfwd]);
        }
        break;
    case CMD_ABOUT:
        wm_message_icon("About RibOS", "RibOS " RIBOS_VERSION "\nA graphical operating system written from scratch: "
                                       "kernel, drivers, network and windows.", ICON_LOGO);
        break;
    case CMD_ABOUT + 1:  app_run("HELP.EXE", NULL); break;
    }
    wm_invalidate();
}

static int menu_flags(window_t *w, int cmd)
{
    ex_t *e = w->data;
    int n = selected_count(e);
    bool files = !is_special(e);
    switch (cmd) {
    case CMD_TOOLBAR:    return e->toolbar ? MI_CHECKED : 0;
    case CMD_STATUSBAR:  return e->statusbar ? MI_CHECKED : 0;
    case CMD_LARGE:      return e->view == V_LARGE ? MI_CHECKED : 0;
    case CMD_SMALL:      return e->view == V_SMALL ? MI_CHECKED : 0;
    case CMD_LIST:       return e->view == V_LIST ? MI_CHECKED : 0;
    case CMD_DETAILS:    return e->view == V_DETAILS ? MI_CHECKED : 0;
    case CMD_OPEN:       return n ? 0 : MI_DISABLED;
    case CMD_EXPLORE:    return n == 1 && (e->items[first_selected(e)].kind == K_DIR || e->items[first_selected(e)].kind == K_DRIVE) && !is_trash(e) ? 0 : MI_DISABLED;
    case CMD_NEW_FOLDER:
    case CMD_NEW_TEXT:   return files ? 0 : MI_DISABLED;
    case CMD_DELETE:     return n && (files || is_trash(e)) ? 0 : MI_DISABLED;
    case CMD_RENAME:     return n == 1 && files ? 0 : MI_DISABLED;
    case CMD_RESTORE:    return n && is_trash(e) ? 0 : MI_DISABLED;
    case CMD_EMPTY:      return is_trash(e) && e->n ? 0 : MI_DISABLED;
    case CMD_CUT:
    case CMD_COPY:       return n && files ? 0 : MI_DISABLED;
    case CMD_PASTE:      return nclip && files ? 0 : MI_DISABLED;
    case CMD_UP:         return strcmp(e->path, COMPUTER) ? 0 : MI_DISABLED;
    }
    return 0;
}

/* ---- input --------------------------------------------------------------------------- */

static menu_item_t ctx_items[12];
static menu_t ctx_menu = { "", ctx_items, 0 };

static void context_menu(window_t *w, int i, int sx, int sy)
{
    ex_t *e = w->data;
    int n = 0;
#define ADD(l, c, f) ctx_items[n++] = (menu_item_t){ l, c, NULL, ICON_NONE, f }
#define SUB(l, s) ctx_items[n++] = (menu_item_t){ l, 0, s, ICON_NONE, 0 }
    if (i >= 0) {
        if (is_trash(e)) {
            ADD("Restore", CMD_RESTORE, MI_DEFAULT);
            ADD("-", 0, 0);
            ADD("Delete", CMD_DELETE, 0);
        } else {
            ADD("Open", CMD_OPEN, MI_DEFAULT);
            if (e->items[i].kind == K_DIR || e->items[i].kind == K_DRIVE)
                ADD("Explore", CMD_EXPLORE, 0);
            if (!is_special(e)) {
                ADD("-", 0, 0);
                ADD("Cut", CMD_CUT, 0);
                ADD("Copy", CMD_COPY, 0);
                ADD("-", 0, 0);
                ADD("Delete", CMD_DELETE, 0);
                ADD("Rename", CMD_RENAME, 0);
            }
        }
        ADD("-", 0, 0);
        ADD("Properties", CMD_PROPERTIES, 0);
    } else {
        SUB("View", &menus[2]);
        ADD("-", 0, 0);
        ADD("Refresh", CMD_REFRESH_VIEW, 0);
        if (!is_special(e)) {
            ADD("-", 0, 0);
            ADD("Paste", CMD_PASTE, 0);
            ADD("-", 0, 0);
            SUB("New", &new_menu);
        }
        if (is_trash(e)) {
            ADD("-", 0, 0);
            ADD("Empty Trash", CMD_EMPTY, 0);
        }
        ADD("-", 0, 0);
        ADD("Properties", CMD_PROPERTIES, 0);
    }
#undef ADD
#undef SUB
    ctx_menu.count = n;
    wm_popup_menu(w, &ctx_menu, sx, sy);
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    ex_t *e = w->data;
    if (ev == EV_UP) {
        if (e->tool_down >= 0) {
            int t = e->tool_down;
            e->tool_down = -1;
            if (ui_hit(x, y, tool_x(t), 4, 23, 22))
                command(w, tool_cmd[t]);
        }
        e->sb_drag = 0;
        wm_invalidate();
        return;
    }
    if (ev == EV_MOVE) {
        if (e->sb_drag) {
            int vx, vy, vw, vh;
            view_rect(w, &vx, &vy, &vw, &vh);
            int total = content_h(w);
            e->scroll = CLAMP((y - vy) * total / MAX(vh, 1) - vh / 2, 0, MAX(total - vh, 0));
            wm_invalidate();
        }
        return;
    }
    bool right = (buttons & MOUSE_RIGHT) && !(buttons & MOUSE_LEFT);
    /* the toolbar */
    if (e->toolbar && y < TB_H) {
        for (int i = 0; i < T_COUNT; i++)
            if (ui_hit(x, y, tool_x(i), 4, 23, 22))
                e->tool_down = i;
        wm_invalidate();
        return;
    }
    /* the task pane */
    if (!e->explore && theme.xp && x < TASK_W) {
        for (int i = 0; i < e->nlinks; i++)
            if (ui_hit(x, y, e->links[i].x, e->links[i].y, e->links[i].w, e->links[i].h)) {
                if (e->links[i].cmd == CMD_GO)
                    go(w, e->links[i].arg);
                else if (e->links[i].cmd == CMD_APP)
                    app_run(e->links[i].arg, NULL);
                else
                    command(w, e->links[i].cmd);
                return;
            }
        return;
    }
    /* the folder tree */
    if (e->explore && x < TREE_W) {
        int y0 = e->toolbar ? TB_H : 0;
        int i = (y - y0 - 2 + e->tree_scroll) / ROW_H;
        if (i >= 0 && i < e->ntree)
            go(w, e->tree[i].path);
        return;
    }
    /* the scroll bar */
    int vx, vy, vw, vh;
    view_rect(w, &vx, &vy, &vw, &vh);
    int total = content_h(w);
    int pos = ui_scrollbar_click(x, y, vx + vw, vy, vh, total, vh, e->scroll);
    if (pos >= 0) {
        int step = e->view == V_LARGE ? LARGE_H : ROW_H;
        if (y < vy + SCROLLBAR_W)
            e->scroll = MAX(e->scroll - step, 0);
        else if (y >= vy + vh - SCROLLBAR_W)
            e->scroll = MIN(e->scroll + step, MAX(total - vh, 0));
        else if (pos == e->scroll && total > vh)
            e->sb_drag = 1;
        else
            e->scroll = CLAMP(pos, 0, MAX(total - vh, 0));
        wm_invalidate();
        return;
    }
    int i = item_at(w, x, y);
    if (i == -2)
        return;
    int mods = input_mods();
    if (i >= 0) {
        if (mods & MOD_CTRL) {
            e->sel[i] = !e->sel[i];
            e->focus = i;
        } else if ((mods & MOD_SHIFT) && e->focus >= 0) {
            int a = MIN(e->focus, i), b = MAX(e->focus, i);
            for (int k = 0; k < e->n; k++)
                e->sel[k] = k >= a && k <= b;
        } else if (!(right && e->sel[i])) {
            select_only(e, i);
        }
    } else if (!(mods & MOD_CTRL)) {
        select_only(e, -1);
        e->focus = MAX(e->focus, -1);
    }
    wm_invalidate();
    if (right) {
        context_menu(w, i, w->cx + x, w->cy + y);
        return;
    }
    if (ev == EV_DBLCLICK && i >= 0)
        open_item(w, i, false);
}

static void key(window_t *w, int k, int mods)
{
    ex_t *e = w->data;
    if (mods & MOD_CTRL) {
        switch (tolower(k)) {
        case 'a': command(w, CMD_SELECT_ALL); return;
        case 'c': command(w, CMD_COPY); return;
        case 'x': command(w, CMD_CUT); return;
        case 'v': command(w, CMD_PASTE); return;
        }
    }
    int cols = (e->view == V_LARGE || e->view == V_SMALL) ? columns(w) : 1;
    int f = e->focus;
    switch (k) {
    case KEY_LEFT:  f -= cols > 1 ? 1 : 0; break;
    case KEY_RIGHT: f += cols > 1 ? 1 : 0; break;
    case KEY_UP:    f -= cols; break;
    case KEY_DOWN:  f += cols; break;
    case KEY_HOME:  f = 0; break;
    case KEY_END:   f = e->n - 1; break;
    case KEY_ENTER: command(w, CMD_OPEN); return;
    case KEY_DELETE: command(w, CMD_DELETE); return;
    case KEY_F2:    command(w, CMD_RENAME); return;
    case KEY_F5:    command(w, CMD_REFRESH_VIEW); return;
    case KEY_BACKSPACE: command(w, theme.xp ? CMD_BACK : CMD_UP); return;
    case KEY_MENU:  context_menu(w, first_selected(e), w->cx + w->cw / 3, w->cy + w->ch / 3); return;
    default:
        if (k < 127 && isalnum(k)) {            /* jump to the next name starting with it */
            for (int n = 1; n <= e->n; n++) {
                int i = (e->focus + n) % MAX(e->n, 1);
                if (tolower(e->items[i].name[0]) == tolower(k)) {
                    f = i;
                    break;
                }
            }
        } else {
            return;
        }
    }
    if (!e->n)
        return;
    f = CLAMP(f, 0, e->n - 1);
    select_only(e, f);
    ensure_visible(w, f);
    wm_invalidate();
}

static void tick(window_t *w) { (void)w; }

static void destroy(window_t *w) { kfree(w->data); }

static window_t *create(const char *path, bool explore)
{
    window_t *w = wm_create("Explorer", ICON_EXPLORER);
    if (!w)
        return NULL;
    ex_t *e = kzalloc(sizeof(ex_t));
    if (!e) {
        wm_destroy(w);
        return NULL;
    }
    w->data = e;
    w->app = app_find("EXPLORER.EXE");
    w->bg = COL_FACE;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->min_w = 240;
    w->min_h = 120;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_command = command;
    w->on_menu_flags = menu_flags;
    w->on_tick = tick;
    w->on_destroy = destroy;
    e->explore = explore;
    e->toolbar = true;
    e->statusbar = true;
    e->tool_down = -1;
    e->view = explore ? V_LIST : V_LARGE;
    if (explore)
        wm_set_client_size(w, MIN(640, scr_w - 60), MIN(400, scr_h - 140));
    else
        wm_set_client_size(w, MIN(theme.xp ? 620 : 500, scr_w - 60), MIN(theme.xp ? 380 : 320, scr_h - 140));
    strlcpy(e->path, path, sizeof e->path);
    if (strncmp(e->path, "::", 2) && !is_trash(e)) {
        char n[FS_PATH_MAX];
        fs_normalize(path, n);
        strlcpy(e->path, fs_is_dir(n) ? n : "", sizeof e->path);
    }
    load(e);
    retitle(w);
    return w;
}

window_t *explorer_open(const char *path)
{
    char n[FS_PATH_MAX];
    if (strncmp(path, "::", 2))
        fs_normalize(path, n);
    else
        strlcpy(n, path, sizeof n);
    for (int i = 0; i < wm_count(); i++) {      /* one window per folder */
        window_t *w = wm_get(i);
        if (w->app == app_find("EXPLORER.EXE") && w->on_paint == paint) {
            ex_t *e = w->data;
            if (!e->explore && !strcasecmp(e->path, n)) {
                wm_switch_to(w);
                return w;
            }
        }
    }
    window_t *w = create(n, false);
    if (w) {
        w->app = app_find("EXPLORER.EXE");
        wm_invalidate();
    }
    return w;
}

window_t *explorer_explore(const char *path)
{
    window_t *w = create(path, true);
    if (w)
        wm_invalidate();
    return w;
}

/* EXPLORER.EXE: the two-pane view, or a folder window for "Computer" etc. */
window_t *explorer_launch(const char *arg)
{
    if (arg && !strcmp(arg, "Computer"))
        return create(COMPUTER, false);
    if (arg && !strcmp(arg, "Control Panel"))
        return create(CONTROL, false);
    if (arg && !strcmp(arg, "Trash"))
        return create(FS_TRASH, false);
    return create(arg ? arg : "", true);
}
