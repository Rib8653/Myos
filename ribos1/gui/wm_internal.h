/* RibOS - what the parts of the window manager share with each other. */
#pragma once
#include "gui.h"
#include "apps.h"

extern int ptr_x, ptr_y, ptr_buttons;          /* the mouse */
int  wm_work_h(void);                          /* screen height above the taskbar */
void wm_system_command(window_t *w, int cmd);
void wm_zoom_rect(int x0, int y0, int w0, int h0, int x1, int y1, int w1, int h1);
bool wm_is_double(void);                       /* the last press was a double-click */
void wm_drag_window(window_t *w);              /* start moving a window with the mouse */
void wm_draw_caption(int x, int y, int w, int icon, bool active);     /* title bar background */
void wm_window_menu(window_t *w);              /* its system menu */
void wm_paint_window(int x, int y, int w, int h, const char *title, int icon, bool active);
void wm_paint_button(int x, int y, int kind, bool down, bool enabled, bool active);
void wm_close_button_xy(int x, int y, int w, int *bx, int *by);
int  wm_button_w(void);
int  wm_button_h(void);

/* system menu commands */
enum { SC_RESTORE = 0x7F01, SC_MOVE, SC_SIZE, SC_MINIMIZE, SC_MAXIMIZE, SC_CLOSE };
/* commands handled by the shell (shell.c): the Start menu, the desktop, the taskbar */
enum {
    CMD_SHELL_FIRST = 0x7E00,
    CMD_START_RUN = CMD_SHELL_FIRST, CMD_START_SHUTDOWN, CMD_START_HELP, CMD_START_FIND,
    CMD_START_CONTROL, CMD_START_TASKBAR, CMD_START_APP,        /* + app index, up to 64 */
    CMD_START_DOC = CMD_START_APP + 64,                         /* + recent document, up to 16 */
    CMD_TASKBAR_CASCADE = CMD_START_DOC + 16, CMD_TASKBAR_TILE_H, CMD_TASKBAR_TILE_V,
    CMD_TASKBAR_MINALL, CMD_TASKBAR_PROPS, CMD_TASKBAR_TASKMGR,
    CMD_DESK_ARRANGE, CMD_DESK_LINEUP, CMD_DESK_REFRESH, CMD_DESK_NEW_FOLDER, CMD_DESK_NEW_TEXT,
    CMD_DESK_PROPS, CMD_DESK_OPEN, CMD_DESK_EXPLORE, CMD_DESK_DELETE, CMD_DESK_RENAME,
    CMD_DESK_ITEM_PROPS, CMD_DESK_EMPTY_TRASH,
    CMD_START_LOGOFF, CMD_START_DOCS, CMD_START_COMPUTER, CMD_START_NETWORK, CMD_START_TASKMGR,
    CMD_START_PICTURES, CMD_START_MUSIC, CMD_START_USER,
    CMD_START_PROG, CMD_START_PROG_END = CMD_START_PROG + 32,
    CMD_SHELL_LAST
};

/* menu.c: pop-up menus, menu bars and the Start menu */
enum { POP_BELOW, POP_ABOVE, POP_START };
void      menu_popup(window_t *target, const menu_t *m, int x, int y, int style);
void      menu_bar_open(window_t *w, int idx);
void      menu_close(void);
bool      menu_is_open(void);
bool      menu_start_is_open(void);
window_t *menu_bar_window(int *idx);           /* the window whose menu bar is open */
bool      menu_press(void);                    /* true: the press was the menu's */
void      menu_release(void);
void      menu_move(void);
void      menu_key(int key);
void      menu_draw(void);
void      menu_forget(window_t *w);
int       menu_bar_hit(window_t *w, int x, int y);
int       menu_bar_title_x(window_t *w, int i, int *width);
int       menubar_y(window_t *w);

/* startmenu.c: the XP Start menu */
void startxp_size(const menu_t *m, int *w, int *h);
void startxp_item_rect(const menu_t *m, int i, int *x, int *y, int *w, int *h);
int  startxp_hit(const menu_t *m, int px, int py);
void startxp_draw(const menu_t *m, int px, int py, int hover);
bool start_search_key(int key);                /* the Aero Start menu's search box */
void start_search_clear(void);
const char *start_query(void);
const menu_t *shell_start_search(const char *query);   /* shell.c: rebuild the Start menu */

/* logon.c: users and the Welcome screen */
const char *current_user_name(void);
int         current_user_picture(void);
bool logon_active(void);
void logon_draw(void);
void logon_press(void);
void logon_key(int key, int mods);
void logon_tick(void);

/* setup.c: installing from the CD */
bool setup_active(void);
void setup_draw(void);
void setup_press(void);
void setup_release(void);
void setup_key(int key, int mods);
void setup_tick(void);

/* taskbar.c */
void balloon_draw(void);
bool balloon_press(void);
void taskbar_draw(void);
bool taskbar_hit(int x, int y);
void taskbar_press(bool right);
void taskbar_release(void);
void taskbar_tick(void);
void taskbar_hover(uint32_t now);
void taskbar_button_rect(window_t *w, int *x, int *y, int *bw, int *bh);
void tooltip_draw(void);
bool wm_peeking(void);                         /* Show desktop: windows see-through */
bool wm_render_window(window_t *w, uint32_t *buf);
void tooltip_hide(void);
void start_menu_open(void);

/* dialog.c */
bool dlg_is_open(void);
void dlg_draw(void);
void dlg_press(bool dbl);
void dlg_release(void);
void dlg_move(void);
void dlg_key(int key, int mods);
void dlg_forget(window_t *w);

/* desktop.c */
void desktop_draw(void);
void desktop_press(bool right, bool dbl);
void desktop_release(void);
void desktop_move(void);
void desktop_key(int key, int mods);
void desktop_command(int cmd);
void desktop_deselect(void);

/* saver.c */
bool saver_active(void);
void saver_begin(int index);
void saver_frame(void);
void saver_end(void);

/* shell.c (apps): the Start menu's contents and what its commands do */
const menu_t *shell_start_menu(void);
void          shell_command(int cmd);
void          shell_note_document(const char *path);    /* for Documents */
