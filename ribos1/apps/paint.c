/* RibOS - Paint: draw pictures with the 16 EGA colours. */
#include "apps.h"
#include "fs.h"

enum { CMD_NEW = 1, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_UNDO, CMD_CLEAR, CMD_EXIT };
static const menu_item_t file_items[] = {
    { "New", CMD_NEW }, { "Open...", CMD_OPEN }, { "Save", CMD_SAVE }, { "Save As...", CMD_SAVEAS },
    { "-", 0 }, { "Exit", CMD_EXIT },
};
static const menu_item_t edit_items[] = { { "Undo", CMD_UNDO }, { "Clear picture", CMD_CLEAR } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Edit", edit_items) };

enum { T_PENCIL, T_BRUSH, T_ERASER, T_SPRAY, T_LINE, T_BOX, T_FILLBOX, T_FILL, T_COUNT };
static const char *const tool_names[T_COUNT] = {
    "Pencil", "Brush", "Eraser", "Spray can", "Line", "Rectangle", "Filled rectangle", "Fill"
};

#define PIC_W 560
#define PIC_H 400
#define TOOLBAR_W 56
#define PALETTE_H 34
#define CANVAS_X (TOOLBAR_W + 4)
#define CANVAS_Y 4

typedef struct {
    uint32_t *pix, *undo;
    int tool, fg, bg;           /* colours are palette indices */
    bool drawing;
    int draw_color;
    int sx, sy, lx, ly;
    bool modified;
    char filename[FS_PATH_MAX];
} paint_t;

static void update_title(window_t *w)
{
    paint_t *p = w->data;
    char t[48];
    ksnprintf(t, sizeof t, "%s%s - Paint", p->filename[0] ? fs_basename(p->filename) : "Untitled", p->modified ? " *" : "");
    wm_set_title(w, t);
}

static void put(paint_t *p, int x, int y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < PIC_W && y < PIC_H)
        p->pix[y * PIC_W + x] = c;
}

static void dot(paint_t *p, int x, int y, int r, uint32_t c)
{
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r)
                put(p, x + dx, y + dy, c);
}

