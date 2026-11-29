/* RibOS - System: what RibOS knows about this computer. */
#include "apps.h"
#include "fs.h"
#include "net.h"

typedef struct { int scroll; uint32_t last_sec; } sysinfo_t;

#define MAX_ROWS 64
static char rows[MAX_ROWS][96];
static int nrows;

static void add(const char *fmt, ...)
{
    if (nrows >= MAX_ROWS)
        return;
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(rows[nrows++], sizeof rows[0], fmt, ap);
    va_end(ap);
}

static void build(void)
{
    nrows = 0;
    char buf[64];
    add("RibOS %s for %s", RIBOS_VERSION, arch_name());
    add("");
    add("Computer   %s", boot_info.machine);
    arch_cpu_describe(buf, sizeof buf);
    add("Processor  %s", buf);
    add("           %d processor%s running", cpu_count(), cpu_count() == 1 ? "" : "s");
    size_t total, used;
    mm_stats(&total, &used, NULL);
    add("Memory     %u KB installed", (unsigned)boot_info.mem_kb);
    add("Heap       %u KB used, %u KB free", (unsigned)(used / 1024), (unsigned)((total - used) / 1024));
    add("Display    %dx%d, %s", scr_w, scr_h, gfx_driver_name());
    add("Disk       %s", fs_disk_status());
    if (net_if) {
        char ip[16];
        ip_to_str(net_if->ip, ip);
        add("Network    %s, %s", net_if->name, net_if->ip ? ip : "not configured");
    } else {
        add("Network    none");
    }
    add("Started by %s%s%s", boot_info.loader, boot_info.cmdline[0] ? ", options: " : "", boot_info.cmdline);
    format_uptime(timer_ms(), buf, sizeof buf);
    add("Uptime     %s", buf);
    add("");
    add("Devices:");
    for (int i = 0; i < hw_device_count(); i++) {
        char d[90];
        hw_device_describe(i, d, sizeof d);
        add("  %s", d);
    }
}

static int visible(window_t *w) { return MAX((w->ch - 16) / 18, 1); }

static void paint(window_t *w)
{
    sysinfo_t *s = w->data;
    build();
    s->scroll = CLAMP(s->scroll, 0, MAX(nrows - visible(w), 0));
    icon_draw(ICON_SYSTEM, w->cw - SCROLLBAR_W - 44, 8);
    for (int i = 0; i < visible(w) && s->scroll + i < nrows; i++) {
        int r = s->scroll + i;
        int width = w->cw - SCROLLBAR_W - (i < 3 ? 60 : 16);   /* keep clear of the icon */
        gfx_text_n(12, 8 + i * 18, rows[r], gfx_text_fit(rows[r], width), r == 0 ? COL_BLUE : COL_BLACK, COL_NONE);
    }
    ui_scrollbar(w->cw - SCROLLBAR_W, -1, w->ch + 2, nrows, visible(w), s->scroll);
}

static void mouse(window_t *w, int ev, int x, int y, int b)
{
    sysinfo_t *s = w->data;
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    int pos = ui_scrollbar_click(x, y, w->cw - SCROLLBAR_W, -1, w->ch + 2, nrows, visible(w), s->scroll);
    if (pos >= 0)
        s->scroll = pos;
}

static void key(window_t *w, int k, int mods)
{
    sysinfo_t *s = w->data;
    if (k == KEY_UP) s->scroll--;
    if (k == KEY_DOWN) s->scroll++;
    if (k == KEY_PGUP) s->scroll -= visible(w);
    if (k == KEY_PGDN) s->scroll += visible(w);
    s->scroll = CLAMP(s->scroll, 0, MAX(nrows - visible(w), 0));
}

static void tick(window_t *w)
{
    sysinfo_t *s = w->data;
    uint32_t sec = timer_ms() / 1000;
    if (sec != s->last_sec && !w->minimized) {
        s->last_sec = sec;
        wm_invalidate();
    }
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *sysinfo_launch(const char *arg)
{
    window_t *w = wm_create("System", ICON_SYSTEM);
    if (!w)
        return NULL;
    w->data = kzalloc(sizeof(sysinfo_t));
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    wm_set_client_size(w, 540, 420);
    return w;
}
