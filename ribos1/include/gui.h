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
#define COL_FACE       0xFE000000u     /* a window background: the scheme's 3D face colour */
/* the extra greys and blues of the 256-colour era */
#define COL_SILVER     0xC0C0C0
#define COL_GRAY       0x808080
#define COL_NAVY       0x000080
#define COL_TEAL       0x008080
#define COL_MAROON     0x800000
#define COL_OLIVE      0x808000
#define COL_PURPLE     0x800080
extern const uint32_t ega_palette[16];

#define FONT_W 8             /* the fixed-width VGA font */
#define FONT_H 16            /* both fonts: one line of text */
typedef struct { int8_t xoff; uint8_t adv; uint16_t rows[16]; } ui_glyph_t;
extern const ui_glyph_t font_ui[2][95];     /* regular, bold: ' ' to '~' */
/* larger fonts (font_big.c): rows of up to 32 pixels, "height" per line */
typedef struct { int8_t xoff; uint8_t adv; uint32_t rows[32]; } big_glyph_t;
typedef struct { int height; const big_glyph_t *glyphs; } big_font_t;
extern const big_font_t font_title, font_large, font_large_bold, font_huge;

/* ---- gfx.c: drawing into the back buffer ------------------------------ */
extern int scr_w, scr_h;
bool        gfx_init(void);
bool        gfx_set_mode(int w, int h);             /* a new screen size; the caller redraws */
bool        wm_set_screen(int w, int h);            /* the same, and windows and wallpaper follow */
void        wallpaper_refresh(void);
extern const int gfx_modes[][2], gfx_mode_count;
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
/* the interface font is proportional; gfx_mono* use the fixed-width font */
int      gfx_text(int x, int y, const char *s, uint32_t fg, uint32_t bg);
int      gfx_text_n(int x, int y, const char *s, int n, uint32_t fg, uint32_t bg);
int      gfx_text_width(const char *s);
int      gfx_text_width_n(const char *s, int n);
int      gfx_bold_width(const char *s);
int      gfx_text_fit(const char *s, int w);                 /* characters that fit */
void     gfx_text_center(int x, int y, int w, const char *s, uint32_t fg, uint32_t bg);
int      gfx_text_ellipsis(int x, int y, int w, const char *s, bool bold, uint32_t fg);
void     gfx_text_bold(int x, int y, const char *s, uint32_t fg);
void     gfx_text_up(int x, int y, const char *s, bool bold, int scale, uint32_t fg);
int      gfx_text_big(int x, int y, const char *s, bool bold, int scale, uint32_t fg);
int      gfx_text_big_width(const char *s, bool bold, int scale);
int      gfx_text_font(const big_font_t *f, int x, int y, const char *s, uint32_t fg);
int      gfx_font_width(const big_font_t *f, const char *s);
void     gfx_gradient(int x, int y, int w, int h, uint32_t top, uint32_t bottom);    /* top to bottom */
void     gfx_grayscale(int x, int y, int w, int h);
void     gfx_char(int x, int y, unsigned char ch, uint32_t fg, uint32_t bg);    /* fixed-width */
int      gfx_mono(int x, int y, const char *s, uint32_t fg, uint32_t bg);
int      gfx_mono_n(int x, int y, const char *s, int n, uint32_t fg, uint32_t bg);
void     gfx_blit(int x, int y, int w, int h, const uint32_t *src, int stride);
/* draw into a w x h bitmap instead of the screen until gfx_offscreen_end() */
void     gfx_offscreen_begin(uint32_t *buf, int w, int h);
void     gfx_offscreen_end(void);
/* the Aero look: frosted glass (what is behind, blurred and tinted alpha/256),
 * transparency, shadows and glowing text */
