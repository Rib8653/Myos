/* RibOS - Task Manager: the open windows, the running programs (with how
 * much processor time and memory they use) and a graph of the load. Opens
 * with Ctrl+Alt+Del or Ctrl+Shift+Esc. */
#include "apps.h"
#include "proc.h"

#define HISTORY 60
static const char *const tab_names[] = { "Applications", "Processes", "Performance" };

typedef struct {
    int tab, sel, pressed;
    uint32_t last_ms, last_idle, last_cpu[32];
    int last_pid[32], nlast;
    int cpu_now;                    /* percent */
    int pcpu[32];                   /* per process, percent */
    uint8_t hist[HISTORY];
    int nhist;
} tm_t;

static int list_count(tm_t *t)
{
    return t->tab == 0 ? wm_count() : t->tab == 1 ? proc_count() + 2 : 0;
}

static window_t *app_window(int i)
{
    int n = wm_count();
    return wm_get(n - 1 - i);               /* top of the pile first */
}

static void sample(tm_t *t)
{
    uint32_t now = timer_ms(), span = now - t->last_ms;
    if (span < 1000 && t->nhist)
        return;
    uint32_t idle = idle_ms - t->last_idle;
    t->cpu_now = span ? CLAMP(100 - (int)(idle * 100 / span), 0, 100) : 0;
    for (int i = 0; i < proc_count() && i < 32; i++) {
        proc_info_t info;
        proc_info(proc_get(i), &info);
        uint32_t before = info.cpu_ms;
        for (int k = 0; k < t->nlast; k++)
            if (t->last_pid[k] == info.pid)
                before = t->last_cpu[k];
        t->pcpu[i] = span ? CLAMP((int)((info.cpu_ms - before) * 100 / span), 0, 100) : 0;
    }
    t->nlast = 0;
    for (int i = 0; i < proc_count() && i < 32; i++) {
        proc_info_t info;
        proc_info(proc_get(i), &info);
        t->last_pid[t->nlast] = info.pid;
        t->last_cpu[t->nlast++] = info.cpu_ms;
    }
    if (t->nhist == HISTORY)
        memmove(t->hist, t->hist + 1, HISTORY - 1), t->nhist--;
    t->hist[t->nhist++] = t->cpu_now;
    t->last_ms = now;
    t->last_idle = idle_ms;
}

static void button_rect(window_t *w, int i, int *x, int *y)
{
    *x = w->cw - 12 - (i + 1) * 88 + 8;
    *y = w->ch - 24 - 34;
}

static const char *button_label(tm_t *t, int i)
{
    if (t->tab == 0)
        return i == 0 ? "New Task..." : i == 1 ? "Switch To" : "End Task";
    if (t->tab == 1)
        return i == 0 ? "End Process" : NULL;
    return NULL;
}

