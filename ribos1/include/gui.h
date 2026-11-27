/* RibOS - graphics, window manager and UI helpers. */
#pragma once
#include "kernel.h"
#include "drivers.h"

/* the classic 16-colour EGA palette */
#define COL_BLACK      0x000000
#define COL_BLUE       0x0000AA
#define COL_GREEN      0x00AA00
#define COL_CYAN       0x00AAAA
#define COL_RED        0xAA0000
#define COL_MAGENTA    0xAA00AA
#define COL_BROWN      0xAA5500
#define COL_LIGHTGRAY  0xAAAAAA
#define COL_DARKGRAY   0x555555
#define COL_LIGHTBLUE  0x5555FF
#define COL_LIGHTGREEN 0x55FF55
#define COL_LIGHTCYAN  0x55FFFF
#define COL_LIGHTRED   0xFF5555
#define COL_PINK       0xFF55FF
#define COL_YELLOW     0xFFFF55
#define COL_WHITE      0xFFFFFF
#define COL_NONE       0xFF000000u     /* transparent text background */
/* the extra greys and blues of the 256-colour era */
#define COL_SILVER     0xC0C0C0
#define COL_GRAY       0x808080
#define COL_NAVY       0x000080
#define COL_TEAL       0x008080
#define COL_MAROON     0x800000
#define COL_OLIVE      0x808000
#define COL_PURPLE     0x800080
extern const uint32_t ega_palette[16];

#define FONT_W 8
#define FONT_H 16

/* ---- gfx.c: drawing into the back buffer ------------------------------ */
extern int scr_w, scr_h;
bool        gfx_init(void);
bool        gfx_ready(void);
const char *gfx_driver_name(void);
void        gfx_present(void);
void        gfx_present_rect(int x, int y, int w, int h);

/* All drawing is relative to the current view origin and clipped to it. */
void gfx_set_view(int x, int y, int w, int h);
void gfx_reset_view(void);

void     gfx_pixel(int x, int y, uint32_t c);
uint32_t gfx_get_pixel(int x, int y);
void     gfx_fill(int x, int y, int w, int h, uint32_t c);
void     gfx_rect(int x, int y, int w, int h, uint32_t c);
void     gfx_hline(int x, int y, int w, uint32_t c);
void     gfx_vline(int x, int y, int h, uint32_t c);
void     gfx_line(int x0, int y0, int x1, int y1, uint32_t c);
void     gfx_thick_line(int x0, int y0, int x1, int y1, int t, uint32_t c);
void     gfx_circle(int cx, int cy, int r, uint32_t c);
void     gfx_fill_circle(int cx, int cy, int r, uint32_t c);
void     gfx_dither(int x, int y, int w, int h, uint32_t a, uint32_t b);
void     gfx_invert(int x, int y, int w, int h);
void     gfx_round_rect(int x, int y, int w, int h, uint32_t border, uint32_t fill);
void     gfx_char(int x, int y, unsigned char ch, uint32_t fg, uint32_t bg);
int      gfx_text(int x, int y, const char *s, uint32_t fg, uint32_t bg);
int      gfx_text_n(int x, int y, const char *s, int n, uint32_t fg, uint32_t bg);
int      gfx_text_width(const char *s);
void     gfx_text_center(int x, int y, int w, const char *s, uint32_t fg, uint32_t bg);
void     gfx_text_bold(int x, int y, const char *s, uint32_t fg);
void     gfx_blit(int x, int y, int w, int h, const uint32_t *src, int stride);

/* mouse pointer, drawn straight onto the screen above the back buffer */
void gfx_cursor_move(int x, int y);
void gfx_cursor_show(void);
void gfx_cursor_set_busy(bool busy);
enum { CURSOR_ARROW, CURSOR_SIZE_H, CURSOR_SIZE_V, CURSOR_SIZE_D1, CURSOR_SIZE_D2 };
void gfx_cursor_shape(int shape);
/* an inverted rectangle outline shown while dragging or sizing a window */
void gfx_outline_show(int x, int y, int w, int h, int thickness);
void gfx_outline_hide(void);

void gfx_panic_screen(const char *msg);

/* splash.c: boot screen with a driver log */
void splash_show(void);
void boot_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void splash_done(void);

/* ---- theme.c: colour schemes and desktop patterns ------------------------- */
typedef struct theme {
    const char *name;
    uint32_t desktop, desktop_pattern;      /* pattern colour */
    uint32_t title_active, title_active_text;
    uint32_t title_inactive, title_inactive_text;
    uint32_t border_active, border_inactive;
    uint32_t face, light, shadow;           /* 3D objects: buttons, scroll bars */
    uint32_t menu, menu_text, highlight, highlight_text;
    uint32_t workspace;                     /* behind Program Manager's groups */
} theme_t;
extern theme_t theme;
extern const theme_t themes[];
extern const int theme_count;
void theme_apply(int index);
int  theme_index(void);

typedef struct { const char *name; uint8_t rows[8]; } pattern_t;
extern const pattern_t patterns[];
extern const int pattern_count;
void pattern_apply(int index);
int  pattern_index(void);
void desktop_fill(int x, int y, int w, int h);      /* desktop colour + pattern */

