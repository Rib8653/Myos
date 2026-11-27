/* RibOS - the desktop: icons for the computer, documents, network and
 * Trash, plus whatever is kept in the "Desktop" folder. Icons can be
 * selected, opened, dragged about, dropped on the Trash and right-clicked. */
#include "wm_internal.h"
#include "apps.h"
#include "fs.h"

#define CELL_W 76
#define CELL_H 72
#define MAX_ITEMS 48
#define DESK_DIR "Desktop"

enum { K_COMPUTER, K_DOCUMENTS, K_NETWORK, K_TRASH, K_README, K_FILE };

typedef struct {
    int kind;
    char label[FS_NAME_MAX + 1];
    char path[FS_PATH_MAX];         /* K_FILE */
    int x, y;                       /* top-left of the cell */
    bool placed;
} item_t;

static item_t items[MAX_ITEMS];
static int nitems, sel = -1;
static bool loaded;
static struct { bool pending, active; int idx, sx, sy, ox, oy; } drag;

void desktop_deselect(void)
{
    sel = -1;
}

static int find_label(const char *label, int kind)
{
    for (int i = 0; i < nitems; i++)
        if (items[i].kind == kind && !strcmp(items[i].label, label))
            return i;
    return -1;
}

static bool cell_free(int x, int y, int except)
{
    for (int i = 0; i < nitems; i++)
        if (i != except && items[i].placed && ABS_DIFF(items[i].x, x) < CELL_W / 2 && ABS_DIFF(items[i].y, y) < CELL_H / 2)
            return false;
    return true;
}

/* the next free spot, filling columns from the top left */
static void auto_place(item_t *it, int index)
{
    int rows = MAX((wm_work_h() - 8) / CELL_H, 1);
    for (int slot = 0; slot < 200; slot++) {
        int x = 4 + (slot / rows) * CELL_W, y = 6 + (slot % rows) * CELL_H;
        if (cell_free(x, y, index)) {
            it->x = x;
            it->y = y;
            it->placed = true;
            return;
        }
    }
}

static void add(int kind, const char *label, const char *path, item_t *old, int nold)
{
    if (nitems >= MAX_ITEMS)
        return;
    item_t *it = &items[nitems];
    memset(it, 0, sizeof *it);
    it->kind = kind;
    strlcpy(it->label, label, sizeof it->label);
    if (path)
        strlcpy(it->path, path, sizeof it->path);
    for (int i = 0; i < nold; i++)          /* keep where it was */
        if (old[i].kind == kind && !strcmp(old[i].label, label) && old[i].placed) {
            it->x = old[i].x;
            it->y = old[i].y;
            it->placed = true;
        }
    nitems++;
}

static void reload(void)
{
    static item_t old[MAX_ITEMS];
    int nold = nitems;
    memcpy(old, items, sizeof(item_t) * nitems);
    char selected[FS_NAME_MAX + 1] = "";
    int selected_kind = -1;
    if (sel >= 0 && sel < nitems) {
        strlcpy(selected, items[sel].label, sizeof selected);
        selected_kind = items[sel].kind;
    }
    nitems = 0;
    add(K_COMPUTER, "Computer", NULL, old, nold);
    add(K_DOCUMENTS, "Documents", NULL, old, nold);
    add(K_NETWORK, "Network", NULL, old, nold);
    add(K_TRASH, "Trash", NULL, old, nold);
    add(K_README, "Read Me", NULL, old, nold);
    if (!fs_find(DESK_DIR))
        fs_mkdir(DESK_DIR);
    file_t *list[MAX_ITEMS];
    int n = fs_list(DESK_DIR, list, MAX_ITEMS, false);
    for (int i = 0; i < n; i++)
        add(K_FILE, fs_basename(list[i]->name), list[i]->name, old, nold);
    for (int i = 0; i < nitems; i++)
        if (!items[i].placed)
            auto_place(&items[i], i);
    sel = selected_kind >= 0 ? find_label(selected, selected_kind) : -1;
    loaded = true;
}

void wm_desktop_refresh(void)
{
    reload();
    wm_invalidate();
}

static int item_icon(const item_t *it)
{
    switch (it->kind) {
    case K_COMPUTER:  return ICON_COMPUTER;
    case K_DOCUMENTS: return ICON_DOCUMENTS;
    case K_NETWORK:   return ICON_NETHOOD;
    case K_TRASH:     return fs_trash_count() ? ICON_TRASH_FULL : ICON_TRASH;
    case K_README:    return ICON_README;
    default:          return fs_is_dir(it->path) ? ICON_FOLDER : app_file_icon(it->path);
    }
}