static void line(paint_t *p, int x0, int y0, int x1, int y1, int r, uint32_t c)
{
    int dx = ABS_DIFF(x1, x0), sx = x0 < x1 ? 1 : -1;
    int dy = -ABS_DIFF(y1, y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (r)
            dot(p, x0, y0, r, c);
        else
            put(p, x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void box(paint_t *p, int x0, int y0, int x1, int y1, bool filled, uint32_t c)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (filled || y == y0 || y == y1 || x == x0 || x == x1)
                put(p, x, y, c);
}

static void flood(paint_t *p, int x, int y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= PIC_W || y >= PIC_H)
        return;
    uint32_t target = p->pix[y * PIC_W + x];
    if (target == c)
        return;
    uint32_t *stack = kmalloc(PIC_W * PIC_H * sizeof(uint32_t));
    if (!stack)
        return;
    int sp = 0;
    stack[sp++] = y * PIC_W + x;
    while (sp) {
        int i = stack[--sp];
        int px = i % PIC_W, py = i / PIC_W;
        int l = px, r = px;
        while (l > 0 && p->pix[py * PIC_W + l - 1] == target) l--;
        while (r < PIC_W - 1 && p->pix[py * PIC_W + r + 1] == target) r++;
        for (int xx = l; xx <= r; xx++) {
            p->pix[py * PIC_W + xx] = c;
            for (int dy = -1; dy <= 1; dy += 2) {
                int ny = py + dy;
                if (ny < 0 || ny >= PIC_H)
                    continue;
                int j = ny * PIC_W + xx;
                /* push only the first pixel of each run */
                if (p->pix[j] == target && (xx == l || p->pix[j - 1] != target) && sp < PIC_W * PIC_H)
                    stack[sp++] = j;
            }
        }
    }
    kfree(stack);
}

/* ---- drawing the window ------------------------------------------------------ */

static void tool_icon(int t, int x, int y)
{
    switch (t) {
    case T_PENCIL:  gfx_line(x + 4, y + 16, x + 16, y + 4, COL_BLACK); gfx_line(x + 5, y + 16, x + 17, y + 4, COL_BLACK); break;
    case T_BRUSH:   gfx_fill_circle(x + 10, y + 10, 5, COL_BLACK); break;
    case T_ERASER:  gfx_fill(x + 4, y + 6, 13, 9, COL_WHITE); gfx_rect(x + 4, y + 6, 13, 9, COL_BLACK); break;
    case T_SPRAY:
        for (int i = 0; i < 14; i++)
            gfx_pixel(x + 10 + (int)(rand32() % 11) - 5, y + 10 + (int)(rand32() % 11) - 5, COL_BLACK);
        break;
    case T_LINE:    gfx_line(x + 4, y + 16, x + 16, y + 4, COL_BLACK); break;
    case T_BOX:     gfx_rect(x + 4, y + 5, 13, 11, COL_BLACK); break;
    case T_FILLBOX: gfx_fill(x + 4, y + 5, 13, 11, COL_DARKGRAY); gfx_rect(x + 4, y + 5, 13, 11, COL_BLACK); break;
    case T_FILL:
        for (int i = 0; i < 6; i++)
            gfx_hline(x + 10 - i, y + 4 + i * 2, 2 * i + 1, COL_BLACK), gfx_hline(x + 10 - i, y + 5 + i * 2, 2 * i + 1, COL_BLACK);
        gfx_fill(x + 4, y + 16, 13, 2, COL_BLUE);
        break;
    }
}

static void paint(window_t *w)
{
    paint_t *p = w->data;
    int ch = w->ch - PALETTE_H;
    gfx_fill(0, 0, TOOLBAR_W, ch, COL_WHITE);
    gfx_vline(TOOLBAR_W, 0, ch, COL_BLACK);
    for (int t = 0; t < T_COUNT; t++) {
        int x = 4 + (t % 2) * 24, y = 4 + (t / 2) * 24;
        gfx_round_rect(x, y, 22, 22, COL_BLACK, t == p->tool ? COL_LIGHTCYAN : COL_WHITE);
        if (t == p->tool)
            gfx_rect(x + 1, y + 1, 20, 20, COL_BLACK);
        tool_icon(t, x + 1, y + 1);
    }
    gfx_text(4, 108, "Tool:", COL_DARKGRAY, COL_NONE);
    char name[8];
    strlcpy(name, tool_names[p->tool], sizeof name);
    gfx_text(4, 124, name, COL_BLACK, COL_NONE);

    gfx_dither(TOOLBAR_W + 1, 0, w->cw - TOOLBAR_W - 1, ch, COL_LIGHTGRAY, COL_DARKGRAY);
    gfx_set_view(w->cx + TOOLBAR_W + 1, w->cy, w->cw - TOOLBAR_W - 1, ch);
    gfx_fill(CANVAS_X - TOOLBAR_W + 1, CANVAS_Y + 2, PIC_W, PIC_H, COL_BLACK);    /* shadow */
    gfx_blit(CANVAS_X - TOOLBAR_W - 1, CANVAS_Y, PIC_W, PIC_H, p->pix, PIC_W);
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);

    int py = w->ch - PALETTE_H;
    gfx_hline(0, py, w->cw, COL_BLACK);
    gfx_fill(0, py + 1, w->cw, PALETTE_H - 1, COL_WHITE);
    /* current colours: foreground square over background square */
    gfx_fill(12, py + 10, 18, 18, ega_palette[p->bg]);
    gfx_rect(12, py + 10, 18, 18, COL_BLACK);
    gfx_fill(4, py + 4, 18, 18, ega_palette[p->fg]);
    gfx_rect(4, py + 4, 18, 18, COL_BLACK);
    for (int i = 0; i < 16; i++) {
        int x = TOOLBAR_W + 8 + i * 22;
        gfx_fill(x, py + 6, 20, 22, ega_palette[i]);
        gfx_rect(x, py + 6, 20, 22, COL_BLACK);
    }
}

/* ---- input ---------------------------------------------------------------------- */

static void save_undo(paint_t *p) { memcpy(p->undo, p->pix, PIC_W * PIC_H * 4); }

static void mark_modified(window_t *w)
{
    paint_t *p = w->data;
    if (!p->modified) {
        p->modified = true;
        update_title(w);
    }
}

