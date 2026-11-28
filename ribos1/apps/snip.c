/* RibOS - the Snipping Tool, and the Photo Viewer.
 *
 * New snip: the screen freezes, slightly whitened, and you drag a rectangle
 * around what you want. The snip opens in a window where you can draw on it
 * with a red pen or a yellow highlighter and save it as a BMP picture. The
 * same window shows BMP pictures opened from Explorer (Photo Viewer). */
#include "apps.h"
#include "fs.h"

#define TOOL_H 34

enum { CMD_NEW = 1, CMD_SAVE, CMD_PEN, CMD_HIGHLIGHT, CMD_ERASE, CMD_CLOSE, CMD_ABOUT };
static const menu_item_t file_items[] = { { "New Snip\tCtrl+N", CMD_NEW }, { "Save As...\tCtrl+S", CMD_SAVE },
                                          { "-", 0 }, { "Exit", CMD_CLOSE } };
static const menu_item_t tools_items[] = { { "Red Pen", CMD_PEN }, { "Highlighter", CMD_HIGHLIGHT },
                                           { "Eraser (undo all ink)", CMD_ERASE } };
static const menu_item_t help_items[] = { { "About Snipping Tool", CMD_ABOUT } };
static const menu_t menus[] = { MENU("File", file_items), MENU("Tools", tools_items), MENU("Help", help_items) };

typedef struct {
    uint32_t *pix, *orig;           /* the picture, and as it was before any ink */
    int w, h;
    int tool;                       /* 0 none, CMD_PEN, CMD_HIGHLIGHT */
    int lx, ly;
    bool drawing, viewer;
    int countdown;                  /* ticks until the screen is captured */
    char path[FS_PATH_MAX];
} snip_t;

/* ---- BMP pictures --------------------------------------------------------------- */

static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static uint32_t get32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t get16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static bool save_bmp(const char *path, const uint32_t *pix, int w, int h)
{
    int row = (w * 3 + 3) & ~3;
    uint32_t size = 54 + row * h;
    uint8_t *b = kzalloc(size);
    if (!b)
        return false;
    b[0] = 'B';
    b[1] = 'M';
    put32(b + 2, size);
    put32(b + 10, 54);
    put32(b + 14, 40);
    put32(b + 18, w);
    put32(b + 22, h);
    put16(b + 26, 1);
    put16(b + 28, 24);
    put32(b + 34, row * h);
    put32(b + 38, 2835);
    put32(b + 42, 2835);
    for (int y = 0; y < h; y++) {
        uint8_t *r = b + 54 + (h - 1 - y) * row;        /* bottom row first */
        for (int x = 0; x < w; x++) {
            uint32_t c = pix[y * w + x];
            r[3 * x] = c;
            r[3 * x + 1] = c >> 8;
            r[3 * x + 2] = c >> 16;
        }
    }
    bool ok = fs_write(path, b, size) != NULL;
    kfree(b);
    files_changed();
    return ok;
}

static uint32_t *load_bmp(const char *path, int *w, int *h)
{
    file_t *f = fs_find(path);
    if (!f || f->size < 54 || f->data[0] != 'B' || f->data[1] != 'M')
        return NULL;
    const uint8_t *d = f->data;
    uint32_t off = get32(d + 10);
    int bw = (int)get32(d + 18), bh = (int)get32(d + 22), bpp = get16(d + 28);
    bool up = bh > 0;
    if (bh < 0)
        bh = -bh;
    if (bw <= 0 || bh <= 0 || bw > 4096 || bh > 4096 || get32(d + 30) > 3 || (bpp != 24 && bpp != 32 && bpp != 8))
        return NULL;
    int row = ((bw * bpp + 31) / 32) * 4;
    if (off + (uint64_t)row * bh > f->size)
        return NULL;
    uint32_t *pix = kmalloc(bw * bh * 4);
    if (!pix)
        return NULL;
    const uint8_t *pal = d + 14 + get32(d + 14);
    for (int y = 0; y < bh; y++) {
        const uint8_t *r = d + off + (up ? bh - 1 - y : y) * row;
        for (int x = 0; x < bw; x++) {
            uint32_t c;
            if (bpp == 8)
                c = pal[r[x] * 4] | (pal[r[x] * 4 + 1] << 8) | (pal[r[x] * 4 + 2] << 16);
            else
                c = r[x * (bpp / 8)] | (r[x * (bpp / 8) + 1] << 8) | (r[x * (bpp / 8) + 2] << 16);
            pix[y * bw + x] = c;
        }
    }
    *w = bw;
    *h = bh;
    return pix;
}

