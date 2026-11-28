/* RibOS - the Welcome screen shown at start-up, with a tip each time. */
#include "apps.h"

static const char *const tips[] = {
    "To open a program, click the Start button, and then point to Programs.",
    "Every window has a button on the taskbar. Click it to switch to that window.",
    "You can right-click almost anything (files, the desktop, the taskbar) to see what you can do with it.",
    "Deleted files go to the Trash. Open the Trash to bring them back.",
    "File names can be long and have spaces in them, like \"Plans for the weekend.txt\".",
    "Press the logo key (Command on a Mac) to open the Start menu from the keyboard.",
    "Hold Alt and press Tab to switch between your windows.",
    "Right-click the desktop and choose Properties to change the wallpaper, the colours or the screen saver.",
    "Double-click the clock on the taskbar to set your time zone.",
    "Drag an icon on the desktop onto the Trash to delete it.",
};
#define NTIPS ((int)ARRAY_SIZE(tips))

enum { B_TOUR, B_NEW, B_NEXT, B_CLOSE };
static const char *const labels[] = { "RibOS Tour", "What's New", "Next Tip", "Close" };

typedef struct { int tip, pressed; bool show; } welcome_t;

static void wrap_text(int x, int y, int w, const char *s, uint32_t c)
{
    int len = strlen(s), pos = 0;
    while (pos < len) {
        int end = pos, space = -1;
        while (end < len && gfx_text_width_n(s + pos, end - pos + 1) <= w) {
            if (s[end] == ' ')
                space = end;
            end++;
        }
        if (end < len && space > pos)
            end = space;
        gfx_text_n(x, y, s + pos, end - pos, c, COL_NONE);
        y += 17;
        pos = end + (s[end] == ' ' ? 1 : 0);
    }
}

static void paint(window_t *w)
{
    welcome_t *s = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    gfx_text_big(14, 6, "Welcome to ", true, 2, COL_BLACK);
    int x = 14 + gfx_text_big_width("Welcome to ", true, 2);
    gfx_text_big(x, 6, "RibOS", true, 2, COL_NAVY);
    gfx_text_big(x + gfx_text_big_width("RibOS ", true, 2), 6, "95", false, 2, theme.shadow);
    int bx = 14, by = 52, bw = w->cw - 14 - 120, bh = 160;
    gfx_fill(bx, by, bw, bh, 0xFFFFE8);
    ui_bevel(bx, by, bw, bh, false);
    icon_draw(ICON_INFO, bx + 14, by + 14);
    gfx_text_bold(bx + 60, by + 20, "Did you know...", COL_BLACK);
    wrap_text(bx + 60, by + 48, bw - 76, tips[s->tip], COL_BLACK);
    for (int i = 0; i < 4; i++)
        ui_button(w->cw - 106, 52 + i * 32 + (i == 3 ? 32 : 0), 92, 24, labels[i], s->pressed == i, i == 3);
    ui_checkbox(14, w->ch - 26, "Show this Welcome Screen next time you start RibOS", s->show);
}

static int button_at(window_t *w, int x, int y)
{
    for (int i = 0; i < 4; i++)
        if (ui_hit(x, y, w->cw - 106, 52 + i * 32 + (i == 3 ? 32 : 0), 92, 24))
            return i;
    return -1;
}

static void close_it(window_t *w)
{
    welcome_t *s = w->data;
    if (s->show != show_welcome) {
        show_welcome = s->show;
        settings_save();
    }
    wm_close(w);
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    welcome_t *s = w->data;
    (void)buttons;
    if (ev == EV_DOWN || ev == EV_DBLCLICK) {
        s->pressed = button_at(w, x, y);
        if (ui_hit(x, y, 14, w->ch - 26, 360, 20))
            s->show = !s->show;
    } else if (ev == EV_UP) {
        int was = s->pressed;
        s->pressed = -1;
        if (was >= 0 && was == button_at(w, x, y)) {
            switch (was) {
            case B_TOUR:  app_run("HELP.EXE", NULL); break;
            case B_NEW:   app_run("HELP.EXE", "Welcome to RibOS " RIBOS_VERSION); break;
            case B_NEXT:  s->tip = (s->tip + 1) % NTIPS; break;
            case B_CLOSE: close_it(w); return;
            }
        }
    }
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    (void)mods;
    if (k == KEY_ESC || k == KEY_ENTER)
        close_it(w);
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *welcome_launch(const char *arg)
{
    (void)arg;
    window_t *w = wm_create("Welcome", ICON_LOGO);
    if (!w)
        return NULL;
    welcome_t *s = kzalloc(sizeof *s);
    w->data = s;
    s->tip = (int)(rand32() % NTIPS);
    s->pressed = -1;
    s->show = show_welcome;
    w->bg = COL_FACE;
    w->resizable = false;
    w->no_maximize = true;
    w->no_minimize = true;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 500, 260);
    wm_center(w);
    return w;
}