static void stroke(paint_t *p, int x, int y, bool first)
{
    uint32_t c = ega_palette[p->draw_color];
    switch (p->tool) {
    case T_PENCIL:  line(p, p->lx, p->ly, x, y, 0, c); break;
    case T_BRUSH:   line(p, p->lx, p->ly, x, y, 3, c); break;
    case T_ERASER:  line(p, p->lx, p->ly, x, y, 7, ega_palette[p->bg]); break;
    case T_SPRAY:
        for (int i = 0; i < 18; i++) {
            int dx = (int)(rand32() % 21) - 10, dy = (int)(rand32() % 21) - 10;
            if (dx * dx + dy * dy <= 100)
                put(p, x + dx, y + dy, c);
        }
        break;
    case T_LINE:
    case T_BOX:
    case T_FILLBOX:
        memcpy(p->pix, p->undo, PIC_W * PIC_H * 4);
        if (p->tool == T_LINE)
            line(p, p->sx, p->sy, x, y, 0, c);
        else
            box(p, p->sx, p->sy, x, y, p->tool == T_FILLBOX, c);
        break;
    case T_FILL:
        if (first)
            flood(p, x, y, c);
        break;
    }
    p->lx = x;
    p->ly = y;
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    paint_t *p = w->data;
    int py = w->ch - PALETTE_H;
    int cx = x - CANVAS_X, cy = y - CANVAS_Y;
    if (ev == EV_DOWN || ev == EV_DBLCLICK) {
        if (y >= py) {
            int i = (x - TOOLBAR_W - 8) / 22;
            if (x >= TOOLBAR_W + 8 && i >= 0 && i < 16) {
                if (buttons & MOUSE_RIGHT) p->bg = i;
                else p->fg = i;
            }
            return;
        }
        if (x < TOOLBAR_W) {
            for (int t = 0; t < T_COUNT; t++)
                if (ui_hit(x, y, 4 + (t % 2) * 24, 4 + (t / 2) * 24, 22, 22))
                    p->tool = t;
            return;
        }
        if (cx < 0 || cy < 0 || cx >= PIC_W || cy >= PIC_H)
            return;
        save_undo(p);
        p->drawing = true;
        p->draw_color = (buttons & MOUSE_RIGHT) ? p->bg : p->fg;
        p->sx = p->lx = cx;
        p->sy = p->ly = cy;
        stroke(p, cx, cy, true);
        mark_modified(w);
    } else if (ev == EV_MOVE && p->drawing) {
        stroke(p, cx, cy, false);
        wm_invalidate();
    } else if (ev == EV_UP) {
        p->drawing = false;
    }
}

static void key(window_t *w, int k, int mods)
{
    paint_t *p = w->data;
    if ((mods & MOD_CTRL) && (k == 'z' || k == 'Z'))
        w->on_command(w, CMD_UNDO);
    else if ((mods & MOD_CTRL) && (k == 's' || k == 'S'))
        w->on_command(w, CMD_SAVE);
    else if (k >= '1' && k <= '8')
        p->tool = k - '1';
}

/* ---- files: "RPIC" + u16 width + u16 height + run-length encoded colour indices -- */

static int palette_index(uint32_t c)
{
    for (int i = 0; i < 16; i++)
        if (ega_palette[i] == c)
            return i;
    return 0;
}

static bool save(window_t *w, const char *name)
{
    paint_t *p = w->data;
    char norm[FS_PATH_MAX];
    fs_normalize(name, norm);
    if (!strchr(fs_basename(norm), '.') && strlen(norm) + 4 < FS_PATH_MAX)
        strcat(norm, ".pic");
    if (!fs_valid_name(fs_basename(norm))) {
        wm_message_icon("Save As", "That is not a valid file name.", ICON_ERROR);
        return false;
    }
    uint8_t *buf = kmalloc(8 + PIC_W * PIC_H * 2);
    if (!buf)
        return false;
    memcpy(buf, "RPIC", 4);
    buf[4] = PIC_W & 0xFF; buf[5] = PIC_W >> 8;
    buf[6] = PIC_H & 0xFF; buf[7] = PIC_H >> 8;
    int n = 8, total = PIC_W * PIC_H;
    for (int i = 0; i < total;) {
        int c = palette_index(p->pix[i]), run = 1;
        while (i + run < total && run < 255 && p->pix[i + run] == p->pix[i])
            run++;
        buf[n++] = run;
        buf[n++] = c;
        i += run;
    }
    bool ok = fs_write(norm, buf, n) != NULL;
    kfree(buf);
    if (!ok) {
        wm_message("Save", "The picture could not be saved: the disk is full.");
        return false;
    }
    strlcpy(p->filename, norm, sizeof p->filename);
    p->modified = false;
    update_title(w);
    files_changed();
    return true;
}

static void clear(paint_t *p)
{
    for (int i = 0; i < PIC_W * PIC_H; i++)
        p->pix[i] = COL_WHITE;
}

