/* RibOS - dialog boxes: messages, questions, a line of text, Run, Shut Down
 * and the Open / Save As file browser. One dialog is open at a time and it
 * takes all input until it is closed. */
#include "wm_internal.h"
#include "apps.h"
#include "fs.h"

#define BTN_W 75
#define BTN_H 23
#define MAX_LINES 16
#define FILE_ROWS 9
#define ROW 18

enum { D_MESSAGE, D_CONFIRM, D_PROMPT, D_RUN, D_SHUTDOWN, D_FILE, D_TURNOFF, D_LOGOFF, D_MSGBOX };
enum { B_OK, B_CANCEL, B_BROWSE, B_UP };

static struct {
    bool open;
    int kind, icon;
    char title[64];
    char text[600];
    int line_start[MAX_LINES], line_len[MAX_LINES], nlines;
    char label[64];
    char input[FS_PATH_MAX];
    int caret;
    void (*confirm_cb)(void *ctx, bool ok);
    void (*text_cb)(void *ctx, bool ok, const char *text);
    void (*id_cb)(void *ctx, int id);       /* D_MSGBOX */
    int user_ids[3];
    void *ctx;
    int x, y, w, h;
    int nbuttons;
    const char *labels[4];
    int ids[4];
    int pressed;                /* button held down, -1 none */
    bool moving;
    int move_dx, move_dy;
    int choice;                 /* Shut Down's radio buttons */
    bool secret;                /* a password: shown as dots */
    /* the file browser */
    bool save;
    char folder[FS_PATH_MAX];
    file_t *items[FS_MAX_FILES];
    int nitems, sel, top;
} dlg;

bool dlg_is_open(void) { return dlg.open; }
bool wm_dialog_open(void) { return dlg.open; }
void dlg_forget(window_t *w) { (void)w; }

/* ---- layout --------------------------------------------------------------------- */

static void wrap(int max_w)
{
    int pos = 0, len = strlen(dlg.text);
    dlg.nlines = 0;
    while (pos < len && dlg.nlines < MAX_LINES) {
        int end = pos, last_space = -1;
        while (end < len && dlg.text[end] != '\n' && gfx_text_width_n(dlg.text + pos, end - pos + 1) <= max_w) {
            if (dlg.text[end] == ' ')
                last_space = end;
            end++;
        }
        if (end < len && dlg.text[end] != '\n' && last_space > pos)
            end = last_space;
        if (end == pos)
            end++;
        dlg.line_start[dlg.nlines] = pos;
        dlg.line_len[dlg.nlines] = end - pos;
        dlg.nlines++;
        pos = end;
        if (pos < len && (dlg.text[pos] == '\n' || dlg.text[pos] == ' '))
            pos++;
    }
}

static int text_width_max(void)
{
    int w = 0;
    for (int i = 0; i < dlg.nlines; i++)
        w = MAX(w, gfx_text_width_n(dlg.text + dlg.line_start[i], dlg.line_len[i]));
    return w;
}

static void set_buttons(int n, const char *a, int ia, const char *b, int ib, const char *c, int ic)
{
    dlg.nbuttons = n;
    dlg.labels[0] = a, dlg.ids[0] = ia;
    dlg.labels[1] = b, dlg.ids[1] = ib;
    dlg.labels[2] = c, dlg.ids[2] = ic;
}

static void button_rect(int i, int *x, int *y)
{
    if (dlg.kind == D_TURNOFF || dlg.kind == D_LOGOFF) {    /* Cancel, bottom right */
        *x = dlg.x + dlg.w - BTN_W - 12;
        *y = dlg.y + dlg.h - BTN_H - 10;
        return;
    }
    if (dlg.kind == D_FILE) {               /* down the right-hand side */
        *x = dlg.x + dlg.w - BTN_W - 12;
        *y = dlg.y + dlg.h - 2 * (BTN_H + 6) - 6 + i * (BTN_H + 6);
        return;
    }
    int total = dlg.nbuttons * BTN_W + (dlg.nbuttons - 1) * 6;
    *x = dlg.x + (dlg.w - total) / 2 + i * (BTN_W + 6);
    *y = dlg.y + dlg.h - BTN_H - 12;
}

