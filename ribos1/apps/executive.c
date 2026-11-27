/* RibOS 1.0 - the Executive: start programs and manage files. */
#include "apps.h"
#include "fs.h"

enum { CMD_RUN = 1, CMD_OPEN, CMD_NEW, CMD_RENAME, CMD_DELETE, CMD_ABOUT, CMD_FORMAT, CMD_RESTART, CMD_END };

static const menu_item_t file_items[] = {
    { "Open", CMD_OPEN }, { "Run...", CMD_RUN }, { "New text file...", CMD_NEW },
    { "Rename...", CMD_RENAME }, { "Delete", CMD_DELETE }, { "-", 0 }, { "About RibOS...", CMD_ABOUT },
};
static const menu_item_t special_items[] = {
    { "Format disk...", CMD_FORMAT }, { "-", 0 }, { "Restart", CMD_RESTART }, { "End Session", CMD_END },
};
static const menu_t menus[] = { MENU("File", file_items), MENU("Special", special_items) };

#define CELL_W 92
#define CELL_H 66
#define HEADER_H 26
#define STATUS_H 22

typedef struct { int sel, scroll; } exec_t;
static window_t *exec_win;

static int item_count(void) { return app_count + fs_count(); }

static void item_info(int i, const char **name, int *icon)
{
    if (i < app_count) {
        *name = app_table[i].name;
        *icon = app_table[i].icon;
    } else {
        file_t *f = fs_get(i - app_count);
        *name = f->name;
        const char *ext = strrchr(f->name, '.');
        *icon = (ext && !strcmp(ext, ".PIC")) ? ICON_PICTURE : ICON_FILE;
    }
}

static int cols_for(window_t *w) { return MAX((w->cw - SCROLLBAR_W - 8) / CELL_W, 1); }
static int rows_visible(window_t *w) { return MAX((w->ch - HEADER_H - STATUS_H - 8) / CELL_H, 1); }

static void paint(window_t *w)
{
    exec_t *e = w->data;
    int n = item_count(), cols = cols_for(w), rows = (n + cols - 1) / cols, vis = rows_visible(w);
    char buf[96];

    gfx_fill(0, 0, w->cw, HEADER_H, COL_WHITE);
    gfx_text(8, 5, "A:\\", COL_BLACK, COL_NONE);
    char used[24];
    format_size(fs_bytes_used(), used, sizeof used);
    ksnprintf(buf, sizeof buf, "%d programs, %d files (%s)", app_count, fs_count(), used);
    gfx_text(48, 5, buf, COL_DARKGRAY, COL_NONE);
    gfx_hline(0, HEADER_H - 1, w->cw, COL_BLACK);

    e->scroll = CLAMP(e->scroll, 0, MAX(rows - vis, 0));
    for (int i = e->scroll * cols; i < n && i < (e->scroll + vis) * cols; i++) {
        int r = i / cols - e->scroll, c = i % cols;
        int x = 4 + c * CELL_W, y = HEADER_H + 6 + r * CELL_H;
        const char *name;
        int icon;
        item_info(i, &name, &icon);
        icon_draw(icon, x + (CELL_W - 32) / 2, y);
        char label[12];
        strlcpy(label, name, sizeof label);
        if (strlen(name) > 11)
            label[10] = '~';
        int lw = gfx_text_width(label), lx = x + (CELL_W - lw) / 2;
        if (i == e->sel) {
            gfx_fill(lx - 2, y + 35, lw + 4, FONT_H + 2, w == wm_focused() ? COL_BLUE : COL_DARKGRAY);
            gfx_text(lx, y + 36, label, COL_WHITE, COL_NONE);
        } else {
            gfx_text(lx, y + 36, label, COL_BLACK, COL_NONE);
        }
    }
    int list_h = w->ch - HEADER_H - STATUS_H;
    ui_scrollbar(w->cw - SCROLLBAR_W, HEADER_H - 1, list_h + 1, rows, vis, e->scroll);

    int sy = w->ch - STATUS_H;
    gfx_hline(0, sy, w->cw, COL_BLACK);
    gfx_fill(0, sy + 1, w->cw, STATUS_H - 1, COL_WHITE);
    if (e->sel >= 0 && e->sel < n) {
        if (e->sel < app_count) {
            ksnprintf(buf, sizeof buf, "%s - %s", app_table[e->sel].file, app_table[e->sel].description);
        } else {
            file_t *f = fs_get(e->sel - app_count);
            format_size(f->size, used, sizeof used);
            ksnprintf(buf, sizeof buf, "%s  %s", f->name, used);
        }
        gfx_text_n(6, sy + 3, buf, (w->cw - 12) / FONT_W, COL_BLACK, COL_NONE);
    }
}