/* ---- the overlay you drag a rectangle on ----------------------------------------- */

static struct { uint32_t *shot; int x0, y0, x1, y1; bool dragging; window_t *owner; } ov;

static void ov_paint(window_t *w)
{
    if (!ov.shot)
        return;
    gfx_blit(0, 0, scr_w, scr_h, ov.shot, scr_w);
    int x = MIN(ov.x0, ov.x1), y = MIN(ov.y0, ov.y1), rw = ABS_DIFF(ov.x0, ov.x1), rh = ABS_DIFF(ov.y0, ov.y1);
    /* everything but the selection is whitened */
    if (!ov.dragging) {
        gfx_fill_alpha(0, 0, scr_w, scr_h, COL_WHITE, 110);
        const char *hint = "Drag around the area you want to capture. Esc cancels.";
        int tw = gfx_text_width(hint);
        gfx_round_alpha((scr_w - tw) / 2 - 12, 12, tw + 24, 28, 5, COL_BLACK, 150);
        gfx_text((scr_w - tw) / 2, 18, hint, COL_WHITE, COL_NONE);
        return;
    }
    gfx_fill_alpha(0, 0, scr_w, y, COL_WHITE, 110);
    gfx_fill_alpha(0, y + rh, scr_w, scr_h - y - rh, COL_WHITE, 110);
    gfx_fill_alpha(0, y, x, rh, COL_WHITE, 110);
    gfx_fill_alpha(x + rw, y, scr_w - x - rw, rh, COL_WHITE, 110);
    gfx_rect(x - 1, y - 1, rw + 2, rh + 2, 0xE02020);
}

static window_t *open_editor(uint32_t *pix, int w, int h, const char *title, const char *path);

static void ov_finish(window_t *w, bool ok)
{
    int x = MIN(ov.x0, ov.x1), y = MIN(ov.y0, ov.y1), rw = ABS_DIFF(ov.x0, ov.x1), rh = ABS_DIFF(ov.y0, ov.y1);
    uint32_t *cut = NULL;
    if (ok && rw > 2 && rh > 2 && ov.shot) {
        cut = kmalloc(rw * rh * 4);
        if (cut)
            for (int j = 0; j < rh; j++)
                memcpy(cut + j * rw, ov.shot + (y + j) * scr_w + x, rw * 4);
    }
    kfree(ov.shot);
    ov.shot = NULL;
    window_t *owner = ov.owner;
    wm_close(w);
    if (cut)
        open_editor(cut, rw, rh, "Snipping Tool", NULL);
    else if (owner)
        wm_switch_to(owner);
}

static void ov_mouse(window_t *w, int ev, int x, int y, int buttons)
{
    if (ev == EV_DOWN) {
        ov.x0 = ov.x1 = x;
        ov.y0 = ov.y1 = y;
        ov.dragging = true;
    } else if (ev == EV_MOVE && ov.dragging) {
        ov.x1 = CLAMP(x, 0, scr_w);
        ov.y1 = CLAMP(y, 0, scr_h);
    } else if (ev == EV_UP && ov.dragging) {
        ov.dragging = false;
        ov_finish(w, true);
        return;
    }
    wm_invalidate();
}

static void ov_key(window_t *w, int k, int mods)
{
    if (k == KEY_ESC)
        ov_finish(w, false);
}

static void start_overlay(window_t *owner)
{
    kfree(ov.shot);
    ov.shot = kmalloc(scr_w * scr_h * 4);
    if (!ov.shot)
        return;
    gfx_copy_screen(ov.shot);
    window_t *w = wm_create("Snipping Tool", ICON_SNIP);
    if (!w)
        return;
    ov.owner = owner;
    ov.dragging = false;
    w->frameless = true;
    w->no_taskbar = true;
    w->resizable = false;
    w->want_moves = true;
    w->bg = COL_NONE;
    w->on_paint = ov_paint;
    w->on_mouse = ov_mouse;
    w->on_key = ov_key;
    w->x = w->y = 0;
    w->w = scr_w;
    w->h = scr_h;
    wm_move(w, 0, 0);
    wm_set_client_size(w, scr_w, scr_h);
    wm_focus(w);
}

/* ---- the editor ------------------------------------------------------------------------ */