static int client_y(void) { return dlg.y + THIN_FRAME + TITLE_H + 1; }

static void list_rect(int *x, int *y, int *w, int *h)
{
    *x = dlg.x + 12;
    *y = client_y() + 36;
    *w = dlg.w - 24;
    *h = FILE_ROWS * ROW + 4;
}

static void open_common(int kind, const char *title, const char *text, int icon)
{
    bool keep_folder = kind == D_FILE;
    char folder[FS_PATH_MAX];
    strlcpy(folder, dlg.folder, sizeof folder);
    memset(&dlg, 0, sizeof dlg);
    if (keep_folder)
        strlcpy(dlg.folder, folder, sizeof dlg.folder);
    dlg.kind = kind;
    dlg.icon = icon;
    dlg.pressed = -1;
    strlcpy(dlg.title, title, sizeof dlg.title);
    strlcpy(dlg.text, text, sizeof dlg.text);
    menu_close();
    tooltip_hide();
}

static void place(int w, int h)
{
    dlg.w = MIN(w, scr_w - 20);
    dlg.h = h;
    dlg.x = (scr_w - dlg.w) / 2;
    dlg.y = MAX((wm_work_h() - dlg.h) / 3, 0);
    dlg.open = true;
    wm_invalidate();
}

static void open_box(int kind, const char *title, const char *text, int icon)
{
    open_common(kind, title, text, icon);
    wrap(360);
    int tw = MAX(text_width_max(), 160);
    if (kind == D_CONFIRM)
        set_buttons(2, "Yes", B_OK, "No", B_CANCEL, NULL, 0);
    else
        set_buttons(1, "OK", B_OK, NULL, 0, NULL, 0);
    int content_h = MAX(dlg.nlines * FONT_H, 32);
    place(MAX(tw + 80, dlg.nbuttons * (BTN_W + 6) + 40), TITLE_H + 6 + 20 + content_h + 20 + BTN_H + 14);
}

/* a message box with up to three buttons of the caller's choosing; cb gets
 * the id of the button pressed (Enter: the first, Esc: the last) */
void wm_msgbox(const char *title, const char *text, int icon, int n, const char *const *labels, const int *ids,
               void (*cb)(void *ctx, int id), void *ctx)
{
    open_common(D_MSGBOX, title, text, icon);
    wrap(360);
    n = CLAMP(n, 1, 3);
    dlg.nbuttons = n;
    for (int i = 0; i < n; i++) {
        dlg.labels[i] = labels[i];
        dlg.ids[i] = 100 + i;
        dlg.user_ids[i] = ids[i];
    }
    dlg.id_cb = cb;
    dlg.ctx = ctx;
    int tw = MAX(text_width_max(), 160);
    int content_h = MAX(dlg.nlines * FONT_H, 32);
    place(MAX(tw + 80, n * (BTN_W + 6) + 40), TITLE_H + 6 + 20 + content_h + 20 + BTN_H + 14);
}

void wm_message(const char *title, const char *text) { open_box(D_MESSAGE, title, text, ICON_INFO); }
void wm_message_icon(const char *title, const char *text, int icon) { open_box(D_MESSAGE, title, text, icon); }

void wm_confirm(const char *title, const char *text, void (*cb)(void *ctx, bool ok), void *ctx)
{
    open_box(D_CONFIRM, title, text, ICON_QUESTION);
    dlg.confirm_cb = cb;
    dlg.ctx = ctx;
}