static const char *selected_name(exec_t *e)
{
    if (e->sel < 0 || e->sel >= item_count())
        return NULL;
    const char *name;
    int icon;
    item_info(e->sel, &name, &icon);
    return name;
}

static void open_selected(exec_t *e)
{
    if (e->sel >= 0 && e->sel < app_count)
        app_run(app_table[e->sel].file, NULL);
    else if (e->sel >= app_count && e->sel < item_count())
        app_open_file(fs_get(e->sel - app_count)->name);
}

static void run_cb(void *ctx, bool ok, const char *text)
{
    if (!ok || !text[0])
        return;
    char name[40];
    strlcpy(name, text, sizeof name);
    char *space = strchr(name, ' ');
    const char *arg = NULL;
    if (space) {
        *space = 0;
        arg = space + 1;
    }
    if (app_find(name))
        app_run(name, arg);
    else if (fs_find(name))
        app_open_file(name);
    else
        wm_message("Run", "Cannot find that program or file.");
}

static void new_cb(void *ctx, bool ok, const char *text)
{
    if (!ok)
        return;
    char name[FS_NAME_MAX];
    fs_normalize(text, name);
    if (!strchr(name, '.') && strlen(name) + 4 < FS_NAME_MAX)
        strcat(name, ".TXT");
    if (!fs_valid_name(name)) {
        wm_message("New file", "File names may use letters, digits and . _ - only.");
        return;
    }
    if (!fs_find(name))
        fs_write(name, "", 0);
    executive_refresh();
    app_run("NOTEPAD.EXE", name);
}

static void rename_cb(void *ctx, bool ok, const char *text)
{
    exec_t *e = ctx;
    const char *old = selected_name(e);
    if (!ok || !old)
        return;
    if (!fs_rename(old, text))
        wm_message("Rename", "That name is not valid or is already used.");
    executive_refresh();
}

static void delete_cb(void *ctx, bool ok)
{
    exec_t *e = ctx;
    const char *name = selected_name(e);
    if (ok && name)
        fs_delete(name);
    executive_refresh();
}

static void format_cb(void *ctx, bool ok)
{
    if (!ok)
        return;
    if (fs_format())
        wm_message("Format disk", "The disk now holds a RibFS volume. Your files will be saved on it.");
    else
        wm_message("Format disk", "No disk was found, or it could not be written.");
}

static void end_cb(void *ctx, bool ok)
{
    if (ok)
        wm_end_session(ctx != NULL);
}

