/* RibOS - Notepad: a plain text editor with a tab for each open document. */
#include "apps.h"
#include "fs.h"

enum { CMD_NEW = 1, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_EXIT, CMD_SELALL_DEL, CMD_TIME, CMD_WRAP, CMD_HELP,
       CMD_CLOSETAB, CMD_NEXTTAB };

static const menu_item_t file_items[] = {
    { "New Tab\tCtrl+N", CMD_NEW }, { "Open...\tCtrl+O", CMD_OPEN }, { "Save\tCtrl+S", CMD_SAVE },
    { "Save As...", CMD_SAVEAS }, { "-", 0 }, { "Next Tab\tCtrl+Tab", CMD_NEXTTAB },
    { "Close Tab\tCtrl+W", CMD_CLOSETAB }, { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_item_t edit_items[] = {
    { "Time/Date\tF5", CMD_TIME }, { "-", 0 }, { "Clear All", CMD_SELALL_DEL },
};
static const menu_item_t help_items[] = { { "About Notepad", CMD_HELP } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Edit", edit_items), MENU("Help", help_items) };

#define MAX_TEXT (64 * 1024)
#define MARGIN 4
#define MAX_TABS 16
#define TAB_H 26
#define TAB_W 150
#define PLUS_W 28

struct tabs;
typedef struct {
    char *text;
    int len, cap;
    int cursor;          /* byte offset */
    int top;             /* first visible line */
    int goal_col;
    bool modified;
    char filename[FS_PATH_MAX];      /* the whole path */
    int pending;         /* command waiting for "save changes?" */
    struct tabs *tabs;
} notepad_t;

/* every open document; w->data is always the one in the selected tab */
typedef struct tabs {
    notepad_t *doc[MAX_TABS];
    int n, cur;
} tabs_t;

static tabs_t *tabs_of(window_t *w) { return ((notepad_t *)w->data)->tabs; }

static const char *doc_name(notepad_t *n) { return n->filename[0] ? fs_basename(n->filename) : "Untitled"; }

static void update_title(window_t *w)
{
    notepad_t *n = w->data;
    char t[80];
    ksnprintf(t, sizeof t, "%s%s - Notepad", doc_name(n), n->modified ? " *" : "");
    wm_set_title(w, t);
}

static void set_text(notepad_t *n, const char *s, int len)
{
    if (len > MAX_TEXT)
        len = MAX_TEXT;
    if (len + 1 > n->cap) {
        n->cap = ALIGN_UP(len + 1, 4096);
        n->text = krealloc(n->text, n->cap);
    }
    memcpy(n->text, s, len);
    n->len = len;
    n->text[len] = 0;
    n->cursor = n->top = n->goal_col = 0;
    n->modified = false;
}

/* line helpers */
static int line_start(notepad_t *n, int pos) { while (pos > 0 && n->text[pos - 1] != '\n') pos--; return pos; }
static int line_end(notepad_t *n, int pos) { while (pos < n->len && n->text[pos] != '\n') pos++; return pos; }
static int line_of(notepad_t *n, int pos)
{
    int l = 0;
    for (int i = 0; i < pos; i++)
        l += n->text[i] == '\n';
    return l;
}
static int line_count(notepad_t *n) { return line_of(n, n->len) + 1; }
static int pos_of_line(notepad_t *n, int line)
{
    int pos = 0;
    while (line > 0 && pos < n->len) {
        if (n->text[pos++] == '\n')
            line--;
    }
    return pos;
}

static int body_h(window_t *w) { return w->ch - TAB_H; }
static int visible_lines(window_t *w) { return MAX((body_h(w) - 2 * MARGIN) / FONT_H, 1); }

static void ensure_visible(window_t *w)
{
    notepad_t *n = w->data;
    int line = line_of(n, n->cursor), vis = visible_lines(w);
    if (line < n->top)
        n->top = line;
    if (line >= n->top + vis)
        n->top = line - vis + 1;
}

static void insert(window_t *w, const char *s, int len)
{
    notepad_t *n = w->data;
    if (n->len + len > MAX_TEXT)
        return;
    if (n->len + len + 1 > n->cap) {
        n->cap = ALIGN_UP(n->len + len + 1, 4096);
        n->text = krealloc(n->text, n->cap);
    }
    memmove(n->text + n->cursor + len, n->text + n->cursor, n->len - n->cursor + 1);
    memcpy(n->text + n->cursor, s, len);
    n->len += len;
    n->cursor += len;
    if (!n->modified) {
        n->modified = true;
        update_title(w);
    }
}

static void erase(window_t *w, int at, int count)
{
    notepad_t *n = w->data;
    if (at < 0 || at + count > n->len || count <= 0)
        return;
    memmove(n->text + at, n->text + at + count, n->len - at - count + 1);
    n->len -= count;
    n->cursor = at;
    if (!n->modified) {
        n->modified = true;
        update_title(w);
    }
}

/* tab i's left edge, its width, and the "+" button after the last one */
static int tab_width(window_t *w)
{
    tabs_t *t = tabs_of(w);
    return CLAMP((w->cw - PLUS_W - 4) / MAX(t->n, 1), 60, TAB_W);
}

static void paint_tabs(window_t *w)
{
    tabs_t *t = tabs_of(w);
    int tw = tab_width(w);
    gfx_fill(0, 0, w->cw, TAB_H, theme.face);
    gfx_hline(0, TAB_H - 1, w->cw, theme.shadow);
    for (int i = 0; i < t->n; i++) {
        notepad_t *d = t->doc[i];
        int x = 2 + i * tw;
        bool on = i == t->cur;
        if (on) {
            gfx_fill(x, 3, tw - 2, TAB_H - 3, COL_WHITE);
            gfx_hline(x, 3, tw - 2, theme.accent);
            gfx_hline(x, 4, tw - 2, theme.accent);
            gfx_vline(x - 1, 3, TAB_H - 4, theme.shadow);
            gfx_vline(x + tw - 2, 3, TAB_H - 4, theme.shadow);
        } else if (i + 1 != t->cur) {
            gfx_vline(x + tw - 2, 8, TAB_H - 14, theme.shadow);
        }
        char label[80];
        ksnprintf(label, sizeof label, "%s%s", doc_name(d), d->modified ? " *" : "");
        int room = tw - 34, len = strlen(label);
        while (len > 0 && gfx_text_width_n(label, len) > room)
            len--;
        gfx_text_n(x + 8, 7, label, len, COL_BLACK, COL_NONE);
        /* close button */
        int cx = x + tw - 20;
        gfx_line(cx + 4, 10, cx + 10, 16, on ? COL_BLACK : theme.dark);
        gfx_line(cx + 10, 10, cx + 4, 16, on ? COL_BLACK : theme.dark);
    }
    int px = 2 + t->n * tw + 4;
    if (t->n < MAX_TABS) {
        gfx_hline(px + 8, 12, 11, COL_BLACK);
        gfx_vline(px + 13, 7, 11, COL_BLACK);
    }
}

static void paint(window_t *w)
{
    paint_tabs(w);
    gfx_set_view(w->cx, w->cy + TAB_H, w->cw, body_h(w));
    notepad_t *n = w->data;
    int vis = visible_lines(w), cols = (w->cw - SCROLLBAR_W - 2 * MARGIN) / FONT_W;
    int pos = pos_of_line(n, n->top);
    int cur_line = line_of(n, n->cursor), cur_col = n->cursor - line_start(n, n->cursor);
    for (int row = 0; row < vis && pos <= n->len; row++) {
        int end = line_end(n, pos);
        gfx_mono_n(MARGIN, MARGIN + row * FONT_H, n->text + pos, MIN(end - pos, cols), COL_BLACK, COL_NONE);
        if (n->top + row == cur_line && w == wm_focused()) {
            int cx = MARGIN + MIN(cur_col, cols) * FONT_W;
            gfx_fill(cx, MARGIN + row * FONT_H, 2, FONT_H, COL_BLACK);
        }
        if (end >= n->len)
            break;
        pos = end + 1;
    }
    ui_scrollbar(w->cw - SCROLLBAR_W, -1, body_h(w) + 2, line_count(n), vis, n->top);
}

static void move_vertical(notepad_t *n, int lines)
{
    int line = line_of(n, n->cursor) + lines;
    line = CLAMP(line, 0, line_count(n) - 1);
    int start = pos_of_line(n, line), end = line_end(n, start);
    n->cursor = MIN(start + n->goal_col, end);
}

static void key(window_t *w, int k, int mods)
{
    notepad_t *n = w->data;
    int vis = visible_lines(w);
    bool keep_goal = false;
    switch (k) {
    case KEY_LEFT:  if (n->cursor > 0) n->cursor--; break;
    case KEY_RIGHT: if (n->cursor < n->len) n->cursor++; break;
    case KEY_UP:    move_vertical(n, -1); keep_goal = true; break;
    case KEY_DOWN:  move_vertical(n, 1); keep_goal = true; break;
    case KEY_PGUP:  move_vertical(n, -vis); keep_goal = true; break;
    case KEY_PGDN:  move_vertical(n, vis); keep_goal = true; break;
    case KEY_HOME:  n->cursor = (mods & MOD_CTRL) ? 0 : line_start(n, n->cursor); break;
    case KEY_END:   n->cursor = (mods & MOD_CTRL) ? n->len : line_end(n, n->cursor); break;
    case KEY_BACKSPACE: if (n->cursor > 0) erase(w, n->cursor - 1, 1); break;
    case KEY_DELETE: erase(w, n->cursor, 1); break;
    case KEY_ENTER: insert(w, "\n", 1); break;
    case KEY_TAB:
        if (mods & MOD_CTRL) {
            w->on_command(w, CMD_NEXTTAB);
            return;
        }
        insert(w, "    ", 4);
        break;
    case KEY_F5:    w->on_command(w, CMD_TIME); return;
    default:
        if (mods & MOD_CTRL) {
            int c = k | 0x20, cmd = c == 's' ? CMD_SAVE : c == 'n' || c == 't' ? CMD_NEW : c == 'o' ? CMD_OPEN
                                  : c == 'w' ? CMD_CLOSETAB : 0;
            if (cmd) {
                w->on_command(w, cmd);
                return;
            }
        }
        if (k >= 32 && k < 256 && !(mods & (MOD_CTRL | MOD_ALT))) {
            char c = k;
            insert(w, &c, 1);
        }
    }
    if (!keep_goal)
        n->goal_col = n->cursor - line_start(n, n->cursor);
    ensure_visible(w);
}

static void switch_tab(window_t *w, int i);

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    if (y < TAB_H) {
        if (ev != EV_DOWN)
            return;
        tabs_t *t = tabs_of(w);
        int tw = tab_width(w), i = (x - 2) / tw;
        if (x >= 2 && i < t->n) {
            switch_tab(w, i);
            if (x >= 2 + i * tw + tw - 22)
                w->on_command(w, CMD_CLOSETAB);
        } else if (x >= 2 + t->n * tw && x < 2 + t->n * tw + PLUS_W + 4) {
            w->on_command(w, CMD_NEW);
        }
        return;
    }
    if (buttons == 0 && ev == EV_MOVE)
        return;
    y -= TAB_H;
    notepad_t *n = w->data;
    if (ev != EV_DOWN && ev != EV_DBLCLICK && ev != EV_MOVE)
        return;
    int vis = visible_lines(w);
    if (ev != EV_MOVE) {
        int s = ui_scrollbar_click(x, y, w->cw - SCROLLBAR_W, -1, body_h(w) + 2, line_count(n), vis, n->top);
        if (s >= 0) {
            n->top = s;
            return;
        }
    }
    if (x >= w->cw - SCROLLBAR_W)
        return;
    int line = CLAMP(n->top + (y - MARGIN) / FONT_H, 0, line_count(n) - 1);
    int col = MAX((x - MARGIN + FONT_W / 2) / FONT_W, 0);
    int start = pos_of_line(n, line);
    n->cursor = MIN(start + col, line_end(n, start));
    n->goal_col = n->cursor - start;
}

static bool save_as(window_t *w, const char *name)
{
    notepad_t *n = w->data;
    char norm[FS_PATH_MAX];
    fs_normalize(name, norm);
    if (!strchr(fs_basename(norm), '.') && strlen(norm) + 4 < FS_PATH_MAX)
        strcat(norm, ".txt");
    if (!fs_valid_name(fs_basename(norm))) {
        wm_message_icon("Save As", "A file name cannot contain any of these characters:\n\\ / : * ? \" < > |",
                        ICON_ERROR);
        return false;
    }
    if (!fs_write(norm, n->text, n->len)) {
        wm_message_icon("Save As", "The file could not be saved: the disk is full.", ICON_ERROR);
        return false;
    }
    shell_note_document(norm);
    strlcpy(n->filename, norm, sizeof n->filename);
    n->modified = false;
    update_title(w);
    files_changed();
    return true;
}

static void do_pending(window_t *w);

static void saveas_cb(void *ctx, bool ok, const char *text)
{
    if (ok && text[0])
        save_as(ctx, text);
}

static notepad_t *new_doc(tabs_t *t)
{
    notepad_t *n = kzalloc(sizeof *n);
    n->tabs = t;
    set_text(n, "", 0);
    return n;
}

static void switch_tab(window_t *w, int i)
{
    tabs_t *t = tabs_of(w);
    if (i < 0 || i >= t->n)
        return;
    t->cur = i;
    w->data = t->doc[i];
    update_title(w);
}

/* a new empty tab; false if all are in use */
static bool add_tab(window_t *w)
{
    tabs_t *t = tabs_of(w);
    if (t->n >= MAX_TABS) {
        wm_message_icon("Notepad", "Close a tab first: Notepad can have 16 open.", ICON_WARNING);
        return false;
    }
    t->doc[t->n] = new_doc(t);
    switch_tab(w, t->n++);
    return true;
}

static void remove_tab(window_t *w)
{
    tabs_t *t = tabs_of(w);
    notepad_t *n = t->doc[t->cur];
    if (t->n == 1) {             /* the last tab: start over with an empty one */
        set_text(n, "", 0);
        n->filename[0] = 0;
        update_title(w);
        return;
    }
    kfree(n->text);
    kfree(n);
    for (int i = t->cur; i < t->n - 1; i++)
        t->doc[i] = t->doc[i + 1];
    t->n--;
    switch_tab(w, MIN(t->cur, t->n - 1));
}

static void open_file(window_t *w, const char *name)
{
    tabs_t *t = tabs_of(w);
    file_t *f = fs_find(name);
    if (!f || f->dir) {
        wm_message_icon("Open", "That file does not exist.", ICON_WARNING);
        return;
    }
    for (int i = 0; i < t->n; i++) {
        if (!strcmp(t->doc[i]->filename, f->name)) {      /* already open */
            switch_tab(w, i);
            return;
        }
    }
    notepad_t *n = w->data;
    if (n->filename[0] || n->modified || n->len) {         /* keep the current document */
        if (!add_tab(w))
            return;
        n = w->data;
    }
    set_text(n, (const char *)f->data, f->size);
    strlcpy(n->filename, f->name, sizeof n->filename);
    update_title(w);
}

static void open_cb(void *ctx, bool ok, const char *text)
{
    if (ok && text[0] && wm_is_window(ctx))
        open_file(ctx, text);
}

/* Exit: ask about each changed document in turn, then close the window */
static void exit_step(window_t *w);

static void do_pending(window_t *w)
{
    notepad_t *n = w->data;
    int cmd = n->pending;
    n->pending = 0;
    if (cmd == CMD_CLOSETAB) {
        remove_tab(w);
    } else if (cmd == CMD_EXIT) {
        n->modified = false;
        exit_step(w);
    }
}

static void discard_cb(void *ctx, bool ok)
{
    window_t *w = ctx;
    if (!wm_is_window(w))
        return;
    if (ok)
        do_pending(w);
    else
        ((notepad_t *)w->data)->pending = 0;
}

static void maybe_save_then(window_t *w, int cmd)
{
    notepad_t *n = w->data;
    n->pending = cmd;
    if (!n->modified) {
        do_pending(w);
        return;
    }
    char msg[120];
    ksnprintf(msg, sizeof msg, "The text in %s has changed. Continue without saving the changes?", doc_name(n));
    wm_confirm("Notepad", msg, discard_cb, w);
}

static void exit_step(window_t *w)
{
    tabs_t *t = tabs_of(w);
    for (int i = 0; i < t->n; i++) {
        if (t->doc[i]->modified) {
            switch_tab(w, i);
            maybe_save_then(w, CMD_EXIT);
            return;
        }
    }
    wm_destroy(w);
}

static void command(window_t *w, int cmd)
{
    notepad_t *n = w->data;
    switch (cmd) {
    case CMD_NEW:
        add_tab(w);
        break;
    case CMD_OPEN: {
        char dir[FS_PATH_MAX];
        fs_dirname(n->filename, dir);
        wm_file_dialog(false, "Open", n->filename[0] ? dir : "Documents", "", open_cb, w);
        break;
    }
    case CMD_CLOSETAB:
        maybe_save_then(w, CMD_CLOSETAB);
        break;
    case CMD_NEXTTAB:
        switch_tab(w, (tabs_of(w)->cur + 1) % tabs_of(w)->n);
        break;
    case CMD_EXIT:
        exit_step(w);
        break;
    case CMD_SAVE:
        if (n->filename[0]) {
            save_as(w, n->filename);
            break;
        }
        /* fall through */
    case CMD_SAVEAS:
        n->pending = 0;
        {
            char dir[FS_PATH_MAX];
            fs_dirname(n->filename, dir);
            wm_file_dialog(true, "Save As", n->filename[0] ? dir : "Documents",
                           n->filename[0] ? fs_basename(n->filename) : "Untitled.txt", saveas_cb, w);
        }
        break;
    case CMD_TIME: {
        rtc_time_t t;
        local_time(&t);
        char buf[40];
        int h = t.hour % 12;
        ksnprintf(buf, sizeof buf, "%d:%02d %s %d/%d/%d", h ? h : 12, t.min, t.hour < 12 ? "AM" : "PM", t.month, t.day,
                  t.year);
        insert(w, buf, strlen(buf));
        break;
    }
    case CMD_HELP:
        wm_message_icon("About Notepad", "Notepad\nA plain text editor for RibOS " RIBOS_VERSION ".\n\n"
                        "Each document opens in its own tab. Ctrl+N opens a new tab, Ctrl+Tab moves to the next "
                        "one and Ctrl+W closes it.", ICON_NOTEPAD);
        break;
    case CMD_SELALL_DEL:
        erase(w, 0, n->len);
        n->top = 0;
        break;
    }
    ensure_visible(w);
}

static bool on_close(window_t *w)
{
    exit_step(w);
    return false;
}

static void destroy(window_t *w)
{
    tabs_t *t = tabs_of(w);
    for (int i = 0; i < t->n; i++) {
        kfree(t->doc[i]->text);
        kfree(t->doc[i]);
    }
    kfree(t);
}

window_t *notepad_launch(const char *arg)
{
    window_t *w = wm_create("Notepad", ICON_NOTEPAD);
    if (!w)
        return NULL;
    tabs_t *t = kzalloc(sizeof *t);
    t->doc[0] = new_doc(t);
    t->n = 1;
    notepad_t *n = t->doc[0];
    w->data = n;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_key = key;
    w->on_mouse = mouse;
    w->on_command = command;
    w->on_close = on_close;
    w->on_destroy = destroy;
    wm_set_client_size(w, 560, 360 + TAB_H);
    if (arg && arg[0]) {
        if (fs_find(arg)) {
            open_file(w, arg);
        } else {
            char name[FS_PATH_MAX];
            fs_normalize(arg, name);
            if (fs_valid_name(fs_basename(name)))
                strlcpy(n->filename, name, sizeof n->filename);   /* a new file, saved on first Save */
        }
    }
    update_title(w);
    return w;
}