void wm_prompt(const char *title, const char *label, const char *initial,
               void (*cb)(void *ctx, bool ok, const char *text), void *ctx)
{
    open_common(D_PROMPT, title, "", ICON_NONE);
    strlcpy(dlg.label, label, sizeof dlg.label);
    strlcpy(dlg.input, initial ? initial : "", sizeof dlg.input);
    dlg.caret = strlen(dlg.input);
    dlg.text_cb = cb;
    dlg.ctx = ctx;
    set_buttons(2, "OK", B_OK, "Cancel", B_CANCEL, NULL, 0);
    place(360, TITLE_H + 6 + 16 + FONT_H + 6 + 22 + 18 + BTN_H + 14);
}

void wm_prompt_secret(const char *title, const char *label,
                      void (*cb)(void *ctx, bool ok, const char *text), void *ctx)
{
    wm_prompt(title, label, "", cb, ctx);
    dlg.secret = true;
}

void wm_run_dialog(void)
{
    open_common(D_RUN, "Run", "Type the name of a program, folder or document, and RibOS will open it for you.",
                ICON_RUN);
    wrap(280);
    set_buttons(3, "OK", B_OK, "Cancel", B_CANCEL, "Browse...", B_BROWSE);
    place(370, TITLE_H + 6 + 16 + 40 + 16 + 22 + 18 + BTN_H + 14);
}

void wm_turn_off_dialog(void)
{
    open_common(D_TURNOFF, "Turn off RibOS", "", ICON_NONE);
    set_buttons(1, "Cancel", B_CANCEL, NULL, 0, NULL, 0);
    place(312, 198);
    dlg.y = (scr_h - dlg.h) / 2;
}

void wm_log_off_dialog(void)
{
    open_common(D_LOGOFF, "Log Off RibOS", "", ICON_NONE);
    set_buttons(1, "Cancel", B_CANCEL, NULL, 0, NULL, 0);
    place(312, 198);
    dlg.y = (scr_h - dlg.h) / 2;
}

void wm_shutdown_dialog(void)
{
    if (theme.xp && !theme.aero) {
        wm_turn_off_dialog();
        return;
    }
    open_common(D_SHUTDOWN, "Shut Down RibOS", "Are you sure you want to:", ICON_SHUTDOWN);
    set_buttons(2, "Yes", B_OK, "No", B_CANCEL, NULL, 0);
    place(330, TITLE_H + 6 + 16 + 20 + 2 * 22 + 20 + BTN_H + 14);
}

static void file_load(void)
{
    dlg.nitems = fs_list(dlg.folder, dlg.items, FS_MAX_FILES, false);
    dlg.sel = -1;
    dlg.top = 0;
}

void wm_file_dialog(bool save, const char *title, const char *folder, const char *name,
                    void (*cb)(void *ctx, bool ok, const char *path), void *ctx)
{
    open_common(D_FILE, title, "", ICON_NONE);
    dlg.save = save;
    if (folder)
        fs_normalize(folder, dlg.folder);
    if (!fs_is_dir(dlg.folder))
        dlg.folder[0] = 0;
    strlcpy(dlg.input, name ? name : "", sizeof dlg.input);
    dlg.caret = strlen(dlg.input);
    dlg.text_cb = cb;
    dlg.ctx = ctx;
    set_buttons(2, save ? "Save" : "Open", B_OK, "Cancel", B_CANCEL, NULL, 0);
    file_load();
    place(440, TITLE_H + 6 + 36 + FILE_ROWS * ROW + 4 + 12 + 2 * (BTN_H + 6) + 12);
}

/* ---- drawing ------------------------------------------------------------------------- */

static void draw_lines(int x, int y)
{
    for (int i = 0; i < dlg.nlines; i++)
        gfx_text_n(x, y + i * FONT_H, dlg.text + dlg.line_start[i], dlg.line_len[i], theme.button_text, COL_NONE);
}

static void folder_label(char *out, size_t n)
{
    if (!dlg.folder[0])
        strlcpy(out, "RibOS (C:)", n);
    else
        strlcpy(out, fs_basename(dlg.folder), n);
}