static void paint(window_t *w)
{
    tm_t *t = w->data;
    sample(t);
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    ui_tabs(6, 6, w->cw - 12, w->ch - 30, tab_names, 3, t->tab);
    int lx = 16, ly = 36, lw = w->cw - 32, lh = w->ch - 24 - 36 - 46;
    char buf[96];
    if (t->tab == 0 || t->tab == 1) {
        ui_sunken(lx, ly, lw, lh, theme.window);
        gfx_fill(lx + 2, ly + 2, lw - 4, 18, theme.face);
        if (t->tab == 0) {
            ui_bevel_thin(lx + 2, ly + 2, lw - 104, 18, true);
            ui_bevel_thin(lx + lw - 102, ly + 2, 100, 18, true);
            gfx_text(lx + 7, ly + 3, "Task", theme.button_text, COL_NONE);
            gfx_text(lx + lw - 97, ly + 3, "Status", theme.button_text, COL_NONE);
        } else {
            static const int cx[] = { 0, 150, 200, 250, 330 };
            static const char *const heads[] = { "Image Name", "PID", "CPU", "Mem Usage", "Threads" };
            for (int c = 0; c < 5; c++) {
                int x0 = lx + 2 + cx[c], x1 = c < 4 ? lx + 2 + cx[c + 1] : lx + lw - 2;
                ui_bevel_thin(x0, ly + 2, x1 - x0, 18, true);
                gfx_text(x0 + 5, ly + 3, heads[c], theme.button_text, COL_NONE);
            }
        }
        int n = list_count(t);
        for (int i = 0; i < n && 22 + i * 18 < lh - 18; i++) {
            int y = ly + 22 + i * 18;
            bool on = i == t->sel;
            if (on)
                gfx_fill(lx + 2, y, lw - 4, 18, theme.highlight);
            uint32_t fg = on ? theme.highlight_text : theme.window_text;
            if (t->tab == 0) {
                window_t *win = app_window(i);
                icon_draw_small(win->icon, lx + 6, y + 1);
                gfx_set_view(w->cx + lx + 26, w->cy + y, lw - 136, 18);
                gfx_text_ellipsis(0, 1, lw - 136, win->title, false, fg);
                gfx_set_view(w->cx, w->cy, w->cw, w->ch);
                gfx_text(lx + lw - 97, y + 1, "Running", fg, COL_NONE);
            } else if (i == 0 || i == 1) {
                int idle = 100 - t->cpu_now;
                int prog = 0;
                for (int k = 0; k < proc_count(); k++)
                    prog += t->pcpu[k];
                gfx_text(lx + 7, y + 1, i == 0 ? "System Idle Process" : "System", fg, COL_NONE);
                gfx_text(lx + 157, y + 1, i == 0 ? "0" : "4", fg, COL_NONE);
                ksnprintf(buf, sizeof buf, "%02d", i == 0 ? idle : MAX(t->cpu_now - prog, 0));
                gfx_text(lx + 207, y + 1, buf, fg, COL_NONE);
                size_t total, used;
                uint32_t blocks;
                mm_stats(&total, &used, &blocks);
                ksnprintf(buf, sizeof buf, "%u K", i == 0 ? 16u : (unsigned)(used / 1024));
                gfx_text(lx + 257, y + 1, buf, fg, COL_NONE);
            } else {
                proc_info_t info;
                proc_info(proc_get(i - 2), &info);
                gfx_text(lx + 7, y + 1, info.name, fg, COL_NONE);
                ksnprintf(buf, sizeof buf, "%d", info.pid);
                gfx_text(lx + 157, y + 1, buf, fg, COL_NONE);
                ksnprintf(buf, sizeof buf, "%02d", t->pcpu[i - 2]);
                gfx_text(lx + 207, y + 1, buf, fg, COL_NONE);
                ksnprintf(buf, sizeof buf, "%u K", (unsigned)info.mem_kb);
                gfx_text(lx + 257, y + 1, buf, fg, COL_NONE);
                ksnprintf(buf, sizeof buf, "%d", info.threads);
                gfx_text(lx + 337, y + 1, buf, fg, COL_NONE);
            }
        }
    } else {
        /* processor load now and over the last minute */
        ui_groupbox(lx, ly, 90, 150, "CPU Usage");
        gfx_fill(lx + 10, ly + 22, 70, 104, COL_BLACK);
        for (int i = 0; i < 20; i++) {
            bool lit = (19 - i) * 5 < t->cpu_now;
            gfx_fill(lx + 22, ly + 26 + i * 4, 20, 3, lit ? 0x00FF00 : 0x004000);
            gfx_fill(lx + 46, ly + 26 + i * 4, 20, 3, lit ? 0x00FF00 : 0x004000);
        }
        ksnprintf(buf, sizeof buf, "%d %%", t->cpu_now);
        gfx_text_center(lx + 10, ly + 128, 70, buf, theme.button_text, COL_NONE);
        int gx = lx + 100, gw = lw - 100;
        ui_groupbox(gx, ly, gw, 150, "CPU Usage History");
        int px = gx + 10, py = ly + 22, pw = gw - 20, ph = 118;
        gfx_fill(px, py, pw, ph, COL_BLACK);
        for (int x = 0; x < pw; x += 12)
            gfx_vline(px + x, py, ph, 0x008040);
        for (int y = 0; y < ph; y += 12)
            gfx_hline(px, py + y, pw, 0x008040);
        for (int i = 1; i < t->nhist; i++) {
            int x0 = px + pw - (t->nhist - i + 1) * pw / HISTORY, x1 = px + pw - (t->nhist - i) * pw / HISTORY;
            gfx_line(x0, py + ph - 1 - t->hist[i - 1] * (ph - 2) / 100, x1, py + ph - 1 - t->hist[i] * (ph - 2) / 100,
                     0x00FF00);
        }
        size_t total, used;
        uint32_t blocks;
        mm_stats(&total, &used, &blocks);
        ui_groupbox(lx, ly + 160, lw, 70, "Memory");
        ksnprintf(buf, sizeof buf, "In use: %u K of %u K", (unsigned)(used / 1024), (unsigned)(total / 1024));
        gfx_text(lx + 12, ly + 182, buf, theme.button_text, COL_NONE);
        ksnprintf(buf, sizeof buf, "Programs: %d     Windows: %d", proc_count(), wm_count());
        gfx_text(lx + 12, ly + 202, buf, theme.button_text, COL_NONE);
    }
    for (int i = 0; i < 3; i++) {
        const char *label = button_label(t, i);
        if (!label)
            continue;
        int bx, by;
        button_rect(w, i, &bx, &by);
        ui_button(bx, by, 80, 23, label, t->pressed == i, false);
    }
    /* status bar */
    size_t total, used;
    uint32_t blocks;
    mm_stats(&total, &used, &blocks);
    int y = w->ch - 20;
    ui_bevel_thin(0, y, 110, 20, false);
    ui_bevel_thin(112, y, 110, 20, false);
    ui_bevel_thin(224, y, w->cw - 224, 20, false);
    ksnprintf(buf, sizeof buf, "Processes: %d", proc_count() + 2);
    gfx_text(4, y + 1, buf, theme.button_text, COL_NONE);
    ksnprintf(buf, sizeof buf, "CPU Usage: %d%%", t->cpu_now);
    gfx_text(116, y + 1, buf, theme.button_text, COL_NONE);
    ksnprintf(buf, sizeof buf, "Memory: %uM / %uM", (unsigned)(used >> 20), (unsigned)(total >> 20));
    gfx_text(228, y + 1, buf, theme.button_text, COL_NONE);
}