static void command(window_t *w, int cmd)
{
    exec_t *e = w->data;
    const char *name = selected_name(e);
    bool is_file = e->sel >= app_count && name;
    char msg[200];
    switch (cmd) {
    case CMD_OPEN:
        open_selected(e);
        break;
    case CMD_RUN:
        wm_prompt("Run", "Program or file name:", "", run_cb, e);
        break;
    case CMD_NEW:
        wm_prompt("New text file", "File name:", "NOTES.TXT", new_cb, e);
        break;
    case CMD_RENAME:
        if (is_file)
            wm_prompt("Rename", "New name:", name, rename_cb, e);
        else
            wm_message("Rename", "Select a file first. Programs cannot be renamed.");
        break;
    case CMD_DELETE:
        if (is_file) {
            ksnprintf(msg, sizeof msg, "Delete %s?", name);
            wm_confirm("Delete", msg, delete_cb, e);
        } else {
            wm_message("Delete", "Select a file first. Programs cannot be deleted.");
        }
        break;
    case CMD_ABOUT: {
        size_t total, used;
        mm_stats(&total, &used, NULL);
        ksnprintf(msg, sizeof msg,
                  "RibOS " RIBOS_VERSION " for %s\nA graphical operating system written from scratch.\n\n"
                  "Memory free: %u KB of %u KB\nDisk: %s",
                  arch_name(), (unsigned)((total - used) / 1024), (unsigned)boot_info.mem_kb, fs_disk_status());
        wm_message("About RibOS", msg);
        break;
    }
    case CMD_FORMAT:
        wm_confirm("Format disk", "Format the first disk for RibOS? Everything stored on it will be erased.",
                   format_cb, NULL);
        break;
    case CMD_RESTART:
        wm_confirm("Restart", "Restart the computer?", end_cb, (void *)1);
        break;
    case CMD_END:
        wm_confirm("End Session", "This will end your RibOS session.", end_cb, NULL);
        break;
    }
}

static void key(window_t *w, int k, int mods)
{
    exec_t *e = w->data;
    int n = item_count(), cols = cols_for(w), vis = rows_visible(w);
    switch (k) {
    case KEY_LEFT:  e->sel--; break;
    case KEY_RIGHT: e->sel++; break;
    case KEY_UP:    e->sel -= cols; break;
    case KEY_DOWN:  e->sel += cols; break;
    case KEY_HOME:  e->sel = 0; break;
    case KEY_END:   e->sel = n - 1; break;
    case KEY_ENTER: open_selected(e); return;
    case KEY_DELETE: command(w, CMD_DELETE); return;
    default: return;
    }
    e->sel = CLAMP(e->sel, 0, n - 1);
    int row = e->sel / cols;
    if (row < e->scroll) e->scroll = row;
    if (row >= e->scroll + vis) e->scroll = row - vis + 1;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    exec_t *e = w->data;
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int n = item_count(), cols = cols_for(w), rows = (n + cols - 1) / cols, vis = rows_visible(w);
    int s = ui_scrollbar_click(x, y, w->cw - SCROLLBAR_W, HEADER_H - 1, w->ch - HEADER_H - STATUS_H + 1, rows, vis, e->scroll);
    if (s >= 0) {
        e->scroll = s;
        return;
    }
    if (y < HEADER_H + 6 || y >= w->ch - STATUS_H)
        return;
    int c = (x - 4) / CELL_W, r = (y - HEADER_H - 6) / CELL_H + e->scroll;
    if (c < 0 || c >= cols)
        return;
    int i = r * cols + c;
    if (i >= n)
        return;
    e->sel = i;
    if (ev == EV_DBLCLICK)
        open_selected(e);
}

static bool on_close(window_t *w)
{
    wm_confirm("End Session", "Closing the Executive ends your RibOS session.", end_cb, NULL);
    return false;
}

static void destroy(window_t *w)
{
    kfree(w->data);
    exec_win = NULL;
}

void executive_refresh(void)
{
    if (exec_win) {
        exec_t *e = exec_win->data;
        e->sel = CLAMP(e->sel, 0, item_count() - 1);
    }
    wm_invalidate();
}

window_t *executive_launch(const char *arg)
{
    window_t *w = wm_create("RibOS Executive", ICON_EXECUTIVE);
    if (!w)
        return NULL;
    exec_t *e = kzalloc(sizeof *e);
    w->data = e;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_close = on_close;
    w->on_destroy = destroy;
    exec_win = w;
    return w;
}