static void draw_file_browser(int cx, int cy)
{
    gfx_text(cx, cy + 3, "Look in:", theme.button_text, COL_NONE);
    char name[FS_PATH_MAX];
    folder_label(name, sizeof name);
    int fx = cx + 60, fw = dlg.w - 24 - 60 - 34;
    ui_sunken(fx, cy, fw, 22, theme.window);
    icon_draw_small(dlg.folder[0] ? ICON_FOLDER_OPEN : ICON_DRIVE, fx + 4, cy + 3);
    gfx_set_view(fx + 24, cy, fw - 28, 22);
    gfx_text_ellipsis(0, 3, fw - 28, name, false, theme.window_text);
    gfx_reset_view();
    /* "up one level" */
    int ux = fx + fw + 6;
    bool up_pressed = dlg.pressed == 10;
    ui_tool_button(ux, cy - 1, 28, 24, ICON_FOLDER, up_pressed, false);
    ui_arrow(ux + 13 + up_pressed, cy + 8 + up_pressed, 0, COL_BLACK);
    gfx_fill(ux + 12 + up_pressed, cy + 9 + up_pressed, 3, 7, COL_BLACK);

    int lx, ly, lw, lh;
    list_rect(&lx, &ly, &lw, &lh);
    ui_sunken(lx, ly, lw, lh, theme.window);
    bool scroll = dlg.nitems > FILE_ROWS;
    int rw = lw - 4 - (scroll ? SCROLLBAR_W : 0);
    gfx_set_view(lx + 2, ly + 2, rw, lh - 4);
    for (int r = 0; r < FILE_ROWS && dlg.top + r < dlg.nitems; r++) {
        file_t *f = dlg.items[dlg.top + r];
        int y = r * ROW;
        bool on = dlg.top + r == dlg.sel;
        icon_draw_small_ex(f->dir ? ICON_FOLDER : app_file_icon(f->name), 3, y + 1, on);
        const char *base = fs_basename(f->name);
        int tw = gfx_text_width(base);
        if (on)
            gfx_fill(22, y + 1, tw + 4, ROW - 2, theme.highlight);
        gfx_text(24, y + 1, base, on ? theme.highlight_text : theme.window_text, COL_NONE);
    }
    gfx_reset_view();
    if (scroll)
        ui_scrollbar(lx + lw - 2 - SCROLLBAR_W, ly + 2, lh - 4, dlg.nitems, FILE_ROWS, dlg.top);

    int ny = ly + lh + 12;
    gfx_text(cx, ny + 3, "File name:", theme.button_text, COL_NONE);
    ui_edit(cx + 72, ny, dlg.w - 24 - 72 - BTN_W - 12, dlg.input, dlg.caret);
}

/* the three (or two) big round buttons of Turn Off and Log Off */
static int big_count(void) { return dlg.kind == D_TURNOFF ? 3 : 2; }

static void big_rect(int i, int *x, int *y)
{
    int n = big_count();
    *x = dlg.x + dlg.w * (i + 1) / (n + 1) - 17;
    *y = dlg.y + 68;
}