void desktop_draw(void)
{
    if (!loaded)
        reload();
    gfx_reset_view();
    bool active = wm_focused() == NULL;
    for (int i = 0; i < nitems; i++) {
        item_t *it = &items[i];
        int x = it->x, y = it->y;
        if (drag.active && drag.idx == i)
            continue;
        bool on = i == sel;
        icon_draw_ex(item_icon(it), x + (CELL_W - 32) / 2, y, on && active);
        if (it->kind == K_README)
            icon_shortcut_arrow(x + (CELL_W - 32) / 2, y);
        if (!(on && active))
            ui_icon_label(x + CELL_W / 2 + 1, y + 37, CELL_W - 6, it->label, false, COL_BLACK, COL_NONE);
        ui_icon_label(x + CELL_W / 2, y + 36, CELL_W - 6, it->label, on && active, COL_WHITE, COL_NONE);
    }
    if (drag.active) {                          /* the icon being dragged */
        item_t *it = &items[drag.idx];
        int x = drag.ox + ptr_x - drag.sx, y = drag.oy + ptr_y - drag.sy;
        icon_draw_ex(item_icon(it), x + (CELL_W - 32) / 2, y, true);
    }
}

static int item_at(int x, int y)
{
    for (int i = nitems - 1; i >= 0; i--) {
        item_t *it = &items[i];
        int ix = it->x + (CELL_W - 32) / 2;
        int lw = MIN(gfx_text_width(it->label), CELL_W - 6);
        if (ui_hit(x, y, ix, it->y, 32, 34) || ui_hit(x, y, it->x + (CELL_W - lw) / 2 - 2, it->y + 34, lw + 4, 32))
            return i;
    }
    return -1;
}

/* ---- opening and the menus --------------------------------------------------------- */

static void open_item(int i)
{
    if (i < 0 || i >= nitems)
        return;
    item_t *it = &items[i];
    switch (it->kind) {
    case K_COMPUTER:  app_run("EXPLORER.EXE", "Computer"); break;
    case K_DOCUMENTS: explorer_open("Documents"); break;
    case K_NETWORK:   app_run("NETWORK.EXE", NULL); break;
    case K_TRASH:     explorer_open(FS_TRASH); break;
    case K_README:    app_open_file("README.TXT"); break;
    default:
        if (fs_is_dir(it->path))
            explorer_open(it->path);
        else
            app_open_file(it->path);
        break;
    }
}

static void rename_done(void *ctx, bool ok, const char *text)
{
    item_t *it = ctx;
    if (!ok || !text[0])
        return;
    char to[FS_PATH_MAX];
    if (!fs_valid_name(text)) {
        wm_message_icon("Rename", "A file name cannot contain any of these characters:\n\\ / : * ? \" < > |",
                        ICON_ERROR);
        return;
    }
    fs_join(DESK_DIR, text, to);
    if (!fs_rename(it->path, to))
        wm_message_icon("Rename", "There is already an item with that name.", ICON_ERROR);
    files_changed();
}

static void rename_item(int i)
{
    if (i < 0 || items[i].kind != K_FILE)
        return;
    wm_prompt("Rename", "New name:", items[i].label, rename_done, &items[i]);
}

static void delete_done(void *ctx, bool ok)
{
    item_t *it = ctx;
    if (ok) {
        fs_trash(it->path);
        files_changed();
    }
}

static void delete_item(int i)
{
    if (i < 0 || items[i].kind != K_FILE)
        return;
    char msg[160];
    ksnprintf(msg, sizeof msg, "Are you sure you want to send '%s' to the Trash?", items[i].label);
    wm_confirm(fs_is_dir(items[i].path) ? "Confirm Folder Delete" : "Confirm File Delete", msg, delete_done, &items[i]);
}

static void empty_done(void *ctx, bool ok)
{
    (void)ctx;
    if (ok) {
        fs_empty_trash();
        files_changed();
    }
}

static void properties(int i)
{
    item_t *it = &items[i];
    char msg[300], size[32];
    switch (it->kind) {
    case K_COMPUTER:
        app_run("SYSTEM.EXE", NULL);
        return;
    case K_NETWORK:
        app_run("NETWORK.EXE", NULL);
        return;
    case K_TRASH:
        ksnprintf(msg, sizeof msg, "The Trash holds %d item(s). Deleted files wait here until you empty it.",
                  fs_trash_count());
        break;
    case K_DOCUMENTS:
        format_size(fs_size("Documents"), size, sizeof size);
        ksnprintf(msg, sizeof msg, "Documents\nType: Folder\nSize: %s\nLocation: C:\\", size);
        break;
    case K_README:
        ksnprintf(msg, sizeof msg, "Read Me\nType: Shortcut\nTarget: C:\\README.TXT");
        break;
    default:
        format_size(fs_size(it->path), size, sizeof size);
        ksnprintf(msg, sizeof msg, "%s\nType: %s\nSize: %s\nLocation: C:\\Desktop", it->label,
                  fs_is_dir(it->path) ? "Folder" : app_file_type(it->path), size);
        break;
    }
    wm_message_icon("Properties", msg, item_icon(it));
}