static void ed_paint(window_t *w)
{
    snip_t *s = w->data;
    gfx_gradient(0, 0, w->cw, TOOL_H, 0xF5F8FC, 0xDDE6F1);
    gfx_hline(0, TOOL_H - 1, w->cw, 0xA9B8CC);
    static const char *const labels[] = { "New", "Save", "Pen", "Highlighter", "Erase" };
    static const int cmds[] = { CMD_NEW, CMD_SAVE, CMD_PEN, CMD_HIGHLIGHT, CMD_ERASE };
    int x = 6;
    for (int i = 0; i < 5; i++) {
        if (s->viewer && i >= 2)
            break;
        int bw = gfx_text_width(labels[i]) + 30;
        bool on = s->tool == cmds[i];
        if (on) {
            gfx_fill(x, 5, bw, 24, 0xCDE6F7);
            gfx_rect(x, 5, bw, 24, 0x7DA2CE);
        }
        int icon = i == 0 ? ICON_SNIP : i == 1 ? ICON_DOCUMENTS : i == 2 ? ICON_PAINT : i == 3 ? ICON_STICKY : ICON_TRASH;
        icon_draw_small(icon, x + 4, 9);
        gfx_text(x + 24, 9, labels[i], COL_BLACK, COL_NONE);
        x += bw + 4;
    }
    int ah = w->ch - TOOL_H;
    gfx_fill(0, TOOL_H, w->cw, ah, s->viewer ? 0xE8EDF4 : 0x8A9AB0);
    if (!s->pix)
        return;
    /* shrunk to fit if it is bigger than the window */
    int dw = s->w, dh = s->h;
    if (dw > w->cw - 16 || dh > ah - 16) {
        int sw = (w->cw - 16) * 1024 / dw, sh = (ah - 16) * 1024 / dh, k = MIN(sw, sh);
        dw = dw * k / 1024;
        dh = dh * k / 1024;
    }
    int px = (w->cw - dw) / 2, py = TOOL_H + (ah - dh) / 2;
    if (dw == s->w && dh == s->h)
        gfx_blit(px, py, dw, dh, s->pix, s->w);
    else
        gfx_blit_scaled(px, py, dw, dh, s->pix, s->w, s->h);
    gfx_rect(px - 1, py - 1, dw + 2, dh + 2, 0x505A68);
}

static void image_xy(window_t *w, snip_t *s, int x, int y, int *ix, int *iy)
{
    int ah = w->ch - TOOL_H;
    *ix = x - (w->cw - s->w) / 2;
    *iy = y - TOOL_H - (ah - s->h) / 2;
}

static void ink(snip_t *s, int x0, int y0, int x1, int y1)
{
    int steps = MAX(ABS_DIFF(x0, x1), ABS_DIFF(y0, y1)) + 1;
    for (int i = 0; i <= steps; i++) {
        int x = x0 + (x1 - x0) * i / steps, y = y0 + (y1 - y0) * i / steps;
        int r = s->tool == CMD_HIGHLIGHT ? 6 : 1;
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                int px = x + dx, py = y + dy;
                if (px < 0 || py < 0 || px >= s->w || py >= s->h)
                    continue;
                uint32_t *p = &s->pix[py * s->w + px];
                if (s->tool == CMD_PEN)
                    *p = 0xE02020;
                else {                              /* the highlighter tints what was there */
                    uint32_t o = s->orig[py * s->w + px];
                    *p = color_mix(o, 0xFFF000, 110);
                }
            }
    }
}

static void save_done(void *ctx, bool ok, const char *path)
{
    window_t *w = ctx;
    snip_t *s = w->data;
    if (!ok || !path || !path[0])
        return;
    char p[FS_PATH_MAX];
    strlcpy(p, path, sizeof p);
    const char *dot = strrchr(fs_basename(p), '.');
    if (!dot)
        strlcat(p, ".bmp", sizeof p);
    if (!save_bmp(p, s->pix, s->w, s->h))
        wm_message_icon("Snipping Tool", "The picture could not be saved.", ICON_ERROR);
    else
        strlcpy(s->path, p, sizeof s->path);
}

static void ed_command(window_t *w, int cmd)
{
    snip_t *s = w->data;
    switch (cmd) {
    case CMD_NEW:
        wm_minimize(w);
        s->countdown = 3;               /* let the screen draw itself without us first */
        break;
    case CMD_SAVE:
        if (s->pix)
            wm_file_dialog(true, "Save As", "Documents", "Snip.bmp", save_done, w);
        break;
    case CMD_PEN:
    case CMD_HIGHLIGHT:
        s->tool = s->tool == cmd ? 0 : cmd;
        break;
    case CMD_ERASE:
        if (s->pix && s->orig)
            memcpy(s->pix, s->orig, s->w * s->h * 4);
        break;
    case CMD_CLOSE:
        wm_close(w);
        break;
    case CMD_ABOUT:
        wm_message_icon("About Snipping Tool", "Snipping Tool for RibOS 10\n\nCapture part of the screen, draw on it "
                                               "and save it as a BMP picture.", ICON_SNIP);
        break;
    }
    wm_invalidate();
}