static void big_button(int i, int x, int y)
{
    static const uint32_t off_colors[3][2] = { { 0xF5C060, 0xD7891C }, { 0xF07050, 0xC0300E }, { 0x6CCB6C, 0x2B8A2B } };
    static const uint32_t log_colors[2][2] = { { 0x6CCB6C, 0x2B8A2B }, { 0xF5C060, 0xD7891C } };
    const uint32_t *c = dlg.kind == D_TURNOFF ? off_colors[i] : log_colors[i];
    bool down = dlg.pressed == 20 + i;
    gfx_gradient(x + 1, y + 1, 32, 32, down ? c[1] : c[0], down ? c[0] : c[1]);
    ui_round_outline(x, y, 34, 34, COL_WHITE);
    ui_round_outline(x + 1, y + 1, 32, 32, color_mix(c[1], COL_BLACK, 60));
    int cx = x + 17, cy = y + 17;
    if (dlg.kind == D_TURNOFF && i == 0) {                  /* stand by: a moon */
        gfx_fill_circle(cx, cy, 9, COL_WHITE);
        gfx_fill_circle(cx + 5, cy - 3, 8, color_mix(c[0], c[1], 128));
    } else if (dlg.kind == D_TURNOFF && i == 1) {           /* turn off: the power sign */
        gfx_circle(cx, cy + 1, 9, COL_WHITE);
        gfx_circle(cx, cy + 1, 8, COL_WHITE);
        gfx_fill(cx - 3, cy - 10, 7, 6, color_mix(c[0], c[1], 110));
        gfx_fill(cx - 1, cy - 10, 3, 11, COL_WHITE);
    } else if (dlg.kind == D_TURNOFF) {                     /* restart: an arrow going round */
        gfx_circle(cx, cy, 9, COL_WHITE);
        gfx_circle(cx, cy, 8, COL_WHITE);
        gfx_fill(cx - 10, cy - 3, 8, 8, color_mix(c[0], c[1], 128));
        for (int k = 0; k < 5; k++)
            gfx_hline(cx - 13 + k, cy - 2 + k, 9 - 2 * k, COL_WHITE);
    } else if (i == 0) {                                    /* switch user */
        gfx_fill_circle(cx - 4, cy - 5, 4, COL_WHITE);
        gfx_fill(cx - 9, cy, 10, 9, COL_WHITE);
        gfx_fill_circle(cx + 5, cy - 3, 4, 0xDDF5DD);
        gfx_fill(cx + 1, cy + 2, 9, 7, 0xDDF5DD);
    } else {                                                /* log off: a key */
        gfx_fill_circle(cx - 5, cy, 5, COL_WHITE);
        gfx_fill(cx - 2, cy - 1, 13, 3, COL_WHITE);
        gfx_fill(cx + 6, cy + 2, 2, 4, COL_WHITE);
        gfx_fill(cx + 9, cy + 2, 2, 3, COL_WHITE);
    }
    static const char *const off_labels[3] = { "Stand By", "Turn Off", "Restart" };
    static const char *const log_labels[2] = { "Switch User", "Log Off" };
    const char *label = dlg.kind == D_TURNOFF ? off_labels[i] : log_labels[i];
    gfx_text(cx - gfx_text_width(label) / 2, y + 40, label, COL_WHITE, COL_NONE);
}

static void draw_big_box(void)
{
    int x = dlg.x, y = dlg.y, w = dlg.w, h = dlg.h;
    gfx_gradient(x, y, w, 48, 0x0E3BAA, 0x0A2E8C);
    gfx_text_font(&font_large, x + 14, y + 12, dlg.title, COL_WHITE);
    logo_draw(x + w - 44, y + 8, 32);
    gfx_gradient(x, y + 48, w, h - 96, 0x7891E0, 0x4F6FD6);
    gfx_hline(x, y + 48, w, 0xA7BEF0);
    gfx_fill(x, y + h - 48, w, 48, 0x0A2E8C);
    gfx_rect(x - 1, y - 1, w + 2, h + 2, 0x001A60);
    for (int i = 0; i < big_count(); i++) {
        int bx, by;
        big_rect(i, &bx, &by);
        big_button(i, bx, by);
    }
}