static void new_item(bool folder)
{
    char name[FS_NAME_MAX + 1], path[FS_PATH_MAX];
    const char *base = folder ? "New Folder" : "New Text Document";
    for (int n = 1; n < 100; n++) {
        if (n == 1)
            ksnprintf(name, sizeof name, folder ? "%s" : "%s.txt", base);
        else
            ksnprintf(name, sizeof name, folder ? "%s (%d)" : "%s (%d).txt", base, n);
        fs_join(DESK_DIR, name, path);
        if (!fs_find(path))
            break;
    }
    if (folder ? !fs_mkdir(path) : !fs_write(path, "", 0)) {
        wm_message_icon("New", "The item could not be made: the disk is full.", ICON_ERROR);
        return;
    }
    reload();
    sel = find_label(name, K_FILE);
    rename_item(sel);
}

static menu_item_t ctx_items[10];
static menu_t ctx_menu = { "", ctx_items, 0 };

static void item_menu(int i, int x, int y)
{
    item_t *it = &items[i];
    int n = 0;
    ctx_items[n++] = (menu_item_t){ "Open", CMD_DESK_OPEN, NULL, ICON_NONE, MI_DEFAULT };
    if (it->kind == K_COMPUTER || it->kind == K_DOCUMENTS || (it->kind == K_FILE && fs_is_dir(it->path)))
        ctx_items[n++] = (menu_item_t){ "Explore", CMD_DESK_EXPLORE, NULL, ICON_NONE, 0 };
    if (it->kind == K_TRASH) {
        ctx_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
        ctx_items[n++] = (menu_item_t){ "Empty Trash", CMD_DESK_EMPTY_TRASH, NULL, ICON_NONE,
                                        fs_trash_count() ? 0 : MI_DISABLED };
    }
    if (it->kind == K_FILE) {
        ctx_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
        ctx_items[n++] = (menu_item_t){ "Delete", CMD_DESK_DELETE, NULL, ICON_NONE, 0 };
        ctx_items[n++] = (menu_item_t){ "Rename", CMD_DESK_RENAME, NULL, ICON_NONE, 0 };
    }
    ctx_items[n++] = (menu_item_t){ "-", 0, NULL, ICON_NONE, 0 };
    ctx_items[n++] = (menu_item_t){ "Properties", CMD_DESK_ITEM_PROPS, NULL, ICON_NONE, 0 };
    ctx_menu.count = n;
    wm_popup_menu(NULL, &ctx_menu, x, y);
}