extern uint32_t dblclick_ms;                         /* mouse settings */
extern bool mouse_swap_buttons;
void settings_load(void);                            /* from RIBOS.INI */
void settings_save(void);

/* ---- icons.c ------------------------------------------------------------- */
enum {
    ICON_EXECUTIVE, ICON_NOTEPAD, ICON_PAINT, ICON_CALC, ICON_CLOCK,
    ICON_TERMINAL, ICON_REVERSI, ICON_NETWORK, ICON_SYSTEM, ICON_FILE,
    ICON_PICTURE, ICON_PROGMAN, ICON_FILEMAN, ICON_CONTROL, ICON_MINES,
    ICON_PATIENCE, ICON_GROUP, ICON_COLOR, ICON_DESKTOP, ICON_MOUSE,
    ICON_DATETIME, ICON_README, ICON_COUNT
};
void icon_draw(int id, int x, int y);       /* 32x32 */

/* ---- ui.c: widgets in the 3D style --------------------------------------- */
#define SCROLLBAR_W 17
void ui_bevel(int x, int y, int w, int h, bool raised);
void ui_button(int x, int y, int w, int h, const char *label, bool pressed, bool is_default);
bool ui_hit(int px, int py, int x, int y, int w, int h);
void ui_scrollbar(int x, int y, int h, int total, int visible, int pos);
/* returns the new scroll position after a click at (px,py), or -1 if missed */
int  ui_scrollbar_click(int px, int py, int x, int y, int h, int total, int visible, int pos);
void ui_checkbox(int x, int y, const char *label, bool checked);
void ui_radio(int x, int y, const char *label, bool checked);
void ui_groupbox(int x, int y, int w, int h, const char *label);
void ui_sunken(int x, int y, int w, int h, uint32_t fill);   /* text fields, list boxes */
void ui_list(int x, int y, int w, int h, const char *const *items, int count, int sel, int top);
int  ui_list_hit(int px, int py, int x, int y, int w, int h, int count, int top);
/* an icon caption centred on cx, wrapped onto two lines if it is too wide */
void ui_icon_label(int cx, int y, int max_w, const char *label, bool selected, uint32_t fg, uint32_t bg);

/* ---- wm.c: overlapping windows ------------------------------------------- */
#define TITLE_H    20
#define MENU_H     20
#define FRAME      4            /* resizable border */
#define THIN_FRAME 2
#define ICON_CELL_W 80
#define ICON_CELL_H 74

enum { EV_DOWN, EV_UP, EV_MOVE, EV_DBLCLICK };

typedef struct menu_item { const char *label; int cmd; } menu_item_t;   /* "-" = separator */
typedef struct menu { const char *title; const menu_item_t *items; int count; } menu_t;
#define MENU(title, items) { title, items, (int)ARRAY_SIZE(items) }

struct app;
typedef struct window window_t;
struct window {
    char  title[48];
    int   icon;
    int   x, y, w, h;           /* frame, screen coordinates */
    int   cx, cy, cw, ch;       /* client area, screen coordinates */
    int   rx, ry, rw, rh;       /* size to go back to after "Maximize" */
    bool  minimized, maximized;
    bool  resizable;            /* default true */
    bool  no_maximize;
    int   min_w, min_h;         /* smallest client size */
    const menu_t *menus;
    int   nmenus;
    const struct app *app;
    void *data;
    uint32_t bg;                /* client background */

    void (*on_paint)(window_t *w);                       /* origin = client area */
    void (*on_key)(window_t *w, int key, int mods);
    void (*on_mouse)(window_t *w, int ev, int x, int y, int buttons);
    void (*on_command)(window_t *w, int cmd);
    void (*on_tick)(window_t *w);                        /* 10 times a second */
    bool (*on_close)(window_t *w);                       /* false keeps it open */
    void (*on_destroy)(window_t *w);
    void (*on_icon_paint)(window_t *w, int x, int y);    /* custom 32x32 icon */
    int   icon_slot;            /* where its icon sits on the desktop */
    bool  dead;                 /* closed, freed at the end of the event loop */
};

void      wm_init(void);
window_t *wm_create(const char *title, int icon);
void      wm_set_client_size(window_t *w, int cw, int ch);
void      wm_move(window_t *w, int x, int y);
void      wm_close(window_t *w);
void      wm_destroy(window_t *w);
void      wm_focus(window_t *w);                        /* raise and activate */
window_t *wm_focused(void);
void      wm_minimize(window_t *w);
void      wm_restore(window_t *w);
void      wm_maximize(window_t *w);
void      wm_toggle_zoom(window_t *w);
void      wm_set_title(window_t *w, const char *title);
void      wm_invalidate(void);
int       wm_count(void);
window_t *wm_get(int i);
void      wm_cascade(void);
void      wm_tile(void);
void      wm_arrange_icons(void);
void      wm_task_list(void);
void      wm_message(const char *title, const char *text);
void      wm_confirm(const char *title, const char *text, void (*cb)(void *ctx, bool ok), void *ctx);
void      wm_prompt(const char *title, const char *label, const char *initial,
                    void (*cb)(void *ctx, bool ok, const char *text), void *ctx);
bool      wm_dialog_open(void);
void      wm_run(void) __attribute__((noreturn));
void      wm_end_session(bool restart) __attribute__((noreturn));