void dlg_draw(void)
{
    if (!dlg.open)
        return;
    gfx_reset_view();
    if (dlg.kind == D_TURNOFF || dlg.kind == D_LOGOFF) {
        gfx_grayscale(0, 0, scr_w, scr_h);
        draw_big_box();
        int bx, by;
        button_rect(0, &bx, &by);
        ui_button(bx, by, BTN_W, BTN_H, "Cancel", dlg.pressed == 0, false);
        return;
    }
    if (dlg.kind == D_SHUTDOWN) {               /* the rest of the screen dims */
        for (int y = 0; y < scr_h; y++)
            for (int x = (y & 1); x < scr_w; x += 2)
                gfx_pixel(x, y, COL_BLACK);
    }
    int x = dlg.x, y = dlg.y, w = dlg.w, h = dlg.h;
    wm_paint_window(x, y, w, h, dlg.title, ICON_NONE, true);

    int cx = x + 12, cy = client_y() + 16;
    switch (dlg.kind) {
    case D_MESSAGE:
    case D_CONFIRM:
    case D_MSGBOX:
        icon_draw(dlg.icon, cx, cy);
        draw_lines(cx + 52, cy + (dlg.nlines == 1 ? 8 : 0));
        break;
    case D_PROMPT:
        gfx_text(cx, cy, dlg.label, theme.button_text, COL_NONE);
        if (dlg.secret) {
            char stars[FS_PATH_MAX];
            int n = strlen(dlg.input);
            memset(stars, '*', n);
            stars[n] = 0;
            ui_edit(cx, cy + FONT_H + 6, w - 24, stars, dlg.caret);
        } else {
            ui_edit(cx, cy + FONT_H + 6, w - 24, dlg.input, dlg.caret);
        }
        break;
    case D_RUN:
        icon_draw(ICON_RUN, cx, cy);
        draw_lines(cx + 52, cy);
        gfx_text(cx, cy + 56 + 3, "Open:", theme.button_text, COL_NONE);
        ui_edit(cx + 52, cy + 56, w - 24 - 52, dlg.input, dlg.caret);
        break;
    case D_SHUTDOWN:
        icon_draw(ICON_SHUTDOWN, cx, cy);
        gfx_text(cx + 52, cy, dlg.text, theme.button_text, COL_NONE);
        ui_radio(cx + 56, cy + 24, "Shut down the computer?", dlg.choice == 0);
        ui_radio(cx + 56, cy + 46, "Restart the computer?", dlg.choice == 1);
        break;
    case D_FILE:
        draw_file_browser(cx, client_y() + 8);
        break;
    }
    for (int i = 0; i < dlg.nbuttons; i++) {
        int bxx, byy;
        button_rect(i, &bxx, &byy);
        ui_button(bxx, byy, BTN_W, BTN_H, dlg.labels[i], dlg.pressed == i, i == 0);
    }
}

/* ---- behaviour ------------------------------------------------------------------------ */

static void file_enter(const char *dir)
{
    strlcpy(dlg.folder, dir, sizeof dlg.folder);
    file_load();
    wm_invalidate();
}

static void file_up(void)
{
    char parent[FS_PATH_MAX];
    fs_dirname(dlg.folder, parent);
    file_enter(parent);
}

static void file_finished(const char *path);

static void finish(int id)
{
    int kind = dlg.kind;
    void (*ccb)(void *, bool) = dlg.confirm_cb;
    void (*tcb)(void *, bool, const char *) = dlg.text_cb;
    void *ctx = dlg.ctx;
    char input[FS_PATH_MAX];
    strlcpy(input, dlg.input, sizeof input);
    bool ok = id == B_OK;

    if (kind == D_FILE && ok) {
        /* a folder name opens the folder; anything else is the answer */
        char path[FS_PATH_MAX], norm[FS_PATH_MAX];
        fs_normalize(input, norm);
        if (!norm[0])
            return;
        fs_join(dlg.folder, norm, path);
        if (fs_is_dir(path)) {
            file_enter(path);
            dlg.input[0] = 0;
            dlg.caret = 0;
            return;
        }
        if (!dlg.save && !fs_find(path)) {
            char msg[200];
            ksnprintf(msg, sizeof msg, "%s\nFile not found. Check the file name and try again.", norm);
            dlg.open = false;
            wm_message_icon(dlg.title, msg, ICON_WARNING);
            return;
        }
        dlg.open = false;
        wm_invalidate();
        file_finished(path);
        if (tcb)
            tcb(ctx, true, path);
        return;
    }
    if (kind == D_RUN && id == B_BROWSE) {
        wm_file_dialog(false, "Browse", "", "", NULL, NULL);
        dlg.kind = D_FILE;
        dlg.text_cb = NULL;
        dlg.ctx = (void *)1;                    /* run what is chosen */
        return;
    }
    dlg.open = false;
    wm_invalidate();
    if (kind == D_MSGBOX) {
        int which = id >= 100 ? id - 100 : id == B_OK ? 0 : dlg.nbuttons - 1;
        if (dlg.id_cb)
            dlg.id_cb(ctx, dlg.user_ids[CLAMP(which, 0, 2)]);
        return;
    }
    if (kind == D_CONFIRM && ccb)
        ccb(ctx, ok);
    else if ((kind == D_PROMPT || kind == D_FILE) && tcb)
        tcb(ctx, ok, input);
    else if (kind == D_RUN && ok && input[0])
        shell_run(input);
    else if (kind == D_SHUTDOWN && ok)
        wm_end_session(dlg.choice == 1);
}