void     gfx_glass(int x, int y, int w, int h, uint32_t tint, int alpha);
void     gfx_glass_round(int x, int y, int w, int h, uint32_t tint, int alpha, int r_top, int r_bottom);
void     gfx_fill_alpha(int x, int y, int w, int h, uint32_t c, int alpha);
void     gfx_round_alpha(int x, int y, int w, int h, int r, uint32_t c, int alpha);
void     gfx_round_outline_alpha(int x, int y, int w, int h, int r, uint32_t c, int alpha);
void     gfx_gradient_alpha(int x, int y, int w, int h, uint32_t top, uint32_t bottom, int a_top, int a_bottom);
void     gfx_shadow(int x, int y, int w, int h, int size, int strength);
void     gfx_text_glow(int x, int y, const char *s, bool bold, uint32_t fg, uint32_t glow, int strength);
void     gfx_blit_scaled(int x, int y, int w, int h, const uint32_t *src, int sw, int sh);
void     gfx_copy_screen(uint32_t *out);     /* scr_w x scr_h pixels */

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

/* ---- theme.c: colour schemes, patterns, wallpapers, settings --------------- */
typedef struct theme {
    const char *name;
    bool xp;                                /* the XP look; otherwise "classic" */
    uint32_t desktop, desktop_pattern;
    uint32_t title_active, title_active2, title_active_text;        /* two ends of a shaded bar */
    uint32_t title_inactive, title_inactive2, title_inactive_text;
    uint32_t face, hilight, light, shadow, dark, button_text;       /* 3D objects */
    uint32_t window, window_text;                                   /* edit fields, lists */
    uint32_t menu, menu_text, highlight, highlight_text;
    uint32_t tooltip;
    /* the XP look */
    uint32_t cap_top, cap_mid, cap_bottom;  /* active title bar, top to bottom */
    uint32_t cap_in_top, cap_in_bottom;     /* inactive */
    uint32_t frame, frame_in;               /* window borders */
    uint32_t cap_text_shadow;
    uint32_t bar_top, bar_bottom, bar_light;/* taskbar */
    uint32_t tray_top, tray_bottom;
    uint32_t start_top, start_bottom;       /* the Start button */
    uint32_t task_btn, task_btn_down;       /* taskbar buttons */
    uint32_t border;                        /* round buttons, check boxes */
    uint32_t field_border;                  /* edit fields, lists */
    uint32_t pane_top, pane_bottom;         /* Explorer's task pane */
    uint32_t link;                          /* links in the task pane */
    /* the Aero look */
    bool aero;
    uint32_t glass, glass_in;               /* frame tint: active, inactive */
    int glass_alpha, glass_alpha_in;        /* how much of the tint, /256 */
    uint32_t bar_glass;                     /* the taskbar's tint */
    /* the RibOS 10 look: flat (aero is also set, for Snap, Peek and search) */
    bool ten;
    uint32_t accent;                        /* Start, selections, taskbar underlines */
    uint32_t bar, bar_text, bar_hover;      /* the taskbar and Start menu */
} theme_t;
int wm_title_h(void);                       /* depend on the look */
int wm_taskbar_h(void);
int wm_frame(void);
int wm_thin_frame(void);
extern theme_t theme;
extern const int theme_count;
void        theme_apply(int index);
int         theme_index(void);
const char *theme_name(int index);
bool        theme_is_xp(int index);
bool        theme_is_aero(int index);
bool        theme_is_ten(int index);
void        theme_make(int index, theme_t *out);       /* for previews */
uint32_t    color_mix(uint32_t a, uint32_t b, int t);   /* t/256 of the way from a to b */

typedef struct { const char *name; uint8_t rows[8]; } pattern_t;
extern const pattern_t patterns[];
extern const int pattern_count;
void pattern_apply(int index);
int  pattern_index(void);
extern const char *const wallpaper_names[];
extern const int wallpaper_count;
void wallpaper_apply(int index);
int  wallpaper_index(void);
void paint_clouds(uint32_t *buf, int w, int h, int stride);
void paint_seven(uint32_t *buf, int w, int h);     /* the RibOS 7 wallpaper */
void paint_seven_ex(uint32_t *buf, int w, int h, bool logo);
void paint_ten(uint32_t *buf, int w, int h);           /* the RibOS 10 wallpaper */
void desktop_fill(int x, int y, int w, int h);      /* wallpaper, or colour + pattern */
void desktop_preview(int x, int y, int w, int h, int wallpaper, int pattern);

