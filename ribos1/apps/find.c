/* RibOS - Find: looks for files and folders whose names contain some text. */
#include "apps.h"
#include "fs.h"

#define MAX_HITS 64
#define ROWS 9

typedef struct {
    char text[FS_NAME_MAX + 1];
    int caret;
    file_t *hits[MAX_HITS];
    int nhits, sel, top;
    bool searched;
    int pressed;            /* 0 Find Now, 1 New Search */
} find_t;

static bool contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++)
        if (!strncasecmp(hay, needle, n))
            return true;
    return false;
}

static void search(find_t *f)
{
    f->nhits = 0;
    f->sel = -1;
    f->top = 0;
    f->searched = true;
    for (int i = 0; i < fs_count() && f->nhits < MAX_HITS; i++) {
        file_t *file = fs_get(i);
        if (file->name[0] == '$' || !f->text[0])
            continue;
        if (contains(fs_basename(file->name), f->text))
            f->hits[f->nhits++] = file;
    }
}

static void list_rect(window_t *w, int *x, int *y, int *lw, int *lh)
{
    *x = 8;
    *y = 76;
    *lw = w->cw - 16;
    *lh = w->ch - 76 - 26;
}

static void paint(window_t *w)
{
    find_t *f = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    ui_tabs(6, 4, w->cw - 110, 62, (const char *const[]){ "Name & Location" }, 1, 0);
    gfx_text(16, 32, "Named:", theme.button_text, COL_NONE);
    ui_edit(70, 28, w->cw - 190, f->text, wm_focused() == w ? f->caret : -1);
    ui_button(w->cw - 96, 8, 88, 23, "Find Now", f->pressed == 0, true);
    ui_button(w->cw - 96, 36, 88, 23, "New Search", f->pressed == 1, false);

    int lx, ly, lw, lh;
    list_rect(w, &lx, &ly, &lw, &lh);
    ui_sunken(lx, ly, lw, lh, theme.window);
    gfx_fill(lx + 2, ly + 2, lw - 4, 18, theme.face);
    ui_bevel_thin(lx + 2, ly + 2, 200, 18, true);
    ui_bevel_thin(lx + 202, ly + 2, lw - 204, 18, true);
    gfx_text(lx + 7, ly + 3, "Name", theme.button_text, COL_NONE);
    gfx_text(lx + 207, ly + 3, "In Folder", theme.button_text, COL_NONE);
    int rows = (lh - 24) / 18;
    for (int r = 0; r < rows && f->top + r < f->nhits; r++) {
        file_t *file = f->hits[f->top + r];
        int y = ly + 22 + r * 18;
        bool on = f->top + r == f->sel;
        icon_draw_small_ex(file->dir ? ICON_FOLDER : app_file_icon(file->name), lx + 5, y + 1, on);
        const char *base = fs_basename(file->name);
        if (on)
            gfx_fill(lx + 23, y, gfx_text_width(base) + 4, 18, theme.highlight);
        gfx_text(lx + 25, y + 1, base, on ? theme.highlight_text : theme.window_text, COL_NONE);
        char dir[FS_PATH_MAX], shown[FS_PATH_MAX + 8];
        fs_dirname(file->name, dir);
        fs_display_path(dir, shown, sizeof shown);
        gfx_text(lx + 207, y + 1, shown, theme.window_text, COL_NONE);
    }
    char status[48];
    if (f->searched)
        ksnprintf(status, sizeof status, "%d file(s) found", f->nhits);
    else
        strlcpy(status, "Type part of a name, then press Find Now.", sizeof status);
    ui_bevel_thin(0, w->ch - 20, w->cw, 20, false);
    gfx_text(4, w->ch - 19, status, theme.button_text, COL_NONE);
}

static void open_sel(find_t *f)
{
    if (f->sel < 0 || f->sel >= f->nhits)
        return;
    app_open_file(f->hits[f->sel]->name);
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    find_t *f = w->data;
    (void)buttons;
    if (ev == EV_UP) {
        int was = f->pressed;
        f->pressed = -1;
        if (was == 0 && ui_hit(x, y, w->cw - 96, 8, 88, 23))
            search(f);
        if (was == 1 && ui_hit(x, y, w->cw - 96, 36, 88, 23)) {
            f->text[0] = 0;
            f->caret = 0;
            f->nhits = 0;
            f->searched = false;
        }
        wm_invalidate();
        return;
    }
    if (ev == EV_MOVE)
        return;
    if (ui_hit(x, y, w->cw - 96, 8, 88, 23)) f->pressed = 0;
    if (ui_hit(x, y, w->cw - 96, 36, 88, 23)) f->pressed = 1;
    int lx, ly, lw, lh;
    list_rect(w, &lx, &ly, &lw, &lh);
    if (ui_hit(x, y, lx + 2, ly + 22, lw - 4, lh - 24)) {
        int i = f->top + (y - ly - 22) / 18;
        if (i < f->nhits) {
            f->sel = i;
            if (ev == EV_DBLCLICK)
                open_sel(f);
        }
    }
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    find_t *f = w->data;
    (void)mods;
    int len = strlen(f->text);
    if (k == KEY_ENTER) {
        if (f->sel >= 0)
            open_sel(f);
        else
            search(f);
    } else if (k == KEY_DOWN && f->nhits) {
        f->sel = MIN(f->sel + 1, f->nhits - 1);
    } else if (k == KEY_UP && f->nhits) {
        f->sel = MAX(f->sel - 1, 0);
    } else if (k == KEY_BACKSPACE && f->caret > 0) {
        memmove(f->text + f->caret - 1, f->text + f->caret, len - f->caret + 1);
        f->caret--;
        f->sel = -1;
    } else if (k == KEY_LEFT && f->caret > 0) {
        f->caret--;
    } else if (k == KEY_RIGHT && f->caret < len) {
        f->caret++;
    } else if (k >= 32 && k < 127 && len < FS_NAME_MAX) {
        memmove(f->text + f->caret + 1, f->text + f->caret, len - f->caret + 1);
        f->text[f->caret++] = k;
        f->sel = -1;
    }
    int lx, ly, lw, lh;
    list_rect(w, &lx, &ly, &lw, &lh);
    int rows = MAX((lh - 24) / 18, 1);
    if (f->sel >= 0 && f->sel < f->top) f->top = f->sel;
    if (f->sel >= f->top + rows) f->top = f->sel - rows + 1;
    wm_invalidate();
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *find_launch(const char *arg)
{
    window_t *w = wm_create("Find: All Files", ICON_FIND);
    if (!w)
        return NULL;
    find_t *f = kzalloc(sizeof *f);
    w->data = f;
    f->sel = -1;
    f->pressed = -1;
    if (arg) {
        strlcpy(f->text, arg, sizeof f->text);
        f->caret = strlen(f->text);
        search(f);
    }
    w->bg = COL_FACE;
    w->no_maximize = false;
    w->min_w = 360;
    w->min_h = 200;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 480, 300);
    wm_move(w, 120, 80);
    return w;
}