static void file_finished(const char *path)
{
    if (dlg.ctx == (void *)1 && !dlg.text_cb)       /* chosen from Run's Browse */
        app_open_file(path);
}

static void edit_key(int key)
{
    int len = strlen(dlg.input);
    if (key == KEY_BACKSPACE && dlg.caret > 0) {
        memmove(dlg.input + dlg.caret - 1, dlg.input + dlg.caret, len - dlg.caret + 1);
        dlg.caret--;
    } else if (key == KEY_DELETE && dlg.caret < len) {
        memmove(dlg.input + dlg.caret, dlg.input + dlg.caret + 1, len - dlg.caret);
    } else if (key == KEY_LEFT && dlg.caret > 0) {
        dlg.caret--;
    } else if (key == KEY_RIGHT && dlg.caret < len) {
        dlg.caret++;
    } else if (key == KEY_HOME) {
        dlg.caret = 0;
    } else if (key == KEY_END) {
        dlg.caret = len;
    } else if (key >= 32 && key < 127 && len < (int)sizeof dlg.input - 1) {
        memmove(dlg.input + dlg.caret + 1, dlg.input + dlg.caret, len - dlg.caret + 1);
        dlg.input[dlg.caret++] = key;
    }
}

static void file_select(int i)
{
    if (i < 0 || i >= dlg.nitems)
        return;
    dlg.sel = i;
    if (dlg.sel < dlg.top)
        dlg.top = dlg.sel;
    if (dlg.sel >= dlg.top + FILE_ROWS)
        dlg.top = dlg.sel - FILE_ROWS + 1;
    if (!dlg.items[i]->dir) {
        strlcpy(dlg.input, fs_basename(dlg.items[i]->name), sizeof dlg.input);
        dlg.caret = strlen(dlg.input);
    }
}

void dlg_key(int key, int mods)
{
    (void)mods;
    if (key == KEY_ESC) {
        finish(B_CANCEL);
        return;
    }
    if (key == KEY_ENTER) {
        if (dlg.kind == D_FILE && dlg.sel >= 0 && dlg.items[dlg.sel]->dir && !dlg.input[0]) {
            file_enter(dlg.items[dlg.sel]->name);
            return;
        }
        finish(B_OK);
        return;
    }
    switch (dlg.kind) {
    case D_SHUTDOWN:
        if (key == KEY_UP || key == KEY_DOWN)
            dlg.choice ^= 1;
        break;
    case D_FILE:
        if (key == KEY_UP || key == KEY_DOWN) {
            file_select(CLAMP(dlg.sel + (key == KEY_UP ? -1 : 1), 0, dlg.nitems - 1));
            break;
        }
        __attribute__((fallthrough));      /* typing goes to the file name */
    case D_PROMPT:
    case D_RUN:
        edit_key(key);
        break;
    }
    wm_invalidate();
}