static void new_task_cb(void *ctx, bool ok, const char *text)
{
    (void)ctx;
    if (ok && text[0])
        shell_run(text);
}

static void press(window_t *w, int b)
{
    tm_t *t = w->data;
    if (t->tab == 0) {
        window_t *win = t->sel >= 0 && t->sel < wm_count() ? app_window(t->sel) : NULL;
        if (b == 0)
            wm_prompt("Create New Task", "Type the name of a program, folder or document:", "", new_task_cb, NULL);
        else if (b == 1 && win)
            wm_switch_to(win);
        else if (b == 2 && win && win != w) {
            proc_t *p = proc_of_window(win);
            if (p)
                proc_kill(p);
            else
                wm_close(win);
        }
    } else if (t->tab == 1 && b == 0) {
        proc_t *p = t->sel >= 2 ? proc_get(t->sel - 2) : NULL;
        if (p)
            proc_kill(p);
        else if (t->sel >= 0)
            wm_message_icon("Task Manager", "This process is part of RibOS itself and cannot be ended.", ICON_WARNING);
    }
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    tm_t *t = w->data;
    (void)buttons;
    if (ev == EV_UP) {
        int was = t->pressed;
        t->pressed = -1;
        if (was >= 0) {
            int bx, by;
            button_rect(w, was, &bx, &by);
            if (ui_hit(x, y, bx, by, 80, 23))
                press(w, was);
        }
        wm_invalidate();
        return;
    }
    if (ev == EV_MOVE)
        return;
    int tab = ui_tab_hit(x, y, 6, 6, tab_names, 3);
    if (tab >= 0) {
        t->tab = tab;
        t->sel = -1;
        wm_invalidate();
        return;
    }
    for (int i = 0; i < 3; i++) {
        int bx, by;
        button_rect(w, i, &bx, &by);
        if (button_label(t, i) && ui_hit(x, y, bx, by, 80, 23))
            t->pressed = i;
    }
    int ly = 36;
    if (t->pressed < 0 && y >= ly + 22 && x >= 16 && x < w->cw - 16) {
        int i = (y - ly - 22) / 18;
        if (i < list_count(t)) {
            t->sel = i;
            if (ev == EV_DBLCLICK && t->tab == 0)
                press(w, 1);
        }
    }
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    tm_t *t = w->data;
    (void)mods;
    if (k == KEY_UP && t->sel > 0) t->sel--;
    if (k == KEY_DOWN && t->sel < list_count(t) - 1) t->sel++;
    if (k == KEY_DELETE) press(w, t->tab == 0 ? 2 : 0);
    if (k == KEY_ESC) wm_close(w);
    wm_invalidate();
}

static void tick(window_t *w)
{
    tm_t *t = w->data;
    if (timer_ms() - t->last_ms >= 1000)
        wm_invalidate();
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *taskmgr_launch(const char *arg)
{
    (void)arg;
    window_t *w = wm_create("Task Manager", ICON_SYSTEM);
    if (!w)
        return NULL;
    tm_t *t = kzalloc(sizeof *t);
    w->data = t;
    t->sel = -1;
    t->pressed = -1;
    t->tab = 1;
    t->last_ms = timer_ms();
    t->last_idle = idle_ms;
    w->bg = COL_FACE;
    w->min_w = 340;
    w->min_h = 300;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    wm_set_client_size(w, 400, 420);
    wm_center(w);
    return w;
}