extern uint32_t dblclick_ms;                         /* mouse settings */
extern bool mouse_swap_buttons;
extern int saver_index, saver_minutes;               /* screen saver */
extern int tz_minutes;                               /* time zone, minutes east of UTC */
extern bool taskbar_clock;
extern char taskbar_pins[256];          /* "IEXPLORE.EXE,EXPLORER.EXE,..." */
extern bool show_welcome;                            /* the Welcome screen at start-up */
void local_time(rtc_time_t *t);                      /* the clock in the chosen time zone */
void settings_load(void);                            /* from RIBOS.INI */
void settings_save(void);

/* ---- icons.c ------------------------------------------------------------- */
enum {
    ICON_NONE, ICON_EXPLORER, ICON_NOTEPAD, ICON_PAINT, ICON_CALC, ICON_CLOCK,
    ICON_TERMINAL, ICON_REVERSI, ICON_NETWORK, ICON_SYSTEM, ICON_FILE,
    ICON_PICTURE, ICON_PROGMAN, ICON_FILEMAN, ICON_CONTROL, ICON_MINES,
    ICON_PATIENCE, ICON_GROUP, ICON_COLOR, ICON_DESKTOP, ICON_MOUSE,
    ICON_DATETIME, ICON_README, ICON_COMPUTER, ICON_TRASH, ICON_TRASH_FULL,
    ICON_FOLDER, ICON_FOLDER_OPEN, ICON_PROGRAMS, ICON_DOCUMENTS, ICON_DRIVE,
    ICON_CDROM, ICON_HELP, ICON_FIND, ICON_RUN, ICON_SHUTDOWN, ICON_SETTINGS,
    ICON_NETHOOD, ICON_TASKBAR, ICON_APP, ICON_INFO, ICON_QUESTION,
    ICON_WARNING, ICON_ERROR, ICON_LOGO, ICON_KEY, ICON_POWER, ICON_USERS, ICON_SETUP,
    ICON_EXE, ICON_IE, ICON_STICKY, ICON_SNIP, ICON_GADGETS, ICON_WORDPAD, ICON_DLL, ICON_PICTURES, ICON_MUSIC,
    ICON_GAMES, ICON_COUNT
};
void icon_draw(int id, int x, int y);           /* 32x32 */
void icon_draw_small(int id, int x, int y);     /* 16x16 */
void icon_draw_ex(int id, int x, int y, bool selected);       /* selected: tinted */
void icon_draw_small_ex(int id, int x, int y, bool selected);
void icon_shortcut_arrow(int x, int y);         /* over a 32x32 icon at (x, y) */
void logo_draw(int x, int y, int size);

/* ---- ui.c: widgets in the 3D style --------------------------------------- */
#define SCROLLBAR_W 16
bool ui_hit(int px, int py, int x, int y, int w, int h);
void ui_bevel(int x, int y, int w, int h, bool raised);         /* buttons; sunken fields */
void ui_bevel_thin(int x, int y, int w, int h, bool raised);    /* status bar panes */
void ui_window_frame(int x, int y, int w, int h);
void ui_etched_hline(int x, int y, int w);
void ui_round_outline(int x, int y, int w, int h, uint32_t c);
void ui_focus_rect(int x, int y, int w, int h);                 /* dotted */
void ui_button(int x, int y, int w, int h, const char *label, bool pressed, bool is_default);
void ui_button_disabled(int x, int y, int w, int h, const char *label);
void ui_tool_button(int x, int y, int w, int h, int icon, bool pressed, bool down);
void ui_arrow(int cx, int cy, int dir, uint32_t c);             /* 0 up 1 down 2 left 3 right */
void ui_scrollbar(int x, int y, int h, int total, int visible, int pos);
void ui_hscrollbar(int x, int y, int w, int total, int visible, int pos);
/* the new scroll position after a click at (px,py), or -1 if it missed */
int  ui_scrollbar_click(int px, int py, int x, int y, int h, int total, int visible, int pos);
int  ui_hscrollbar_click(int px, int py, int x, int y, int w, int total, int visible, int pos);
void ui_checkbox(int x, int y, const char *label, bool checked);
void ui_radio(int x, int y, const char *label, bool checked);
void ui_groupbox(int x, int y, int w, int h, const char *label);
void ui_sunken(int x, int y, int w, int h, uint32_t fill);   /* edit fields, list boxes */
void ui_list(int x, int y, int w, int h, const char *const *items, int count, int sel, int top);
int  ui_list_hit(int px, int py, int x, int y, int w, int h, int count, int top);
void ui_edit(int x, int y, int w, const char *text, int caret);     /* 22 pixels tall */
void ui_tabs(int x, int y, int w, int h, const char *const *labels, int n, int sel);
int  ui_tab_hit(int px, int py, int x, int y, const char *const *labels, int n);
void ui_slider(int x, int y, int w, int min, int max, int value);   /* 28 pixels tall */
int  ui_slider_value(int px, int x, int w, int min, int max);
/* an icon caption centred on cx, wrapped onto two lines if it is too wide */
void ui_icon_label(int cx, int y, int max_w, const char *label, bool selected, uint32_t fg, uint32_t bg);