static int button_at(int x, int y)
{
    for (int i = 0; i < dlg.nbuttons; i++) {
        int bx, by;
        button_rect(i, &bx, &by);
        if (ui_hit(x, y, bx, by, BTN_W, BTN_H))
            return i;
    }
    if (dlg.kind == D_FILE) {
        int fx = dlg.x + 12 + 60, fw = dlg.w - 24 - 60 - 34;
        if (ui_hit(x, y, fx + fw + 6, client_y() + 8 - 1, 28, 24))
            return 10;
    }
    return -1;
}

void dlg_press(bool dbl)
{
    int x = ptr_x, y = ptr_y;
    if (dlg.kind == D_TURNOFF || dlg.kind == D_LOGOFF) {
        for (int i = 0; i < big_count(); i++) {
            int bx, by;
            big_rect(i, &bx, &by);
            if (ui_hit(x, y, bx, by, 34, 34)) {
                dlg.pressed = 20 + i;
                wm_invalidate();
                return;
            }
        }
        dlg.pressed = button_at(x, y);
        wm_invalidate();
        return;
    }
    int cbx, cby;
    wm_close_button_xy(dlg.x, dlg.y, dlg.w, &cbx, &cby);
    if (ui_hit(x, y, cbx, cby, wm_button_w(), wm_button_h())) {
        finish(B_CANCEL);
        return;
    }
    if (ui_hit(x, y, dlg.x, dlg.y, dlg.w, THIN_FRAME + TITLE_H)) {
        dlg.moving = true;
        dlg.move_dx = x - dlg.x;
        dlg.move_dy = y - dlg.y;
        return;
    }
    if (dlg.kind == D_SHUTDOWN) {
        int cy = client_y() + 16;
        if (ui_hit(x, y, dlg.x + 60, cy + 24, 220, 20)) dlg.choice = 0;
        if (ui_hit(x, y, dlg.x + 60, cy + 46, 220, 20)) dlg.choice = 1;
    }
    if (dlg.kind == D_FILE) {
        int lx, ly, lw, lh;
        list_rect(&lx, &ly, &lw, &lh);
        if (dlg.nitems > FILE_ROWS) {
            int pos = ui_scrollbar_click(x, y, lx + lw - 2 - SCROLLBAR_W, ly + 2, lh - 4, dlg.nitems, FILE_ROWS, dlg.top);
            if (pos >= 0) {
                dlg.top = pos;
                wm_invalidate();
                return;
            }
        }
        if (ui_hit(x, y, lx + 2, ly + 2, lw - 4, lh - 4)) {
            int i = dlg.top + (y - ly - 2) / ROW;
            if (i < dlg.nitems) {
                file_select(i);
                if (dbl) {
                    if (dlg.items[i]->dir)
                        file_enter(dlg.items[i]->name);
                    else
                        finish(B_OK);
                    return;
                }
            }
            wm_invalidate();
            return;
        }
    }
    dlg.pressed = button_at(x, y);
    wm_invalidate();
}

void dlg_move(void)
{
    if (dlg.moving) {
        dlg.x = CLAMP(ptr_x - dlg.move_dx, -dlg.w + 40, scr_w - 40);
        dlg.y = CLAMP(ptr_y - dlg.move_dy, 0, scr_h - 40);
        wm_invalidate();
    }
}

void dlg_release(void)
{
    if (dlg.moving) {
        dlg.moving = false;
        return;
    }
    int was = dlg.pressed;
    dlg.pressed = -1;
    wm_invalidate();
    if (was >= 20) {                                        /* a big round button */
        int bx, by, kind = dlg.kind;
        big_rect(was - 20, &bx, &by);
        if (!ui_hit(ptr_x, ptr_y, bx, by, 34, 34))
            return;
        dlg.open = false;
        if (kind == D_TURNOFF && was == 20)
            wm_start_saver(1);
        else if (kind == D_TURNOFF)
            wm_end_session(was == 22);
        else if (was == 20)
            logon_start();
        else
            wm_log_off();
        return;
    }
    if (was < 0 || was != button_at(ptr_x, ptr_y))
        return;
    if (was == 10)
        file_up();
    else
        finish(dlg.ids[was]);
}