static bool load(window_t *w, const char *name)
{
    paint_t *p = w->data;
    file_t *f = fs_find(name);
    if (!f || f->size < 8 || memcmp(f->data, "RPIC", 4)) {
        wm_message_icon("Open", "That file is not a RibOS picture.", ICON_WARNING);
        return false;
    }
    int fw = f->data[4] | f->data[5] << 8, fh = f->data[6] | f->data[7] << 8;
    clear(p);
    int x = 0, y = 0;
    for (uint32_t i = 8; i + 1 < f->size && y < fh; i += 2) {
        int run = f->data[i];
        uint32_t c = ega_palette[f->data[i + 1] & 15];
        while (run-- > 0 && y < fh) {
            put(p, x, y, c);
            if (++x == fw) {
                x = 0;
                y++;
            }
        }
    }
    strlcpy(p->filename, f->name, sizeof p->filename);
    p->modified = false;
    save_undo(p);
    update_title(w);
    return true;
}

static void saveas_cb(void *ctx, bool ok, const char *text) { if (ok && text[0]) save(ctx, text); }
static void open_cb(void *ctx, bool ok, const char *text) { if (ok && text[0]) load(ctx, text); }

static void discard_cb(void *ctx, bool ok)
{
    window_t *w = ctx;
    paint_t *p = w->data;
    int cmd = (int)p->sx;   /* pending command stashed in sx while asking */
    if (!ok)
        return;
    p->modified = false;
    if (cmd == CMD_EXIT)
        wm_destroy(w);
    else if (cmd == CMD_NEW) {
        clear(p);
        save_undo(p);
        p->filename[0] = 0;
        update_title(w);
    } else if (cmd == CMD_OPEN)
        {
            char dir[FS_PATH_MAX];
            fs_dirname(p->filename, dir);
            wm_file_dialog(false, "Open", p->filename[0] ? dir : "Documents", "", open_cb, w);
        }
}

static void command(window_t *w, int cmd)
{
    paint_t *p = w->data;
    switch (cmd) {
    case CMD_NEW:
    case CMD_OPEN:
    case CMD_EXIT:
        p->sx = cmd;
        if (p->modified)
            wm_confirm("Paint", "The picture has unsaved changes. Continue without saving them?", discard_cb, w);
        else
            discard_cb(w, true);
        break;
    case CMD_SAVE:
        if (p->filename[0]) {
            save(w, p->filename);
            break;
        }
        /* fall through */
    case CMD_SAVEAS:
        {
            char dir[FS_PATH_MAX];
            fs_dirname(p->filename, dir);
            wm_file_dialog(true, "Save As", p->filename[0] ? dir : "Documents",
                           p->filename[0] ? fs_basename(p->filename) : "Untitled.pic", saveas_cb, w);
        }
        break;
    case CMD_UNDO: {
        uint32_t *t = p->pix;
        p->pix = p->undo;
        p->undo = t;
        mark_modified(w);
        break;
    }
    case CMD_CLEAR:
        save_undo(p);
        clear(p);
        mark_modified(w);
        break;
    }
}

static bool on_close(window_t *w)
{
    command(w, CMD_EXIT);
    return false;
}

static void destroy(window_t *w)
{
    paint_t *p = w->data;
    kfree(p->pix);
    kfree(p->undo);
    kfree(p);
}

window_t *paint_launch(const char *arg)
{
    paint_t *p = kzalloc(sizeof *p);
    p->pix = kmalloc(PIC_W * PIC_H * 4);
    p->undo = kmalloc(PIC_W * PIC_H * 4);
    if (!p->pix || !p->undo) {
        kfree(p->pix);
        kfree(p->undo);
        kfree(p);
        wm_message("Paint", "There is not enough memory to start Paint.");
        return NULL;
    }
    window_t *w = wm_create("Paint", ICON_PAINT);
    if (!w) {
        kfree(p->pix);
        kfree(p->undo);
        kfree(p);
        return NULL;
    }
    clear(p);
    save_undo(p);
    p->fg = 0;
    p->bg = 15;
    p->tool = T_BRUSH;
    w->data = p;
    w->menus = menus;
    w->nmenus = ARRAY_SIZE(menus);
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_command = command;
    w->on_close = on_close;
    w->on_destroy = destroy;
    wm_set_client_size(w, CANVAS_X + PIC_W + 8, CANVAS_Y + PIC_H + 8 + PALETTE_H);
    wm_move(w, 20, 10);
    if (arg && arg[0])
        load(w, arg);
    update_title(w);
    return w;
}