static const menu_item_t arrange_items[] = {
    { "by Name", CMD_DESK_ARRANGE, NULL, ICON_NONE, 0 },
};
static const menu_t arrange_menu = MENU("", arrange_items);
static const menu_item_t new_items[] = {
    { "Folder", CMD_DESK_NEW_FOLDER, NULL, ICON_FOLDER, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Text Document", CMD_DESK_NEW_TEXT, NULL, ICON_FILE, 0 },
};
static const menu_t new_menu = MENU("", new_items);
static const menu_item_t desk_items[] = {
    { "Arrange Icons", 0, &arrange_menu, ICON_NONE, 0 },
    { "Line up Icons", CMD_DESK_LINEUP, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Refresh", CMD_DESK_REFRESH, NULL, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "New", 0, &new_menu, ICON_NONE, 0 },
    { "-", 0, NULL, ICON_NONE, 0 },
    { "Properties", CMD_DESK_PROPS, NULL, ICON_NONE, 0 },
};
static const menu_t desk_menu = MENU("", desk_items);

static void arrange(void)
{
    for (int i = 0; i < nitems; i++)
        items[i].placed = false;
    for (int i = 0; i < nitems; i++)
        auto_place(&items[i], i);
}

static void line_up(void)
{
    for (int i = 0; i < nitems; i++) {
        item_t *it = &items[i];
        int col = MAX((it->x - 4 + CELL_W / 2) / CELL_W, 0), row = MAX((it->y - 6 + CELL_H / 2) / CELL_H, 0);
        it->x = 4 + col * CELL_W;
        it->y = 6 + row * CELL_H;
    }
}

void desktop_command(int cmd)
{
    switch (cmd) {
    case CMD_DESK_ARRANGE:      arrange(); break;
    case CMD_DESK_LINEUP:       line_up(); break;
    case CMD_DESK_REFRESH:      reload(); break;
    case CMD_DESK_NEW_FOLDER:   new_item(true); break;
    case CMD_DESK_NEW_TEXT:     new_item(false); break;
    case CMD_DESK_PROPS:        app_run("CONTROL.EXE", "Display"); break;
    case CMD_DESK_OPEN:         open_item(sel); break;
    case CMD_DESK_EXPLORE:
        if (sel >= 0 && items[sel].kind == K_FILE)
            explorer_explore(items[sel].path);
        else if (sel >= 0 && items[sel].kind == K_DOCUMENTS)
            explorer_explore("Documents");
        else
            explorer_explore("");
        break;
    case CMD_DESK_DELETE:       delete_item(sel); break;
    case CMD_DESK_RENAME:       rename_item(sel); break;
    case CMD_DESK_ITEM_PROPS:   if (sel >= 0) properties(sel); break;
    case CMD_DESK_EMPTY_TRASH:
        wm_confirm("Confirm Delete", "Are you sure you want to delete everything in the Trash?", empty_done, NULL);
        break;
    }
    wm_invalidate();
}

/* ---- mouse and keyboard ------------------------------------------------------------------ */

void desktop_press(bool right, bool dbl)
{
    int i = item_at(ptr_x, ptr_y);
    sel = i;
    wm_invalidate();
    if (right) {
        if (i >= 0)
            item_menu(i, ptr_x, ptr_y);
        else
            wm_popup_menu(NULL, &desk_menu, ptr_x, ptr_y);
        return;
    }
    if (i < 0)
        return;
    if (dbl) {
        open_item(i);
        return;
    }
    drag = (typeof(drag)){ true, false, i, ptr_x, ptr_y, items[i].x, items[i].y };
}

void desktop_move(void)
{
    if (!drag.pending)
        return;
    if (!drag.active && ABS_DIFF(ptr_x, drag.sx) < 4 && ABS_DIFF(ptr_y, drag.sy) < 4)
        return;
    drag.active = true;
    wm_invalidate();
}

void desktop_release(void)
{
    if (!drag.pending)
        return;
    bool was_active = drag.active;
    drag.pending = drag.active = false;
    if (!was_active || drag.idx >= nitems)
        return;
    item_t *it = &items[drag.idx];
    int target = item_at(ptr_x, ptr_y);
    if (target >= 0 && target != drag.idx && items[target].kind == K_TRASH && it->kind == K_FILE) {
        fs_trash(it->path);                     /* dropped on the Trash */
        files_changed();
    } else if (target >= 0 && target != drag.idx && items[target].kind == K_FILE && fs_is_dir(items[target].path) &&
               it->kind == K_FILE) {
        char to[FS_PATH_MAX];                   /* dropped on a folder */
        fs_join(items[target].path, it->label, to);
        if (!fs_rename(it->path, to))
            wm_message_icon("Move", "There is already an item with that name there.", ICON_ERROR);
        files_changed();
    } else {
        it->x = CLAMP(drag.ox + ptr_x - drag.sx, 0, scr_w - CELL_W);
        it->y = CLAMP(drag.oy + ptr_y - drag.sy, 0, wm_work_h() - CELL_H);
    }
    wm_invalidate();
}

void desktop_key(int key, int mods)
{
    (void)mods;
    if (!nitems)
        return;
    switch (key) {
    case KEY_UP: case KEY_DOWN: case KEY_LEFT: case KEY_RIGHT: {
        if (sel < 0) {
            sel = 0;
            break;
        }
        int dx = key == KEY_LEFT ? -1 : key == KEY_RIGHT ? 1 : 0, dy = key == KEY_UP ? -1 : key == KEY_DOWN ? 1 : 0;
        int best = -1, best_d = 1 << 30;
        for (int i = 0; i < nitems; i++) {
            int ddx = items[i].x - items[sel].x, ddy = items[i].y - items[sel].y;
            if (i == sel || (dx && ddx * dx <= 0) || (dy && ddy * dy <= 0))
                continue;
            int d = (dx ? ddx * dx : ddy * dy) * 4 + (dx ? ABS_DIFF(ddy, 0) : ABS_DIFF(ddx, 0));
            if (d < best_d)
                best_d = d, best = i;
        }
        if (best >= 0)
            sel = best;
        break;
    }
    case KEY_ENTER:  open_item(sel); break;
    case KEY_DELETE: delete_item(sel); break;
    case KEY_F2:     rename_item(sel); break;
    case KEY_F5:     reload(); break;
    case KEY_MENU:
        if (sel >= 0)
            item_menu(sel, items[sel].x + CELL_W / 2, items[sel].y + 20);
        break;
    }
    wm_invalidate();
}