static void ed_mouse(window_t *w, int ev, int x, int y, int buttons)
{
    snip_t *s = w->data;
    if (ev == EV_DOWN && y < TOOL_H) {
        static const char *const labels[] = { "New", "Save", "Pen", "Highlighter", "Erase" };
        static const int cmds[] = { CMD_NEW, CMD_SAVE, CMD_PEN, CMD_HIGHLIGHT, CMD_ERASE };
        int bx = 6;
        for (int i = 0; i < 5 && !(s->viewer && i >= 2); i++) {
            int bw = gfx_text_width(labels[i]) + 30;
            if (x >= bx && x < bx + bw) {
                ed_command(w, cmds[i]);
                return;
            }
            bx += bw + 4;
        }
        return;
    }
    if (!s->tool || !s->pix)
        return;
    int ix, iy;
    image_xy(w, s, x, y, &ix, &iy);
    if (ev == EV_DOWN) {
        s->drawing = true;
        s->lx = ix;
        s->ly = iy;
        ink(s, ix, iy, ix, iy);
    } else if (ev == EV_MOVE && s->drawing) {
        ink(s, s->lx, s->ly, ix, iy);
        s->lx = ix;
        s->ly = iy;
    } else if (ev == EV_UP) {
        s->drawing = false;
    }
    wm_invalidate();
}

static void ed_key(window_t *w, int k, int mods)
{
    if ((mods & MOD_CTRL) && (k == 'n' || k == 'N'))
        ed_command(w, CMD_NEW);
    else if ((mods & MOD_CTRL) && (k == 's' || k == 'S'))
        ed_command(w, CMD_SAVE);
}

static void ed_tick(window_t *w)
{
    snip_t *s = w->data;
    if (s->countdown && --s->countdown == 0)
        start_overlay(w);
}

static void ed_destroy(window_t *w)
{
    snip_t *s = w->data;
    kfree(s->pix);
    kfree(s->orig);
    kfree(s);
}

static window_t *open_editor(uint32_t *pix, int w_, int h_, const char *title, const char *path)
{
    window_t *w = wm_create(title, path ? ICON_PICTURES : ICON_SNIP);
    if (!w) {
        kfree(pix);
        return NULL;
    }
    snip_t *s = kzalloc(sizeof *s);
    w->data = s;
    w->app = app_find(path ? "PHOTOS.EXE" : "SNIP.EXE");
    w->menus = path ? NULL : menus;
    w->nmenus = path ? 0 : ARRAY_SIZE(menus);
    w->on_paint = ed_paint;
    w->on_mouse = ed_mouse;
    w->on_key = ed_key;
    w->on_command = ed_command;
    w->on_tick = ed_tick;
    w->on_destroy = ed_destroy;
    w->want_moves = true;
    s->viewer = path != NULL;
    s->pix = pix;
    s->w = w_;
    s->h = h_;
    if (pix) {
        s->orig = kmalloc(w_ * h_ * 4);
        if (s->orig)
            memcpy(s->orig, pix, w_ * h_ * 4);
    }
    if (path)
        strlcpy(s->path, path, sizeof s->path);
    int wx, wy, ww, wh;
    wm_work_area(&wx, &wy, &ww, &wh);
    wm_set_client_size(w, CLAMP(w_ + 24, 360, ww - 40), CLAMP(h_ + TOOL_H + 24, 120, wh - 90));
    wm_center(w);
    wm_focus(w);
    return w;
}

window_t *snip_launch(const char *arg)
{
    /* the small window you start a snip from */
    window_t *w = open_editor(NULL, 0, 0, "Snipping Tool", NULL);
    if (!w)
        return NULL;
    wm_set_client_size(w, 380, TOOL_H + 60);
    return w;
}

window_t *photos_launch(const char *arg)
{
    if (!arg || !arg[0]) {
        wm_message_icon("Photo Viewer", "Open a picture (a .bmp file) from Explorer to see it here.", ICON_PICTURES);
        return NULL;
    }
    int w, h;
    uint32_t *pix = load_bmp(arg, &w, &h);
    if (!pix) {
        wm_message_icon("Photo Viewer", "Photo Viewer cannot open this picture: it can show BMP pictures with 8, 24 "
                                        "or 32 bits per pixel.", ICON_ERROR);
        return NULL;
    }
    char title[96];
    ksnprintf(title, sizeof title, "%s - Photo Viewer", fs_basename(arg));
    return open_editor(pix, w, h, title, arg);
}
