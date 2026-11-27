/* RibOS - File Manager: the files on drive A:, plus the built-in
 * programs (shown as .EXE files). */
#include "apps.h"
#include "fs.h"

enum { CMD_OPEN = 1, CMD_COPY, CMD_RENAME, CMD_DELETE, CMD_NEW, CMD_EXIT, CMD_FORMAT, CMD_INFO };
static const menu_item_t file_items[] = {
    { "Open", CMD_OPEN }, { "Copy...", CMD_COPY }, { "Rename...", CMD_RENAME }, { "Delete", CMD_DELETE },
    { "New text file...", CMD_NEW }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_item_t disk_items[] = { { "Format Disk...", CMD_FORMAT }, { "Disk Information", CMD_INFO } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Disk", disk_items) };

#define DRIVE_H 28
#define STATUS_H 22
#define TREE_W 150
#define ROW_H 20

typedef struct { int sel, top; } fileman_t;
static window_t *fm_win;

static int entry_count(void) { return fs_count() + app_count; }

/* files first, then the programs */
static bool entry(int i, const char **name, uint32_t *size, int *icon, bool *program)
{
    if (i < fs_count()) {
        file_t *f = fs_get(i);
        *name = f->name;
        *size = f->size;
        const char *ext = strrchr(f->name, '.');
        *icon = (ext && !strcmp(ext, ".PIC")) ? ICON_PICTURE : ICON_FILE;
        *program = false;
        return true;
    }
    i -= fs_count();
    if (i >= app_count)
        return false;
    *name = app_table[i].file;
    *size = 0;
    *icon = app_table[i].icon;
    *program = true;
    return true;
}

static void list_rect(window_t *w, int *x, int *y, int *lw, int *lh)
{
    *x = TREE_W + 4;
    *y = DRIVE_H + 2;
    *lw = w->cw - *x - 2;
    *lh = w->ch - DRIVE_H - STATUS_H - 4;
}

static int visible_rows(window_t *w)
{
    int x, y, lw, lh;
    list_rect(w, &x, &y, &lw, &lh);
    return MAX((lh - 4 - ROW_H) / ROW_H, 1);
}

static void small_folder(int x, int y, bool open)
{
    gfx_fill(x, y + 3, 16, 11, open ? COL_YELLOW : 0xE0C060);
    gfx_rect(x, y + 3, 16, 11, COL_BLACK);
    gfx_fill(x, y, 7, 4, open ? COL_YELLOW : 0xE0C060);
    gfx_rect(x, y, 7, 4, COL_BLACK);
}

static void paint(window_t *w)
{
    fileman_t *m = w->data;
    char buf[96], sz[24];
    /* drive bar */
    gfx_fill(0, 0, w->cw, DRIVE_H, theme.face);
    gfx_fill(8, 6, 26, 16, COL_SILVER);
    gfx_rect(8, 6, 26, 16, COL_BLACK);
    gfx_fill(12, 15, 18, 3, COL_GRAY);
    ui_sunken(38, 4, 112, 20, COL_WHITE);
    gfx_text(44, 6, "A: [RIBOS]", COL_BLACK, COL_NONE);
    gfx_text(162, 6, fs_disk_status(), COL_BLACK, COL_NONE);
    gfx_hline(0, DRIVE_H - 1, w->cw, COL_BLACK);

    /* directory tree: RibOS has one folder */
    ui_sunken(2, DRIVE_H + 2, TREE_W - 2, w->ch - DRIVE_H - STATUS_H - 4, COL_WHITE);
    small_folder(8, DRIVE_H + 8, true);
    gfx_fill(28, DRIVE_H + 7, 28, FONT_H + 2, theme.highlight);
    gfx_text(30, DRIVE_H + 8, "A:\\", theme.highlight_text, COL_NONE);

    /* the file list */
    int x, y, lw, lh;
    list_rect(w, &x, &y, &lw, &lh);
    ui_sunken(x, y, lw - SCROLLBAR_W, lh, COL_WHITE);
    gfx_fill(x + 2, y + 2, lw - SCROLLBAR_W - 4, ROW_H - 2, theme.face);
    gfx_text(x + 30, y + 3, "Name", COL_BLACK, COL_NONE);
    gfx_text(x + lw - SCROLLBAR_W - 110, y + 3, "Size", COL_BLACK, COL_NONE);
    int n = entry_count(), rows = visible_rows(w);
    m->top = CLAMP(m->top, 0, MAX(n - rows, 0));
    for (int r = 0; r < rows && m->top + r < n; r++) {
        int i = m->top + r, ry = y + 2 + ROW_H * (r + 1);
        const char *name;
        uint32_t size;
        int icon;
        bool program;
        entry(i, &name, &size, &icon, &program);
        bool sel = i == m->sel;
        if (sel)
            gfx_fill(x + 2, ry, lw - SCROLLBAR_W - 4, ROW_H, theme.highlight);
        uint32_t fg = sel ? theme.highlight_text : COL_BLACK;
        /* a little page or program icon */
        gfx_fill(x + 8, ry + 3, 12, 14, program ? COL_SILVER : COL_WHITE);
        gfx_rect(x + 8, ry + 3, 12, 14, COL_BLACK);
        if (program)
            gfx_fill(x + 9, ry + 4, 10, 3, COL_NAVY);
        else
            for (int l = 0; l < 3; l++)
                gfx_hline(x + 10, ry + 7 + l * 3, 8, COL_GRAY);
        gfx_text(x + 30, ry + 2, name, fg, COL_NONE);
        if (program)
            strlcpy(sz, "program", sizeof sz);
        else
            ksnprintf(sz, sizeof sz, "%u", (unsigned)size);
        gfx_text(x + lw - SCROLLBAR_W - 110, ry + 2, sz, fg, COL_NONE);
    }
    ui_scrollbar(x + lw - SCROLLBAR_W, y, lh, n, rows, m->top);

    /* status bar */
    int sy = w->ch - STATUS_H;
    gfx_fill(0, sy, w->cw, STATUS_H, theme.face);
    gfx_hline(0, sy, w->cw, COL_BLACK);
    const char *name;
    uint32_t size;
    int icon;
    bool program;
    format_size(fs_bytes_used(), sz, sizeof sz);
    if (entry(m->sel, &name, &size, &icon, &program))
        ksnprintf(buf, sizeof buf, "Selected %s%s    Total %d file(s) (%s)", name, program ? " (program)" : "",
                  fs_count(), sz);
    else
        ksnprintf(buf, sizeof buf, "Total %d file(s) (%s)", fs_count(), sz);
    gfx_text_n(6, sy + 3, buf, (w->cw - 12) / FONT_W, COL_BLACK, COL_NONE);
}

static const char *selected_file(fileman_t *m)
{
    const char *name;
    uint32_t size;
    int icon;
    bool program;
    if (!entry(m->sel, &name, &size, &icon, &program) || program)
        return NULL;
    return name;
}

static void open_selected(fileman_t *m)
{
    const char *name;
    uint32_t size;
    int icon;
    bool program;
    if (entry(m->sel, &name, &size, &icon, &program))
        app_open_file(name);
}

static void copy_cb(void *ctx, bool ok, const char *text)
{
    const char *from = selected_file(ctx);
    file_t *f = from ? fs_find(from) : NULL;
    if (!ok || !f || !text[0])
        return;
    if (fs_find(text))
        wm_message("Copy", "A file with that name already exists.");
    else if (!fs_write(text, f->data, f->size))
        wm_message("Copy", "The file could not be copied: the name is not valid or the disk is full.");
    files_changed();
}

static void rename_cb(void *ctx, bool ok, const char *text)
{
    const char *from = selected_file(ctx);
    if (ok && from && !fs_rename(from, text))
        wm_message("Rename", "That name is not valid or is already used.");
    files_changed();
}

static void delete_cb(void *ctx, bool ok)
{
    const char *name = selected_file(ctx);
    if (ok && name)
        fs_delete(name);
    files_changed();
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
    files_changed();
    app_run("NOTEPAD.EXE", name);
}

static void format_cb(void *ctx, bool ok)
{
    if (!ok)
        return;
    if (fs_format())
        wm_message("Format Disk", "The disk now holds a RibFS volume. Your files will be saved on it.");
    else
        wm_message("Format Disk", "No disk was found that can be formatted.");
    files_changed();
}

static void command(window_t *w, int cmd)
{
    fileman_t *m = w->data;
    const char *name = selected_file(m);
    char msg[200];
    switch (cmd) {
    case CMD_OPEN:
        open_selected(m);
        break;
    case CMD_COPY:
    case CMD_RENAME:
    case CMD_DELETE:
        if (!name) {
            wm_message("File Manager", "Select a file first. The built-in programs can't be changed.");
        } else if (cmd == CMD_COPY) {
            wm_prompt("Copy", "Copy to:", name, copy_cb, m);
        } else if (cmd == CMD_RENAME) {
            wm_prompt("Rename", "New name:", name, rename_cb, m);
        } else {
            ksnprintf(msg, sizeof msg, "Delete %s?", name);
            wm_confirm("Confirm File Delete", msg, delete_cb, m);
        }
        break;
    case CMD_NEW:
        wm_prompt("New text file", "File name:", "NOTES.TXT", new_cb, m);
        break;
    case CMD_EXIT:
        wm_close(w);
        break;
    case CMD_FORMAT:
        wm_confirm("Format Disk", "Format a disk for RibOS? Everything stored on it will be erased.", format_cb, m);
        break;
    case CMD_INFO: {
        char used[24];
        format_size(fs_bytes_used(), used, sizeof used);
        ksnprintf(msg, sizeof msg, "Drive A:\n%s\n\n%d files, %s used.", fs_disk_status(), fs_count(), used);
        wm_message("Disk Information", msg);
        break;
    }
    }
}

static void key(window_t *w, int k, int mods)
{
    fileman_t *m = w->data;
    int n = entry_count(), rows = visible_rows(w);
    switch (k) {
    case KEY_UP:    m->sel--; break;
    case KEY_DOWN:  m->sel++; break;
    case KEY_PGUP:  m->sel -= rows; break;
    case KEY_PGDN:  m->sel += rows; break;
    case KEY_HOME:  m->sel = 0; break;
    case KEY_END:   m->sel = n - 1; break;
    case KEY_ENTER: open_selected(m); return;
    case KEY_DELETE: command(w, CMD_DELETE); return;
    default: return;
    }
    m->sel = CLAMP(m->sel, 0, n - 1);
    if (m->sel < m->top) m->top = m->sel;
    if (m->sel >= m->top + rows) m->top = m->sel - rows + 1;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    fileman_t *m = w->data;
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int lx, ly, lw, lh, n = entry_count(), rows = visible_rows(w);
    list_rect(w, &lx, &ly, &lw, &lh);
    int s = ui_scrollbar_click(x, y, lx + lw - SCROLLBAR_W, ly, lh, n, rows, m->top);
    if (s >= 0) {
        m->top = s;
        return;
    }
    if (x < lx || x >= lx + lw - SCROLLBAR_W || y < ly + 2 + ROW_H)
        return;
    int i = m->top + (y - ly - 2 - ROW_H) / ROW_H;
    if (i >= n)
        return;
    m->sel = i;
    if (ev == EV_DBLCLICK)
        open_selected(m);
}

static void destroy(window_t *w)
{
    kfree(w->data);
    fm_win = NULL;
}

void files_changed(void)
{
    if (fm_win) {
        fileman_t *m = fm_win->data;
        m->sel = CLAMP(m->sel, 0, entry_count() - 1);
    }
    wm_invalidate();
}

window_t *filemgr_launch(const char *arg)
{
    window_t *w = wm_create("File Manager", ICON_FILEMAN);
    if (!w)
        return NULL;
    w->data = kzalloc(sizeof(fileman_t));
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->min_w = 360;
    w->min_h = 160;
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_destroy = destroy;
    wm_set_client_size(w, 560, 340);
    fm_win = w;
    return w;
}