/* ---- the window manager (wm.c, menu.c, taskbar.c, dialog.c, desktop.c) ---- */
#define TITLE_H    wm_title_h()
#define MENU_H     19
#define FRAME      wm_frame()        /* resizable border */
#define THIN_FRAME wm_thin_frame()
#define TASKBAR_H  wm_taskbar_h()

enum { EV_DOWN, EV_UP, EV_MOVE, EV_DBLCLICK };

/* a menu item; label "-" is a separator, a tab separates the shortcut */
enum { MI_CHECKED = 1, MI_DISABLED = 2, MI_RADIO = 4, MI_DEFAULT = 8,
       /* where items go in the XP Start menu */
       MI_PINNED = 0x100, MI_RIGHT = 0x200, MI_FOOTER = 0x400, MI_ALLPROG = 0x800,
       /* the RibOS 10 Start menu: a tile, and the heading of a group of tiles */
       MI_TILE = 0x1000, MI_GROUP = 0x2000 };
typedef struct menu_item {
    const char *label;
    int cmd;
    const struct menu *sub;     /* a submenu opens to the side */
    int icon;                   /* small icon, ICON_NONE for none */
    int flags;
} menu_item_t;
typedef struct menu { const char *title; const menu_item_t *items; int count; } menu_t;
#define MENU(title, items) { title, items, (int)ARRAY_SIZE(items) }
struct window;
void      menu_popup(struct window *target, const menu_t *m, int x, int y, int style);
void      menu_close(void);
bool      menu_is_open(void);
struct window *menu_bar_window(int *idx);       /* the window whose menu bar is open */
enum { POP_BELOW, POP_ABOVE, POP_START };

struct app;
typedef struct window window_t;
struct window {
    char  title[64];
    int   icon;
    int   x, y, w, h;           /* frame, screen coordinates */
    int   cx, cy, cw, ch;       /* client area, screen coordinates */
    int   rx, ry, rw, rh;       /* size to go back to after "Maximize" */
    bool  minimized, maximized;
    bool  resizable;            /* default true */
    bool  no_maximize, no_minimize;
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
    int  (*on_menu_flags)(window_t *w, int cmd);         /* MI_CHECKED, MI_DISABLED */
    void (*on_tick)(window_t *w);                        /* 10 times a second */
    bool (*on_close)(window_t *w);                       /* false keeps it open */
    void (*on_destroy)(window_t *w);
    bool  dead;                 /* closed, freed at the end of the event loop */
    bool  want_moves;           /* on_mouse gets EV_MOVE with no button down too */
    bool  frameless;            /* no frame or title bar: the program draws it all */
    bool  on_desktop;           /* stays under the other windows (gadgets) */
    bool  no_taskbar;           /* no taskbar button */
};

void      wm_init(void);
window_t *wm_create(const char *title, int icon);
int       wm_work_h(void);                      /* screen height above the taskbar */
const char *current_user_name(void);
int       current_user_picture(void);
bool      wm_is_window(window_t *w);
void      wm_set_client_size(window_t *w, int cw, int ch);
void      wm_move(window_t *w, int x, int y);
void      wm_center(window_t *w);
void      wm_close(window_t *w);
void      wm_destroy(window_t *w);
void      wm_focus(window_t *w);                        /* raise and activate */
void      wm_switch_to(window_t *w);                    /* restore if minimized, then focus */
window_t *wm_focused(void);
void      wm_minimize(window_t *w);
void      wm_restore(window_t *w);
void      wm_maximize(window_t *w);
void      wm_toggle_zoom(window_t *w);
void      wm_set_title(window_t *w, const char *title);
void      wm_invalidate(void);
int       wm_count(void);
window_t *wm_get(int i);                                /* bottom to top */
void      wm_work_area(int *x, int *y, int *w, int *h); /* the screen above the taskbar */
void      wm_cascade(void);
void      wm_tile(bool side_by_side);
void      wm_minimize_all(void);
/* a pop-up (context) menu at screen position (x, y); commands go to w */
void      wm_popup_menu(window_t *w, const menu_t *m, int x, int y);
void      wm_message(const char *title, const char *text);
void      wm_message_icon(const char *title, const char *text, int icon);
void      wm_msgbox(const char *title, const char *text, int icon, int n, const char *const *labels,
                    const int *ids, void (*cb)(void *ctx, int id), void *ctx);
void      wm_confirm(const char *title, const char *text, void (*cb)(void *ctx, bool ok), void *ctx);
void      wm_prompt(const char *title, const char *label, const char *initial,
                    void (*cb)(void *ctx, bool ok, const char *text), void *ctx);
void      wm_prompt_secret(const char *title, const char *label,
                           void (*cb)(void *ctx, bool ok, const char *text), void *ctx);
/* the Open / Save As box; folder is where it starts */
void      wm_file_dialog(bool save, const char *title, const char *folder, const char *name,
                         void (*cb)(void *ctx, bool ok, const char *path), void *ctx);
void      wm_run_dialog(void);
void      wm_shutdown_dialog(void);
bool      wm_dialog_open(void);
void      wm_desktop_refresh(void);                     /* the desktop folder changed */
void      wm_start_saver(int index);                    /* show a screen saver now */
extern const char *const saver_names[];
extern const int saver_count;
extern uint32_t idle_ms;                                /* for Task Manager */
/* a balloon from the notification area; clicking it calls on_click */
void      wm_balloon(const char *title, const char *text, void (*on_click)(void));
void      wm_log_off(void);
void      wm_pointer(int *x, int *y);
void      wm_drag_window(window_t *w);              /* start moving a window with the mouse */
void      wm_frame_extents(bool resizable, int *l, int *t, int *r, int *b);
void      clipboard_set(const char *s, int n);          /* text */
const char *clipboard_get(int *n);
void      wm_turn_off_dialog(void);                     /* the XP look's Turn Off Computer */
void      wm_log_off_dialog(void);

/* ---- logon.c: user accounts and the Welcome screen ---------------------------- */
typedef struct { char name[32]; uint32_t hash; int picture; } user_t;
uint32_t password_hash(const char *password);           /* 0 for no password */
void     users_load(void);
void     users_save(void);
bool     users_installed(void);                         /* accounts were set up (by Setup) */
int      users_count(void);
user_t  *users_get(int i);
int      users_current(void);
bool     users_add(const char *name, const char *password, int picture);
bool     users_remove(int i);
void     logon_start(void);                             /* show the Welcome screen */
void     setup_start(void);                             /* Setup, when started from the CD */
void     logon_auto(void);                              /* log on as the only user */
void     logon_as(int user);                            /* straight to the desktop as this user */
bool     oobe_pending(void);                            /* Setup asked for the first-run questions */
void     oobe_start(void);
void     user_picture(int x, int y, int size, int which);
#define  USER_PICTURES 6

void      wm_run(void) __attribute__((noreturn));
void      wm_end_session(bool restart) __attribute__((noreturn));
