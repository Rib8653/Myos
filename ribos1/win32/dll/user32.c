/* RibOS - user32.dll: windows, messages and controls for Windows programs.
 *
 * Each top-level window (HWND) of a Windows program is a RibOS window: the
 * program draws its client area into a picture here (see gdi32.dll) and
 * user32 shows it with SYS_WIN_PRESENT; RibOS draws the frame. Child
 * windows, including the standard controls (BUTTON, STATIC, EDIT, LISTBOX),
 * live entirely in here and are drawn into their top-level window's
 * picture. RibOS's events (keys, the mouse, the close button, resizing)
 * become the usual window messages in GetMessage and PeekMessage. */
#include "w32.h"

HDC  WINAPI RibCreateDC(uint32_t *bits, int w, int h, int ox, int oy, const RECT *clip);
void WINAPI RibRetargetDC(HDC dc, uint32_t *bits, int w, int h, int ox, int oy, const RECT *clip);
void WINAPI RibFillRect(HDC dc, const RECT *r, HBRUSH b, BOOL frame);

#define WMAGIC 0x57494E44u
#define DEAD   0x44454144u
#define MAX_TOPS 16

typedef struct wclass {
    char name[64];
    ATOM atom;
    UINT style;
    WNDPROC proc;
    BOOL unicode;
    int wnd_extra;
    HBRUSH bg;
    HICON icon;
    HINSTANCE inst;
    char menu_name[64];                 /* lpszMenuName: a name, or "#123" */
    struct wclass *next;
} wclass_t;

typedef struct wnd wnd_t;
struct wnd {
    uint32_t magic;
    wclass_t *cls;
    WNDPROC proc;
    BOOL unicode;
    wnd_t *parent, *child, *next;   /* children: first is painted first */
    DWORD style, exstyle;
    UINT_PTR id;
    HINSTANCE inst;
    LONG_PTR user;
    int x, y, w, h;                 /* a child: in its parent's client area; a top-level window: its client size */
    int want_x, want_y;             /* a top-level window: where it asked to be (CW_USEDEFAULT: anywhere) */
    char text[256];
    BOOL visible, enabled, invalid, erase;
    /* a top-level window */
    int kwin;
    uint32_t *pix;
    int pw, ph;
    HDC owndc;
    /* controls */
    int state;                      /* buttons: 1 pressed; 2 the mouse over it */
    int checked;
    char *etext;                    /* edit: the text */
    int elen, ecap, caret, anchor, scroll, vscroll;
    char **items;                   /* list box */
    int nitems, sel, top;
    HFONT font;
    BOOL tracking;
    char *extra;
    struct { char name[24]; HANDLE value; } props[6];
    HMENU menu;                     /* a top-level window's menu bar */
    struct dlg *dlg;                /* a dialog box: see u32res.c */
};

static wclass_t *classes;
static ATOM next_atom = 0xC100;
static wnd_t *tops[MAX_TOPS + 1];   /* by RibOS window number */
static wnd_t *focus, *capture, *hover;
static int prev_buttons;
static uint32_t last_flush;
static BOOL surfaces_dirty;

static int32_t ext[8];              /* frame sizes: resizable l t r b, fixed l t r b */
static BOOL have_ext;

static void menu_sync(wnd_t *w);
static void menu_event(wnd_t *top, const ribos_event_t *e);
static void *alloc(size_t n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n); }
static void release(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static wnd_t *W(HWND h)
{
    wnd_t *w = (wnd_t *)h;
    return (uintptr_t)w >= 0x10000 && !((uintptr_t)w & 7) && w->magic == WMAGIC ? w : NULL;
}
static uint32_t now(void) { return (uint32_t)SYS0(SYS_TIME_MS); }

static void frame_ext(void)
{
    if (!have_ext) {
        if (SYS2(SYS_WIN_INFO, -1, ext) != 0) {
            int32_t d[8] = { 8, 30, 8, 8, 3, 25, 3, 3 };
            w_memcpy(ext, d, sizeof d);
        }
        have_ext = TRUE;
    }
}

static wnd_t *top_of(wnd_t *w)
{
    while (w && w->parent && (w->style & WS_CHILD))
        w = w->parent;
    return w;
}

static BOOL is_child(wnd_t *w) { return w && w->parent && (w->style & WS_CHILD); }

/* a window's client area in its top-level window's picture */
static void abs_pos(wnd_t *w, int *x, int *y)
{
    *x = 0;
    *y = 0;
    while (is_child(w)) {
        *x += w->x;
        *y += w->y;
        w = w->parent;
    }
}

static int nc_inset(wnd_t *w)
{
    if (!is_child(w))
        return 0;
    if (w->exstyle & WS_EX_CLIENTEDGE)
        return 2;
    return (w->style & WS_BORDER) ? 1 : 0;
}

static int client_w(wnd_t *w) { return w->w - 2 * nc_inset(w); }
static int client_h(wnd_t *w) { return w->h - 2 * nc_inset(w); }

/* ---- classes ---------------------------------------------------------------------- */

static wclass_t *find_class(const char *name)
{
    if ((uintptr_t)name < 0x10000) {
        for (wclass_t *c = classes; c; c = c->next)
            if (c->atom == (ATOM)(uintptr_t)name)
                return c;
        return NULL;
    }
    for (wclass_t *c = classes; c; c = c->next)
        if (!w_stricmp(c->name, name))
            return c;
    return NULL;
}

static ATOM add_class(const char *name, UINT style, WNDPROC proc, int extra, HINSTANCE inst, HBRUSH bg, HICON icon,
                      BOOL unicode)
{
    if ((uintptr_t)name >= 0x10000 && find_class(name)) {
        SetLastError(1410);                 /* ERROR_CLASS_ALREADY_EXISTS */
        return 0;
    }
    wclass_t *c = alloc(sizeof *c);
    if (!c)
        return 0;
    if ((uintptr_t)name < 0x10000)
        w_snprintf(c->name, sizeof c->name, "#%u", (unsigned)(uintptr_t)name);
    else
        w_strncpy0(c->name, name, sizeof c->name);
    c->atom = next_atom++;
    c->style = style;
    c->proc = proc;
    c->wnd_extra = extra;
    c->inst = inst;
    c->bg = bg;
    c->icon = icon;
    c->unicode = unicode;
    c->next = classes;
    classes = c;
    return c->atom;
}

static char *wide_name(LPCWSTR s, char *buf, int n)
{
    if ((uintptr_t)s < 0x10000)
        return (char *)s;
    w_to_utf8(s, -1, buf, n);
    return buf;
}

/* the class's menu, from WNDCLASS's lpszMenuName */
static ATOM class_menu(ATOM a, const void *menu, BOOL wide)
{
    if (!a || !menu)
        return a;
    for (wclass_t *c = classes; c; c = c->next)
        if (c->atom == a) {
            if ((uintptr_t)menu < 0x10000)
                w_snprintf(c->menu_name, sizeof c->menu_name, "#%u", (unsigned)(uintptr_t)menu);
            else if (wide)
                w_to_utf8(menu, -1, c->menu_name, sizeof c->menu_name);
            else
                w_strncpy0(c->menu_name, menu, sizeof c->menu_name);
        }
    return a;
}

EXPORT ATOM WINAPI RegisterClassExA(const WNDCLASSEXA *c)
{
    return class_menu(add_class(c->lpszClassName, c->style, c->lpfnWndProc, c->cbWndExtra, c->hInstance,
                                c->hbrBackground, c->hIcon, FALSE), c->lpszMenuName, FALSE);
}
EXPORT ATOM WINAPI RegisterClassA(const WNDCLASSA *c)
{
    return class_menu(add_class(c->lpszClassName, c->style, c->lpfnWndProc, c->cbWndExtra, c->hInstance,
                                c->hbrBackground, c->hIcon, FALSE), c->lpszMenuName, FALSE);
}
EXPORT ATOM WINAPI RegisterClassExW(const WNDCLASSEXW *c)
{
    char n[64];
    return class_menu(add_class(wide_name(c->lpszClassName, n, sizeof n), c->style, c->lpfnWndProc, c->cbWndExtra,
                                c->hInstance, c->hbrBackground, c->hIcon, TRUE), c->lpszMenuName, TRUE);
}
EXPORT ATOM WINAPI RegisterClassW(const WNDCLASSW *c)
{
    char n[64];
    return class_menu(add_class(wide_name(c->lpszClassName, n, sizeof n), c->style, c->lpfnWndProc, c->cbWndExtra,
                                c->hInstance, c->hbrBackground, c->hIcon, TRUE), c->lpszMenuName, TRUE);
}
EXPORT BOOL WINAPI UnregisterClassA(LPCSTR name, HINSTANCE inst) { return TRUE; }
EXPORT BOOL WINAPI UnregisterClassW(LPCWSTR name, HINSTANCE inst) { return TRUE; }
EXPORT BOOL WINAPI GetClassInfoExA(HINSTANCE inst, LPCSTR name, WNDCLASSEXA *out)
{
    wclass_t *c = find_class(name);
    if (!c)
        return FALSE;
    w_memset(out, 0, sizeof *out);
    out->cbSize = sizeof *out;
    out->style = c->style;
    out->lpfnWndProc = c->proc;
    out->cbWndExtra = c->wnd_extra;
    out->hInstance = c->inst;
    out->hbrBackground = c->bg;
    out->lpszClassName = name;
    return TRUE;
}
EXPORT int WINAPI GetClassNameA(HWND h, LPSTR buf, int n)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    w_strncpy0(buf, w->cls->name, n);
    return w_strlen(buf);
}
EXPORT int WINAPI GetClassNameW(HWND h, LPWSTR buf, int n)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    return w_from_utf8(w->cls->name, -1, buf, n);
}

/* ---- sending messages ------------------------------------------------------------- */

static LRESULT call(wnd_t *w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (!w || !w->proc)
        return 0;
    return w->proc((HWND)w, msg, wp, lp);
}

/* text messages between A and W windows */
static LRESULT send(wnd_t *w, UINT msg, WPARAM wp, LPARAM lp, BOOL wide)
{
    if (!w)
        return 0;
    if (wide == w->unicode || !lp)
        return call(w, msg, wp, lp);
    switch (msg) {
    case WM_SETTEXT: case EM_REPLACESEL: case 0x0180: /* LB_ADDSTRING */ case 0x0181: /* LB_INSERTSTRING */
    case 0x018F: /* LB_FINDSTRING */ case 0x01A2: /* LB_FINDSTRINGEXACT */
    case 0x0143: /* CB_ADDSTRING */ case 0x014A: /* CB_INSERTSTRING */ case 0x014C: /* CB_FINDSTRING */
    case 0x0158: /* CB_FINDSTRINGEXACT */ {
        char a[1024];
        WCHAR u[1024];
        if (wide) {
            w_to_utf8((LPCWSTR)lp, -1, a, sizeof a);
            return call(w, msg, wp, (LPARAM)a);
        }
        w_from_utf8((LPCSTR)lp, -1, u, 1024);
        return call(w, msg, wp, (LPARAM)u);
    }
    case WM_GETTEXT: case 0x0189: /* LB_GETTEXT */ case 0x0148: /* CB_GETLBTEXT */ {
        char a[1024];
        WCHAR u[1024];
        int n = msg == WM_GETTEXT ? (int)wp : 1024;
        if (n <= 0)
            return 0;
        if (wide) {
            LRESULT r = call(w, msg, msg == WM_GETTEXT ? sizeof a : wp, (LPARAM)a);
            if (r < 0)
                return r;
            return w_from_utf8(a, -1, (LPWSTR)lp, n);
        }
        LRESULT r = call(w, msg, msg == WM_GETTEXT ? 1024 : wp, (LPARAM)u);
        if (r < 0)
            return r;
        return w_to_utf8(u, -1, (LPSTR)lp, n);
    }
    }
    return call(w, msg, wp, lp);
}

EXPORT LRESULT WINAPI SendMessageA(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return send(W(h), msg, wp, lp, FALSE); }
EXPORT LRESULT WINAPI SendMessageW(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return send(W(h), msg, wp, lp, TRUE); }
EXPORT LRESULT WINAPI SendMessageTimeoutA(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT f, UINT t, PDWORD_PTR r)
{
    LRESULT v = SendMessageA(h, m, wp, lp);
    if (r)
        *r = v;
    return TRUE;
}
EXPORT BOOL WINAPI SendNotifyMessageA(HWND h, UINT m, WPARAM wp, LPARAM lp) { SendMessageA(h, m, wp, lp); return TRUE; }
EXPORT LRESULT WINAPI CallWindowProcA(WNDPROC p, HWND h, UINT m, WPARAM wp, LPARAM lp) { return p ? p(h, m, wp, lp) : 0; }
EXPORT LRESULT WINAPI CallWindowProcW(WNDPROC p, HWND h, UINT m, WPARAM wp, LPARAM lp) { return p ? p(h, m, wp, lp) : 0; }

/* ---- the message queue -------------------------------------------------------------- */

#define QMAX 256
static MSG queue[QMAX];
static int qh, qt;
static BOOL quit;
static int quit_code;

static void post(wnd_t *w, UINT msg, WPARAM wp, LPARAM lp)
{
    int next = (qt + 1) % QMAX;
    if (next == qh)
        return;                             /* full: drop it */
    int32_t info[8];
    SYS2(SYS_WIN_INFO, 0, info);
    queue[qt] = (MSG){ (HWND)w, msg, wp, lp, now(), { info[6], info[7] } };
    qt = next;
}

EXPORT BOOL WINAPI PostMessageA(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (h && !W(h))
        return FALSE;
    post(W(h), msg, wp, lp);
    return TRUE;
}
EXPORT BOOL WINAPI PostMessageW(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return PostMessageA(h, msg, wp, lp); }
EXPORT BOOL WINAPI PostThreadMessageA(DWORD t, UINT msg, WPARAM wp, LPARAM lp) { post(NULL, msg, wp, lp); return TRUE; }
EXPORT BOOL WINAPI PostThreadMessageW(DWORD t, UINT msg, WPARAM wp, LPARAM lp) { post(NULL, msg, wp, lp); return TRUE; }
EXPORT void WINAPI PostQuitMessage(int code)
{
    quit = TRUE;
    quit_code = code;
}

/* timers */
typedef struct { wnd_t *w; UINT_PTR id; UINT ms; uint32_t due; TIMERPROC fn; BOOL used; } timer_t;
static timer_t timers[64];
static UINT_PTR next_timer_id = 0x7000;

EXPORT UINT_PTR WINAPI SetTimer(HWND h, UINT_PTR id, UINT ms, TIMERPROC fn)
{
    wnd_t *w = W(h);
    if (!w)
        id = next_timer_id++;
    if (ms < 10)
        ms = 10;
    int free_slot = -1;
    for (int i = 0; i < 64; i++) {
        if (timers[i].used && timers[i].w == w && timers[i].id == id) {
            free_slot = i;
            break;
        }
        if (!timers[i].used && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0)
        return 0;
    timers[free_slot] = (timer_t){ w, id, ms, now() + ms, fn, TRUE };
    return id ? id : 1;
}

EXPORT BOOL WINAPI KillTimer(HWND h, UINT_PTR id)
{
    wnd_t *w = W(h);
    for (int i = 0; i < 64; i++)
        if (timers[i].used && timers[i].w == w && timers[i].id == id) {
            timers[i].used = FALSE;
            return TRUE;
        }
    return FALSE;
}

static int timer_wait(void)                 /* ms until the next timer, -1 for none */
{
    int best = -1;
    uint32_t t = now();
    for (int i = 0; i < 64; i++)
        if (timers[i].used) {
            int d = (int)(timers[i].due - t);
            if (d < 0)
                d = 0;
            if (best < 0 || d < best)
                best = d;
        }
    return best;
}

static BOOL timer_due(MSG *m, BOOL remove)
{
    uint32_t t = now();
    for (int i = 0; i < 64; i++)
        if (timers[i].used && (int)(t - timers[i].due) >= 0) {
            *m = (MSG){ (HWND)timers[i].w, WM_TIMER, timers[i].id, (LPARAM)timers[i].fn, t, { 0, 0 } };
            if (remove)
                timers[i].due = t + timers[i].ms;
            return TRUE;
        }
    return FALSE;
}

/* windows that need painting, parents first */
static wnd_t *find_invalid(wnd_t *w)
{
    for (; w; w = w->next) {
        if (!w->visible)
            continue;
        if (w->invalid)
            return w;
        wnd_t *c = find_invalid(w->child);
        if (c)
            return c;
    }
    return NULL;
}

static wnd_t *any_invalid(void)
{
    for (int i = 1; i <= MAX_TOPS; i++)
        if (tops[i] && tops[i]->visible) {
            if (tops[i]->invalid)
                return tops[i];
            wnd_t *c = find_invalid(tops[i]->child);
            if (c)
                return c;
        }
    return NULL;
}

/* show what was drawn */
static void flush(void)
{
    if (!surfaces_dirty)
        return;
    surfaces_dirty = FALSE;
    for (int i = 1; i <= MAX_TOPS; i++)
        if (tops[i] && tops[i]->pix)
            SYS4(SYS_WIN_PRESENT, tops[i]->kwin, tops[i]->pix, tops[i]->pw, tops[i]->ph);
    last_flush = now();
}

EXPORT void WINAPI RibFlush(void) { flush(); }

/* ---- keys -------------------------------------------------------------------------- */

static int last_vk;
static uint32_t last_vk_time;
static int key_mods;

static int vk_of(int key, int *ch)
{
    *ch = 0;
    switch (key) {
    case RIBOS_KEY_BACKSPACE: *ch = 8; return VK_BACK;
    case RIBOS_KEY_TAB: *ch = 9; return VK_TAB;
    case RIBOS_KEY_ENTER: *ch = 13; return VK_RETURN;
    case RIBOS_KEY_ESC: *ch = 27; return VK_ESCAPE;
    case RIBOS_KEY_UP: return VK_UP;
    case RIBOS_KEY_DOWN: return VK_DOWN;
    case RIBOS_KEY_LEFT: return VK_LEFT;
    case RIBOS_KEY_RIGHT: return VK_RIGHT;
    case RIBOS_KEY_HOME: return VK_HOME;
    case RIBOS_KEY_END: return VK_END;
    case RIBOS_KEY_PGUP: return VK_PRIOR;
    case RIBOS_KEY_PGDN: return VK_NEXT;
    case RIBOS_KEY_INSERT: return VK_INSERT;
    case RIBOS_KEY_DELETE: return VK_DELETE;
    }
    if (key >= RIBOS_KEY_F1 && key < RIBOS_KEY_F1 + 12)
        return VK_F1 + key - RIBOS_KEY_F1;
    if (key < 32 || key > 255)
        return 0;
    *ch = key;
    if (key >= 'a' && key <= 'z') return key - 32;
    if (key >= 'A' && key <= 'Z') return key;
    if (key >= '0' && key <= '9') return key;
    switch (key) {
    case ' ': return VK_SPACE;
    case ')': return '0';
    case '!': return '1';
    case '@': return '2';
    case '#': return '3';
    case '$': return '4';
    case '%': return '5';
    case '^': return '6';
    case '&': return '7';
    case '*': return '8';
    case '(': return '9';
    case ';': case ':': return 0xBA;
    case '=': case '+': return VK_OEM_PLUS;
    case ',': case '<': return VK_OEM_COMMA;
    case '-': case '_': return VK_OEM_MINUS;
    case '.': case '>': return VK_OEM_PERIOD;
    case '/': case '?': return 0xBF;
    case '`': case '~': return 0xC0;
    case '[': case '{': return 0xDB;
    case '\\': case '|': return 0xDC;
    case ']': case '}': return 0xDD;
    case '\'': case '"': return 0xDE;
    }
    return 0;
}

EXPORT SHORT WINAPI GetAsyncKeyState(int vk)
{
    if (vk == VK_SHIFT || vk == 0xA0 || vk == 0xA1) return (key_mods & RIBOS_MOD_SHIFT) ? (SHORT)0x8000 : 0;
    if (vk == VK_CONTROL || vk == 0xA2 || vk == 0xA3) return (key_mods & RIBOS_MOD_CTRL) ? (SHORT)0x8000 : 0;
    if (vk == VK_MENU || vk == 0xA4 || vk == 0xA5) return (key_mods & RIBOS_MOD_ALT) ? (SHORT)0x8000 : 0;
    if (vk == VK_LBUTTON) return (prev_buttons & 1) ? (SHORT)0x8000 : 0;
    if (vk == VK_RBUTTON) return (prev_buttons & 2) ? (SHORT)0x8000 : 0;
    /* RibOS reports key presses (with repeats) but not releases: a key
     * counts as held for a moment after each press */
    if (vk == last_vk && now() - last_vk_time < 600)
        return (SHORT)0x8000;
    return 0;
}
EXPORT SHORT WINAPI GetKeyState(int vk) { return GetAsyncKeyState(vk); }
EXPORT BOOL WINAPI GetKeyboardState(BYTE *keys)
{
    for (int i = 0; i < 256; i++)
        keys[i] = GetAsyncKeyState(i) ? 0x80 : 0;
    return TRUE;
}
EXPORT UINT WINAPI MapVirtualKeyA(UINT code, UINT type) { return code; }
EXPORT UINT WINAPI MapVirtualKeyW(UINT code, UINT type) { return code; }
EXPORT SHORT WINAPI VkKeyScanA(CHAR c) { int ch; return (SHORT)vk_of((unsigned char)c, &ch); }
EXPORT SHORT WINAPI VkKeyScanW(WCHAR c) { int ch; return (SHORT)vk_of(c < 256 ? c : 0, &ch); }

/* ---- turning RibOS events into messages ------------------------------------------------ */

static wnd_t *child_at(wnd_t *w, int *x, int *y)
{
    /* the last child is on top */
    wnd_t *hit = NULL;
    for (wnd_t *c = w->child; c; c = c->next)
        if (c->visible && *x >= c->x && *y >= c->y && *x < c->x + c->w && *y < c->y + c->h)
            hit = c;
    if (!hit)
        return w;
    *x -= hit->x + nc_inset(hit);
    *y -= hit->y + nc_inset(hit);
    return child_at(hit, x, y);
}

static void set_hover(wnd_t *w)
{
    if (w == hover)
        return;
    wnd_t *old = hover;
    hover = w;
    if (old && old->magic == WMAGIC) {
        if (old->tracking) {
            old->tracking = FALSE;
            post(old, WM_MOUSELEAVE, 0, 0);
        }
        call(old, WM_USER + 0x7F00, 0, 0);  /* the built-in controls: the mouse left */
    }
}

static void resize_surface(wnd_t *w, int cw, int ch)
{
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    if (cw == w->pw && ch == w->ph && w->pix)
        return;
    uint32_t *pix = HeapAlloc(GetProcessHeap(), 0, (size_t)cw * ch * 4);
    if (!pix)
        return;
    for (int i = 0; i < cw * ch; i++)
        pix[i] = 0xFFFFFF;
    if (w->pix) {
        for (int y = 0; y < ch && y < w->ph; y++)
            w_memcpy(pix + y * cw, w->pix + y * w->pw, (size_t)(cw < w->pw ? cw : w->pw) * 4);
        release(w->pix);
    }
    w->pix = pix;
    w->pw = cw;
    w->ph = ch;
    w->w = cw;
    w->h = ch;
    if (w->owndc) {
        RECT r = { 0, 0, cw, ch };
        RibRetargetDC(w->owndc, pix, cw, ch, 0, 0, &r);
    }
}

static void invalidate_tree(wnd_t *w, BOOL erase)
{
    w->invalid = TRUE;
    w->erase |= erase;
    for (wnd_t *c = w->child; c; c = c->next)
        invalidate_tree(c, erase);
}

static void deliver(const ribos_event_t *e)
{
    wnd_t *top = e->win >= 1 && e->win <= MAX_TOPS ? tops[e->win] : NULL;
    if (!top)
        return;
    switch (e->type) {
    case RIBOS_EV_KEY: {
        int ch, vk = vk_of(e->key, &ch);
        key_mods = e->mods;
        wnd_t *t = focus && top_of(focus) == top ? focus : top;
        if (!vk && !ch)
            return;
        last_vk = vk;
        last_vk_time = now();
        BOOL alt = (e->mods & RIBOS_MOD_ALT) != 0;
        if ((e->mods & RIBOS_MOD_CTRL) && ch >= 'a' && ch <= 'z')
            ch &= 0x1F;
        else if ((e->mods & RIBOS_MOD_CTRL) && ch >= 'A' && ch <= 'Z')
            ch &= 0x1F;
        LPARAM lp = 1 | (alt ? (1 << 29) : 0);
        post(t, alt ? WM_SYSKEYDOWN : WM_KEYDOWN, vk, lp);
        if (ch)
            post(t, alt ? WM_SYSCHAR : WM_CHAR, ch, lp);
        post(t, alt ? WM_SYSKEYUP : WM_KEYUP, vk, lp | (3u << 30));
        break;
    }
    case RIBOS_EV_MOUSE_DOWN:
    case RIBOS_EV_MOUSE_UP:
    case RIBOS_EV_MOUSE_MOVE: {
        key_mods = e->mods;
        int x = e->x, y = e->y;
        wnd_t *t;
        if (capture && top_of(capture) == top) {
            int ax, ay;
            abs_pos(capture, &ax, &ay);
            t = capture;
            x -= ax + nc_inset(capture);
            y -= ay + nc_inset(capture);
        } else {
            t = child_at(top, &x, &y);
        }
        BOOL outside = e->x < 0 || e->y < 0 || e->x >= top->w || e->y >= top->h;
        int buttons = e->buttons;
        WPARAM mk = ((buttons & 1) ? MK_LBUTTON : 0) | ((buttons & 2) ? MK_RBUTTON : 0) |
                    ((e->mods & RIBOS_MOD_SHIFT) ? MK_SHIFT : 0) | ((e->mods & RIBOS_MOD_CTRL) ? MK_CONTROL : 0);
        LPARAM lp = MAKELPARAM((WORD)(SHORT)x, (WORD)(SHORT)y);
        if (e->type == RIBOS_EV_MOUSE_MOVE) {
            set_hover(outside && !capture ? NULL : t);
            if (!outside || capture)
                post(t, WM_MOUSEMOVE, mk, lp);
        } else if (e->type == RIBOS_EV_MOUSE_DOWN) {
            int changed = buttons & ~prev_buttons;
            if (!changed)
                changed = buttons;
            BOOL dbl = e->clicks >= 2 && (t->cls->style & CS_DBLCLKS);
            if (t->enabled) {
                if (changed & 1)
                    post(t, dbl ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN, mk, lp);
                if (changed & 2)
                    post(t, dbl ? WM_RBUTTONDBLCLK : WM_RBUTTONDOWN, mk, lp);
            }
        } else {
            int changed = prev_buttons & ~buttons;
            if (!changed)
                changed = 1;
            if (changed & 1)
                post(t, WM_LBUTTONUP, mk, lp);
            if (changed & 2)
                post(t, WM_RBUTTONUP, mk, lp);
        }
        prev_buttons = buttons;
        break;
    }
    case RIBOS_EV_CLOSE:
        post(top, WM_CLOSE, 0, 0);
        break;
    case RIBOS_EV_COMMAND:
    case RIBOS_EV_MENU_CLOSED:
        menu_event(top, e);
        break;
    case RIBOS_EV_RESIZE: {
        resize_surface(top, e->x, e->y);
        int32_t info[8];
        int state = (int)SYS2(SYS_WIN_INFO, top->kwin, info);
        call(top, WM_SIZE, state == 2 ? SIZE_MINIMIZED : SIZE_RESTORED, MAKELPARAM(top->pw, top->ph));
        invalidate_tree(top, TRUE);
        break;
    }
    }
}

/* wait up to timeout ms (-1: for ever, 0: just look) for RibOS events */
static void pump(int timeout)
{
    ribos_event_t e;
    if (SYS2(SYS_WAIT_EVENT, &e, timeout) == 1) {
        deliver(&e);
        while (SYS1(SYS_POLL_EVENT, &e) == 1)
            deliver(&e);
    }
}

static BOOL next_message(LPMSG m, BOOL remove, BOOL wait)
{
    for (;;) {
        if (qh != qt) {
            *m = queue[qh];
            if (remove)
                qh = (qh + 1) % QMAX;
            return TRUE;
        }
        if (quit) {
            *m = (MSG){ NULL, WM_QUIT, (WPARAM)quit_code, 0, now(), { 0, 0 } };
            if (remove)
                quit = FALSE;
            return TRUE;
        }
        wnd_t *inv = any_invalid();
        if (inv) {
            *m = (MSG){ (HWND)inv, WM_PAINT, 0, 0, now(), { 0, 0 } };
            return TRUE;
        }
        if (timer_due(m, remove))
            return TRUE;
        if (wait) {
            flush();
            pump(timer_wait());
        } else {
            if (now() - last_flush > 15)
                flush();
            pump(0);
            if (qh == qt && !any_invalid() && !quit) {
                MSG t;
                if (!timer_due(&t, FALSE)) {
                    flush();
                    return FALSE;
                }
            }
        }
    }
}

EXPORT BOOL WINAPI GetMessageA(LPMSG m, HWND h, UINT min, UINT max)
{
    next_message(m, TRUE, TRUE);
    return m->message != WM_QUIT;
}
EXPORT BOOL WINAPI GetMessageW(LPMSG m, HWND h, UINT min, UINT max) { return GetMessageA(m, h, min, max); }
EXPORT BOOL WINAPI PeekMessageA(LPMSG m, HWND h, UINT min, UINT max, UINT remove)
{
    return next_message(m, (remove & PM_REMOVE) != 0, FALSE);
}
EXPORT BOOL WINAPI PeekMessageW(LPMSG m, HWND h, UINT min, UINT max, UINT remove) { return PeekMessageA(m, h, min, max, remove); }
EXPORT BOOL WINAPI WaitMessage(void)
{
    if (qh == qt && !any_invalid()) {
        flush();
        pump(timer_wait());
    }
    return TRUE;
}
EXPORT DWORD WINAPI MsgWaitForMultipleObjects(DWORD n, const HANDLE *h, BOOL all, DWORD ms, DWORD mask)
{
    if (qh != qt || any_invalid())
        return WAIT_OBJECT_0 + n;
    flush();
    int t = timer_wait();
    int wait = ms == INFINITE ? t : (t >= 0 && t < (int)ms ? t : (int)ms);
    pump(wait);
    return qh != qt || any_invalid() ? WAIT_OBJECT_0 + n : WAIT_TIMEOUT;
}
EXPORT DWORD WINAPI MsgWaitForMultipleObjectsEx(DWORD n, const HANDLE *h, DWORD ms, DWORD mask, DWORD flags)
{
    return MsgWaitForMultipleObjects(n, h, FALSE, ms, mask);
}
EXPORT DWORD WINAPI GetQueueStatus(UINT flags)
{
    pump(0);
    return qh != qt || any_invalid() ? 0x00FF00FF : 0;
}
EXPORT BOOL WINAPI GetInputState(void) { return GetQueueStatus(0) != 0; }
EXPORT BOOL WINAPI TranslateMessage(const MSG *m) { return TRUE; }   /* WM_CHAR is posted already */
EXPORT DWORD WINAPI GetMessageTime(void) { return now(); }
EXPORT DWORD WINAPI GetMessagePos(void)
{
    int32_t info[8];
    SYS2(SYS_WIN_INFO, 0, info);
    return MAKELONG(info[6], info[7]);
}
EXPORT UINT WINAPI RegisterWindowMessageA(LPCSTR s) { static UINT n = 0xC000; return n++; }
EXPORT UINT WINAPI RegisterWindowMessageW(LPCWSTR s) { return RegisterWindowMessageA(NULL); }
EXPORT BOOL WINAPI InSendMessage(void) { return FALSE; }

EXPORT LRESULT WINAPI DispatchMessageA(const MSG *m)
{
    wnd_t *w = W(m->hwnd);
    if (m->message == WM_TIMER && m->lParam) {
        ((TIMERPROC)m->lParam)(m->hwnd, WM_TIMER, m->wParam, now());
        return 0;
    }
    if (!w)
        return 0;
    LRESULT r = call(w, m->message, m->wParam, m->lParam);
    if (m->message == WM_PAINT && w->magic == WMAGIC)
        w->invalid = FALSE;                 /* even if it did not call BeginPaint */
    return r;
}
EXPORT LRESULT WINAPI DispatchMessageW(const MSG *m) { return DispatchMessageA(m); }

/* ---- painting -------------------------------------------------------------------------- */

static void client_clip(wnd_t *w, RECT *clip, int *ox, int *oy)
{
    int ax, ay;
    abs_pos(w, &ax, &ay);
    int in = nc_inset(w);
    *ox = ax + in;
    *oy = ay + in;
    *clip = (RECT){ *ox, *oy, *ox + client_w(w), *oy + client_h(w) };
    for (wnd_t *p = w->parent; is_child(w) && p; w = p, p = p->parent) {
        int px, py;
        abs_pos(p, &px, &py);
        int pin = nc_inset(p);
        RECT pr = { px + pin, py + pin, px + pin + client_w(p), py + pin + client_h(p) };
        if (pr.left > clip->left) clip->left = pr.left;
        if (pr.top > clip->top) clip->top = pr.top;
        if (pr.right < clip->right) clip->right = pr.right;
        if (pr.bottom < clip->bottom) clip->bottom = pr.bottom;
        if (!is_child(p))
            break;
    }
}

static HDC dc_for(wnd_t *w, BOOL whole)
{
    wnd_t *t = top_of(w);
    if (!t || !t->pix)
        return NULL;
    RECT clip;
    int ox, oy;
    client_clip(w, &clip, &ox, &oy);
    if (whole && is_child(w)) {             /* the border too */
        int in = nc_inset(w);
        ox -= in, oy -= in;
        clip.left -= in, clip.top -= in, clip.right += in, clip.bottom += in;
    }
    return RibCreateDC(t->pix, t->pw, t->ph, ox, oy, &clip);
}

static void erase(wnd_t *w, HDC dc)
{
    if (!w->erase)
        return;
    w->erase = FALSE;
    if (!call(w, WM_ERASEBKGND, (WPARAM)dc, 0)) {
    }
}

static void paint_border(wnd_t *w)
{
    int in = nc_inset(w);
    if (!in)
        return;
    HDC dc = dc_for(w, TRUE);
    if (!dc)
        return;
    RECT r = { 0, 0, w->w, w->h };
    HBRUSH b = CreateSolidBrush(RGB(0xAB, 0xAD, 0xB3));
    RibFillRect(dc, &r, b, TRUE);
    if (in == 2) {
        InflateRect(&r, -1, -1);
        HBRUSH b2 = CreateSolidBrush(RGB(0xE3, 0xE9, 0xEF));
        RibFillRect(dc, &r, b2, TRUE);
        DeleteObject(b2);
    }
    DeleteObject(b);
    DeleteDC(dc);
}

EXPORT HDC WINAPI BeginPaint(HWND h, LPPAINTSTRUCT ps)
{
    wnd_t *w = W(h);
    w_memset(ps, 0, sizeof *ps);
    if (!w)
        return NULL;
    HDC dc = dc_for(w, FALSE);
    ps->hdc = dc;
    ps->rcPaint = (RECT){ 0, 0, client_w(w), client_h(w) };
    if (!dc)
        return NULL;
    paint_border(w);
    ps->fErase = !w->erase;
    erase(w, dc);
    w->invalid = FALSE;
    for (wnd_t *c = w->child; c; c = c->next)   /* drawn over: they draw again */
        invalidate_tree(c, TRUE);
    return dc;
}

EXPORT BOOL WINAPI EndPaint(HWND h, const PAINTSTRUCT *ps)
{
    if (ps->hdc)
        DeleteDC(ps->hdc);
    surfaces_dirty = TRUE;
    return TRUE;
}

EXPORT HDC WINAPI GetDC(HWND h)
{
    wnd_t *w = W(h);
    if (!w)
        return CreateCompatibleDC(NULL);
    if (w->cls->style & (CS_OWNDC | CS_CLASSDC)) {
        if (!w->owndc)
            w->owndc = dc_for(w, FALSE);
        return w->owndc;
    }
    return dc_for(w, FALSE);
}
EXPORT HDC WINAPI GetDCEx(HWND h, HRGN r, DWORD f) { return GetDC(h); }
EXPORT HDC WINAPI GetWindowDC(HWND h) { return GetDC(h); }

EXPORT int WINAPI ReleaseDC(HWND h, HDC dc)
{
    wnd_t *w = W(h);
    surfaces_dirty = TRUE;
    if (w && dc == w->owndc)
        return 1;
    DeleteDC(dc);
    if (now() - last_flush > 15)
        flush();
    return 1;
}

EXPORT BOOL WINAPI InvalidateRect(HWND h, const RECT *r, BOOL erase_bg)
{
    wnd_t *w = W(h);
    if (!h) {
        for (int i = 1; i <= MAX_TOPS; i++)
            if (tops[i])
                invalidate_tree(tops[i], TRUE);
        return TRUE;
    }
    if (!w)
        return FALSE;
    w->invalid = TRUE;
    w->erase |= erase_bg;
    return TRUE;
}
EXPORT BOOL WINAPI InvalidateRgn(HWND h, HRGN r, BOOL e) { return InvalidateRect(h, NULL, e); }
EXPORT BOOL WINAPI ValidateRect(HWND h, const RECT *r) { wnd_t *w = W(h); if (w) w->invalid = FALSE; return TRUE; }
EXPORT BOOL WINAPI ValidateRgn(HWND h, HRGN r) { return ValidateRect(h, NULL); }
EXPORT BOOL WINAPI GetUpdateRect(HWND h, LPRECT r, BOOL e)
{
    wnd_t *w = W(h);
    if (r && w)
        *r = (RECT){ 0, 0, client_w(w), client_h(w) };
    return w && w->invalid;
}
EXPORT BOOL WINAPI RedrawWindow(HWND h, const RECT *r, HRGN g, UINT flags)
{
    wnd_t *w = W(h);
    if (w) {
        invalidate_tree(w, TRUE);
        if (flags & 0x100)                  /* RDW_UPDATENOW */
            UpdateWindow(h);
    }
    return TRUE;
}

static void paint_now(wnd_t *w)
{
    if (!w->visible)
        return;
    if (w->invalid) {
        call(w, WM_PAINT, 0, 0);
        w->invalid = FALSE;
    }
    for (wnd_t *c = w->child; c; c = c->next)
        paint_now(c);
}

EXPORT BOOL WINAPI UpdateWindow(HWND h)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    paint_now(w);
    flush();
    return TRUE;
}

/* ---- creating and destroying windows ------------------------------------------------------- */

static LRESULT CALLBACK button_proc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK static_proc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK edit_proc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK listbox_proc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK combobox_proc(HWND, UINT, WPARAM, LPARAM);

static LRESULT CALLBACK dlg_wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void builtin_classes(void)
{
    static BOOL done;
    if (done)
        return;
    done = TRUE;
    add_class("BUTTON", CS_DBLCLKS, button_proc, 0, NULL, NULL, NULL, FALSE);
    add_class("STATIC", 0, static_proc, 0, NULL, NULL, NULL, FALSE);
    add_class("EDIT", CS_DBLCLKS, edit_proc, 0, NULL, NULL, NULL, FALSE);
    add_class("LISTBOX", CS_DBLCLKS, listbox_proc, 0, NULL, NULL, NULL, FALSE);
    add_class("COMBOBOX", CS_DBLCLKS, combobox_proc, 0, NULL, NULL, NULL, FALSE);
    add_class("#32770", CS_DBLCLKS, dlg_wndproc, 32, NULL, (HBRUSH)(COLOR_BTNFACE + 1), NULL, FALSE);   /* dialog boxes */
}

static void realize(wnd_t *w)
{
    if (w->kwin || is_child(w))
        return;
    int slot = 0;
    char title[64];
    w_strncpy0(title, w->text[0] ? w->text : " ", sizeof title);
    int flags = RIBOS_WIN_MOVES;
    if (w->style & WS_THICKFRAME)
        flags |= RIBOS_WIN_RESIZABLE;
    if (!(w->style & WS_MINIMIZEBOX) && (w->style & WS_CAPTION) == WS_CAPTION && !(w->style & WS_THICKFRAME))
        flags |= RIBOS_WIN_NO_MIN;
    if (w->want_x != CW_USEDEFAULT)
        flags |= RIBOS_WIN_AT;
    slot = (int)SYS6(SYS_WIN_CREATE, title, w->w, w->h, flags, w->want_x, w->want_y);
    if (slot < 1 || slot > MAX_TOPS)
        return;
    w->kwin = slot;
    tops[slot] = w;
    if (w->menu)
        menu_sync(w);
    resize_surface(w, w->w, w->h);
    invalidate_tree(w, TRUE);
}

static void unrealize(wnd_t *w)
{
    if (!w->kwin)
        return;
    SYS1(SYS_WIN_CLOSE, w->kwin);
    tops[w->kwin] = NULL;
    w->kwin = 0;
}

static HMENU class_menu_load(wclass_t *c, HINSTANCE inst);

static HWND create(DWORD ex, const char *cls_name, const void *name_orig, BOOL wide, DWORD style, int x, int y, int cx,
                   int cy, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    builtin_classes();
    wclass_t *cls = find_class(cls_name);
    if (!cls) {
        SetLastError(1407);                 /* ERROR_CANNOT_FIND_WND_CLASS */
        return NULL;
    }
    wnd_t *p = W(parent);
    if ((style & WS_CHILD) && !p) {
        SetLastError(1406);
        return NULL;
    }
    wnd_t *w = alloc(sizeof *w);
    if (!w)
        return NULL;
    if (cls->wnd_extra > 0 && !(w->extra = alloc(cls->wnd_extra))) {
        release(w);
        return NULL;
    }
    w->magic = WMAGIC;
    w->cls = cls;
    w->proc = cls->proc;
    w->unicode = cls->unicode;
    w->style = style;
    w->exstyle = ex;
    w->inst = inst;
    w->enabled = !(style & WS_DISABLED);
    w->sel = -1;
    char name[256] = "";
    if (name_orig && (uintptr_t)name_orig >= 0x10000) {
        if (wide)
            w_to_utf8(name_orig, -1, name, sizeof name);
        else
            w_strncpy0(name, name_orig, sizeof name);
    }
    w_strncpy0(w->text, name, sizeof w->text);
    if (style & WS_CHILD) {
        w->id = (UINT_PTR)menu;
        w->parent = p;
        w->x = x == CW_USEDEFAULT ? 0 : x;
        w->y = y == CW_USEDEFAULT ? 0 : y;
        w->w = cx == CW_USEDEFAULT ? 100 : cx;
        w->h = cy == CW_USEDEFAULT ? 100 : cy;
        if (!p->child) {
            p->child = w;
        } else {
            wnd_t *c = p->child;
            while (c->next)
                c = c->next;
            c->next = w;
        }
    } else {
        frame_ext();
        BOOL thick = (style & WS_THICKFRAME) != 0;
        int l = thick ? ext[0] : ext[4], t = thick ? ext[1] : ext[5], r = thick ? ext[2] : ext[6], b = thick ? ext[3] : ext[7];
        w->parent = p;                      /* the owner */
        w->menu = menu ? menu : class_menu_load(cls, inst);
        w->want_x = x;
        w->want_y = y == CW_USEDEFAULT ? 0 : y;
        w->w = cx == CW_USEDEFAULT ? 520 : cx - l - r;
        w->h = (cx == CW_USEDEFAULT || cy == CW_USEDEFAULT) ? 380 : cy - t - b;
        if (w->w < 40) w->w = 40;
        if (w->h < 10) w->h = 10;
        if (w->w > 4000) w->w = 4000;
        if (w->h > 4000) w->h = 4000;
    }
    /* WM_NCCREATE and WM_CREATE get a CREATESTRUCT in the window's own flavour */
    WCHAR wname[256], wcls[64];
    CREATESTRUCTA cs = { param, inst, menu, parent, w->h, w->w, w->y, w->x, (LONG)style, NULL, cls_name, ex };
    if (w->unicode) {
        w_from_utf8(name, -1, wname, 256);
        w_from_utf8((uintptr_t)cls_name < 0x10000 ? "" : cls_name, -1, wcls, 64);
        cs.lpszName = (LPCSTR)wname;
        cs.lpszClass = (uintptr_t)cls_name < 0x10000 ? cls_name : (LPCSTR)wcls;
    } else {
        cs.lpszName = name;
    }
    if (!call(w, WM_NCCREATE, 0, (LPARAM)&cs)) {
        w->magic = DEAD;
        return NULL;
    }
    if (call(w, WM_CREATE, 0, (LPARAM)&cs) == -1) {
        DestroyWindow((HWND)w);
        return NULL;
    }
    if (w->magic != WMAGIC)
        return NULL;
    call(w, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client_w(w), client_h(w)));
    if (style & WS_VISIBLE) {
        w->style &= ~WS_VISIBLE;
        ShowWindow((HWND)w, (style & WS_MAXIMIZE) ? SW_SHOWMAXIMIZED : SW_SHOW);
    }
    return (HWND)w;
}

EXPORT HWND WINAPI CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                   HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    return create(ex, cls, name, FALSE, style, x, y, w, h, parent, menu, inst, param);
}

EXPORT HWND WINAPI CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h,
                                   HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    char c[64];
    return create(ex, wide_name(cls, c, sizeof c), name, TRUE, style, x, y, w, h, parent, menu, inst, param);
}

static void destroy(wnd_t *w)
{
    call(w, WM_DESTROY, 0, 0);
    for (wnd_t *c = w->child; c;) {
        wnd_t *n = c->next;
        if (c->magic == WMAGIC)
            destroy(c);
        c = n;
    }
    /* owned top-level windows go too */
    for (int i = 1; i <= MAX_TOPS; i++)
        if (tops[i] && tops[i]->parent == w && tops[i] != w && tops[i]->magic == WMAGIC)
            destroy(tops[i]);
    call(w, WM_NCDESTROY, 0, 0);
    if (is_child(w)) {
        wnd_t **pp = &w->parent->child;
        while (*pp && *pp != w)
            pp = &(*pp)->next;
        if (*pp)
            *pp = w->next;
        invalidate_tree(w->parent, TRUE);
    }
    for (int i = 0; i < 64; i++)
        if (timers[i].used && timers[i].w == w)
            timers[i].used = FALSE;
    if (focus == w)
        focus = NULL;
    if (capture == w)
        capture = NULL;
    if (hover == w)
        hover = NULL;
    unrealize(w);
    if (w->owndc)
        DeleteDC(w->owndc);
    release(w->pix);
    release(w->etext);
    for (int i = 0; i < w->nitems; i++)
        release(w->items[i]);
    release(w->items);
    w->pix = NULL;
    w->magic = DEAD;                        /* the memory stays, so stale handles are safe */
}

EXPORT BOOL WINAPI DestroyWindow(HWND h)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    destroy(w);
    return TRUE;
}

EXPORT BOOL WINAPI IsWindow(HWND h) { return W(h) != NULL; }
EXPORT BOOL WINAPI IsWindowVisible(HWND h)
{
    for (wnd_t *w = W(h); w; w = is_child(w) ? w->parent : NULL)
        if (!w->visible)
            return FALSE;
    return W(h) != NULL;
}
EXPORT BOOL WINAPI IsWindowEnabled(HWND h) { wnd_t *w = W(h); return w && w->enabled; }
EXPORT BOOL WINAPI EnableWindow(HWND h, BOOL on)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    BOOL was = !w->enabled;
    if (w->enabled != !!on) {
        w->enabled = !!on;
        call(w, WM_ENABLE, on, 0);
        invalidate_tree(w, TRUE);
    }
    return was;
}

EXPORT HWND WINAPI SetFocus(HWND h)
{
    wnd_t *w = W(h), *old = focus;
    if (w == old)
        return (HWND)old;
    focus = w;
    if (old && old->magic == WMAGIC) {
        call(old, WM_KILLFOCUS, (WPARAM)w, 0);
        old->invalid = TRUE;
    }
    if (w) {
        call(w, WM_SETFOCUS, (WPARAM)old, 0);
        w->invalid = TRUE;
    }
    return (HWND)old;
}
EXPORT HWND WINAPI GetFocus(void) { return (HWND)focus; }

EXPORT BOOL WINAPI ShowWindow(HWND h, int how)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    BOOL was = w->visible;
    if (how == SW_HIDE) {
        w->visible = FALSE;
        w->style &= ~WS_VISIBLE;
        if (is_child(w))
            invalidate_tree(w->parent, TRUE);
        else
            unrealize(w);
        return was;
    }
    w->visible = TRUE;
    w->style |= WS_VISIBLE;
    if (is_child(w)) {
        invalidate_tree(w, TRUE);
        return was;
    }
    if (!w->kwin) {
        realize(w);
        call(w, WM_SHOWWINDOW, TRUE, 0);
        call(w, WM_ACTIVATE, 1, 0);
        if (!focus || top_of(focus) != w)
            SetFocus((HWND)w);
    }
    if (!w->kwin)
        return was;
    switch (how) {
    case SW_SHOWMINIMIZED: case SW_MINIMIZE: case SW_SHOWMINNOACTIVE:
        SYS2(SYS_WIN_STATE, w->kwin, RIBOS_SHOW_MINIMIZE);
        break;
    case SW_SHOWMAXIMIZED:
        SYS2(SYS_WIN_STATE, w->kwin, RIBOS_SHOW_MAXIMIZE);
        break;
    case SW_RESTORE: case SW_SHOWNORMAL:
        SYS2(SYS_WIN_STATE, w->kwin, RIBOS_SHOW_NORMAL);
        break;
    }
    return was;
}
EXPORT BOOL WINAPI ShowWindowAsync(HWND h, int how) { return ShowWindow(h, how); }
EXPORT BOOL WINAPI CloseWindow(HWND h) { return ShowWindow(h, SW_MINIMIZE); }
EXPORT BOOL WINAPI IsIconic(HWND h)
{
    wnd_t *w = W(h);
    int32_t info[8];
    return w && w->kwin && SYS2(SYS_WIN_INFO, w->kwin, info) == 2;
}
EXPORT BOOL WINAPI IsZoomed(HWND h) { return FALSE; }
EXPORT BOOL WINAPI SetForegroundWindow(HWND h)
{
    wnd_t *w = top_of(W(h));
    if (w && w->kwin)
        SYS2(SYS_WIN_STATE, w->kwin, RIBOS_SHOW_FOCUS);
    return w != NULL;
}
EXPORT HWND WINAPI GetForegroundWindow(void) { return (HWND)top_of(focus); }
EXPORT HWND WINAPI GetActiveWindow(void) { return (HWND)top_of(focus); }
EXPORT HWND WINAPI SetActiveWindow(HWND h) { HWND old = GetActiveWindow(); SetForegroundWindow(h); return old; }
EXPORT BOOL WINAPI BringWindowToTop(HWND h) { return SetForegroundWindow(h); }
EXPORT BOOL WINAPI FlashWindow(HWND h, BOOL b) { return TRUE; }
EXPORT HWND WINAPI SetCapture(HWND h) { HWND old = (HWND)capture; capture = W(h); return old; }
EXPORT BOOL WINAPI ReleaseCapture(void)
{
    wnd_t *old = capture;
    capture = NULL;
    if (old)
        call(old, WM_CAPTURECHANGED, 0, 0);
    return TRUE;
}
EXPORT HWND WINAPI GetCapture(void) { return (HWND)capture; }
EXPORT HWND WINAPI GetParent(HWND h) { wnd_t *w = W(h); return w ? (HWND)w->parent : NULL; }
EXPORT HWND WINAPI GetAncestor(HWND h, UINT how) { wnd_t *w = W(h); return how == 1 ? (HWND)(w ? w->parent : NULL) : (HWND)top_of(w); }
EXPORT HWND WINAPI SetParent(HWND h, HWND p) { return GetParent(h); }
EXPORT BOOL WINAPI IsChild(HWND p, HWND h)
{
    for (wnd_t *w = W(h); w && is_child(w); w = w->parent)
        if (w->parent == W(p))
            return TRUE;
    return FALSE;
}
EXPORT HWND WINAPI GetDesktopWindow(void) { return (HWND)(uintptr_t)0x10010; }
EXPORT HWND WINAPI GetShellWindow(void) { return GetDesktopWindow(); }
EXPORT HWND WINAPI GetWindow(HWND h, UINT cmd)
{
    wnd_t *w = W(h);
    if (!w)
        return NULL;
    switch (cmd) {
    case 5: return (HWND)w->child;              /* GW_CHILD */
    case 2: return (HWND)w->next;               /* GW_HWNDNEXT */
    case 4: return is_child(w) ? NULL : (HWND)w->parent;   /* GW_OWNER */
    case 0: return is_child(w) ? (HWND)w->parent->child : NULL;  /* GW_HWNDFIRST */
    }
    return NULL;
}
EXPORT HWND WINAPI GetTopWindow(HWND h) { wnd_t *w = W(h); return w ? (HWND)w->child : NULL; }
EXPORT DWORD WINAPI GetWindowThreadProcessId(HWND h, LPDWORD pid)
{
    if (pid)
        *pid = GetCurrentProcessId();
    return GetCurrentThreadId();
}
EXPORT HWND WINAPI FindWindowA(LPCSTR cls, LPCSTR name)
{
    for (int i = 1; i <= MAX_TOPS; i++) {
        wnd_t *w = tops[i];
        if (!w)
            continue;
        if (cls && (uintptr_t)cls >= 0x10000 && w_stricmp(w->cls->name, cls))
            continue;
        if (name && w_stricmp(w->text, name))
            continue;
        return (HWND)w;
    }
    return NULL;
}
EXPORT HWND WINAPI FindWindowW(LPCWSTR cls, LPCWSTR name)
{
    char c[64], n[256];
    return FindWindowA(cls ? wide_name(cls, c, sizeof c) : NULL, name ? (w_to_utf8(name, -1, n, sizeof n), n) : NULL);
}
typedef BOOL (CALLBACK *WNDENUMPROC)(HWND, LPARAM);
EXPORT BOOL WINAPI EnumWindows(WNDENUMPROC fn, LPARAM lp)
{
    for (int i = 1; i <= MAX_TOPS; i++)
        if (tops[i] && !fn((HWND)tops[i], lp))
            break;
    return TRUE;
}
EXPORT BOOL WINAPI EnumChildWindows(HWND h, WNDENUMPROC fn, LPARAM lp)
{
    wnd_t *w = W(h);
    for (wnd_t *c = w ? w->child : NULL; c; c = c->next)
        if (!fn((HWND)c, lp))
            break;
    return TRUE;
}

/* ---- where windows are ----------------------------------------------------------------- */

static void top_client_origin(wnd_t *t, int *x, int *y)
{
    int32_t info[8];
    if (t && t->kwin && SYS2(SYS_WIN_INFO, t->kwin, info) >= 0) {
        *x = info[4];
        *y = info[5];
    } else {
        *x = t && t->want_x != CW_USEDEFAULT ? t->want_x : 0;
        *y = t ? t->want_y : 0;
    }
}

EXPORT BOOL WINAPI GetClientRect(HWND h, LPRECT r)
{
    wnd_t *w = W(h);
    if (!w) {
        if (h == GetDesktopWindow()) {
            int32_t info[8];
            SYS2(SYS_WIN_INFO, 0, info);
            *r = (RECT){ 0, 0, info[0], info[1] };
            return TRUE;
        }
        return FALSE;
    }
    *r = (RECT){ 0, 0, client_w(w), client_h(w) };
    return TRUE;
}

EXPORT BOOL WINAPI GetWindowRect(HWND h, LPRECT r)
{
    wnd_t *w = W(h);
    if (!w)
        return GetClientRect(h, r);
    if (!is_child(w)) {
        int32_t info[8];
        if (w->kwin && SYS2(SYS_WIN_INFO, w->kwin, info) >= 0) {
            *r = (RECT){ info[0], info[1], info[0] + info[2], info[1] + info[3] };
            return TRUE;
        }
        frame_ext();
        BOOL thick = (w->style & WS_THICKFRAME) != 0;
        int x = w->want_x == CW_USEDEFAULT ? 40 : w->want_x, y = w->want_y;
        *r = (RECT){ x, y, x + w->w + (thick ? ext[0] + ext[2] : ext[4] + ext[6]),
                     y + w->h + (thick ? ext[1] + ext[3] : ext[5] + ext[7]) };
        return TRUE;
    }
    int ox, oy, ax, ay;
    top_client_origin(top_of(w), &ox, &oy);
    abs_pos(w, &ax, &ay);
    *r = (RECT){ ox + ax, oy + ay, ox + ax + w->w, oy + ay + w->h };
    return TRUE;
}

EXPORT BOOL WINAPI ClientToScreen(HWND h, LPPOINT p)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    int ox, oy, ax, ay;
    top_client_origin(top_of(w), &ox, &oy);
    abs_pos(w, &ax, &ay);
    p->x += ox + ax + nc_inset(w);
    p->y += oy + ay + nc_inset(w);
    return TRUE;
}

EXPORT BOOL WINAPI ScreenToClient(HWND h, LPPOINT p)
{
    POINT o = { 0, 0 };
    if (!ClientToScreen(h, &o))
        return FALSE;
    p->x -= o.x;
    p->y -= o.y;
    return TRUE;
}

EXPORT int WINAPI MapWindowPoints(HWND from, HWND to, LPPOINT p, UINT n)
{
    POINT a = { 0, 0 }, b = { 0, 0 };
    if (from)
        ClientToScreen(from, &a);
    if (to)
        ClientToScreen(to, &b);
    for (UINT i = 0; i < n; i++) {
        p[i].x += a.x - b.x;
        p[i].y += a.y - b.y;
    }
    return MAKELONG(a.x - b.x, a.y - b.y);
}

EXPORT BOOL WINAPI AdjustWindowRectEx(LPRECT r, DWORD style, BOOL menu, DWORD ex)
{
    frame_ext();
    if (style & WS_CHILD) {
        int in = (ex & WS_EX_CLIENTEDGE) ? 2 : (style & WS_BORDER) ? 1 : 0;
        InflateRect(r, in, in);
        return TRUE;
    }
    BOOL thick = (style & WS_THICKFRAME) != 0;
    r->left -= thick ? ext[0] : ext[4];
    r->top -= (thick ? ext[1] : ext[5]) + (menu ? 20 : 0);
    r->right += thick ? ext[2] : ext[6];
    r->bottom += thick ? ext[3] : ext[7];
    return TRUE;
}
EXPORT BOOL WINAPI AdjustWindowRect(LPRECT r, DWORD style, BOOL menu) { return AdjustWindowRectEx(r, style, menu, 0); }
EXPORT BOOL WINAPI AdjustWindowRectExForDpi(LPRECT r, DWORD s, BOOL m, DWORD e, UINT dpi) { return AdjustWindowRectEx(r, s, m, e); }

EXPORT BOOL WINAPI SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT flags)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    BOOL size = !(flags & SWP_NOSIZE), move = !(flags & SWP_NOMOVE);
    if (is_child(w)) {
        if (move) {
            w->x = x;
            w->y = y;
        }
        if (size && (cx != w->w || cy != w->h)) {
            w->w = cx < 0 ? 0 : cx;
            w->h = cy < 0 ? 0 : cy;
            call(w, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client_w(w), client_h(w)));
        }
        invalidate_tree(w->parent, TRUE);
    } else {
        frame_ext();
        BOOL thick = (w->style & WS_THICKFRAME) != 0;
        int ew = thick ? ext[0] + ext[2] : ext[4] + ext[6], eh = thick ? ext[1] + ext[3] : ext[5] + ext[7];
        int ncw = size ? cx - ew : w->w, nch = size ? cy - eh : w->h;
        if (ncw < 40) ncw = 40;
        if (nch < 10) nch = 10;
        if (move) {
            w->want_x = x;
            w->want_y = y;
        }
        if (w->kwin) {
            SYS5(SYS_WIN_PLACE, w->kwin, move ? x : -1, move ? y : -1, size ? ncw : -1, size ? nch : -1);
            if (size)
                resize_surface(w, ncw, nch);
        } else if (size) {
            w->w = ncw;
            w->h = nch;
        }
        if (size) {
            call(w, WM_SIZE, SIZE_RESTORED, MAKELPARAM(w->w, w->h));
            invalidate_tree(w, TRUE);
        }
        if (move)
            call(w, WM_MOVE, 0, MAKELPARAM(x, y));
    }
    if (flags & SWP_SHOWWINDOW)
        ShowWindow(h, SW_SHOW);
    if (flags & SWP_HIDEWINDOW)
        ShowWindow(h, SW_HIDE);
    return TRUE;
}

EXPORT BOOL WINAPI MoveWindow(HWND h, int x, int y, int cx, int cy, BOOL repaint)
{
    return SetWindowPos(h, NULL, x, y, cx, cy, SWP_NOZORDER);
}

typedef struct { UINT length, flags, showCmd; POINT ptMinPosition, ptMaxPosition; RECT rcNormalPosition; } WINDOWPLACEMENT;
EXPORT BOOL WINAPI GetWindowPlacement(HWND h, WINDOWPLACEMENT *p)
{
    p->showCmd = IsIconic(h) ? SW_SHOWMINIMIZED : SW_SHOWNORMAL;
    GetWindowRect(h, &p->rcNormalPosition);
    return TRUE;
}
EXPORT BOOL WINAPI SetWindowPlacement(HWND h, const WINDOWPLACEMENT *p)
{
    const RECT *r = &p->rcNormalPosition;
    SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
    ShowWindow(h, p->showCmd);
    return TRUE;
}

/* ---- window data ------------------------------------------------------------------------------ */

static void set_text(wnd_t *w, const char *s)
{
    w_strncpy0(w->text, s ? s : "", sizeof w->text);
    if (w->kwin)
        SYS2(SYS_WIN_TITLE, w->kwin, w->text[0] ? w->text : " ");
    w->invalid = TRUE;
}

EXPORT BOOL WINAPI SetWindowTextA(HWND h, LPCSTR s) { return send(W(h), WM_SETTEXT, 0, (LPARAM)s, FALSE) != 0; }
EXPORT BOOL WINAPI SetWindowTextW(HWND h, LPCWSTR s) { return send(W(h), WM_SETTEXT, 0, (LPARAM)s, TRUE) != 0; }
EXPORT int WINAPI GetWindowTextA(HWND h, LPSTR s, int n) { return (int)send(W(h), WM_GETTEXT, n, (LPARAM)s, FALSE); }
EXPORT int WINAPI GetWindowTextW(HWND h, LPWSTR s, int n) { return (int)send(W(h), WM_GETTEXT, n, (LPARAM)s, TRUE); }
EXPORT int WINAPI GetWindowTextLengthA(HWND h) { return (int)send(W(h), WM_GETTEXTLENGTH, 0, 0, FALSE); }
EXPORT int WINAPI GetWindowTextLengthW(HWND h) { return (int)send(W(h), WM_GETTEXTLENGTH, 0, 0, TRUE); }

EXPORT LONG_PTR WINAPI GetWindowLongPtrA(HWND h, int i)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    switch (i) {
    case GWLP_WNDPROC: return (LONG_PTR)w->proc;
    case GWLP_HINSTANCE: return (LONG_PTR)w->inst;
    case GWLP_HWNDPARENT: return (LONG_PTR)w->parent;
    case GWLP_ID: return (LONG_PTR)w->id;
    case GWL_STYLE: return (LONG)(w->style | (w->visible ? WS_VISIBLE : 0));
    case GWL_EXSTYLE: return (LONG)w->exstyle;
    case GWLP_USERDATA: return w->user;
    }
    if (i >= 0 && i + 8 <= w->cls->wnd_extra) {
        LONG_PTR v;
        w_memcpy(&v, w->extra + i, 8);
        return v;
    }
    if (i >= 0 && i + 4 <= w->cls->wnd_extra) {
        LONG v;
        w_memcpy(&v, w->extra + i, 4);
        return v;
    }
    return 0;
}

EXPORT LONG_PTR WINAPI SetWindowLongPtrA(HWND h, int i, LONG_PTR v)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    LONG_PTR old = GetWindowLongPtrA(h, i);
    switch (i) {
    case GWLP_WNDPROC: w->proc = (WNDPROC)v; return old;
    case GWLP_HINSTANCE: w->inst = (HINSTANCE)v; return old;
    case GWLP_ID: w->id = (UINT_PTR)v; return old;
    case GWL_STYLE: w->style = (DWORD)v; w->invalid = TRUE; return old;
    case GWL_EXSTYLE: w->exstyle = (DWORD)v; return old;
    case GWLP_USERDATA: w->user = v; return old;
    }
    if (i >= 0 && i + 8 <= w->cls->wnd_extra)
        w_memcpy(w->extra + i, &v, 8);
    else if (i >= 0 && i + 4 <= w->cls->wnd_extra)
        w_memcpy(w->extra + i, &v, 4);
    return old;
}
EXPORT LONG_PTR WINAPI GetWindowLongPtrW(HWND h, int i) { return GetWindowLongPtrA(h, i); }
EXPORT LONG_PTR WINAPI SetWindowLongPtrW(HWND h, int i, LONG_PTR v) { return SetWindowLongPtrA(h, i, v); }
EXPORT LONG WINAPI GetWindowLongA(HWND h, int i) { return (LONG)GetWindowLongPtrA(h, i); }
EXPORT LONG WINAPI GetWindowLongW(HWND h, int i) { return (LONG)GetWindowLongPtrA(h, i); }
EXPORT LONG WINAPI SetWindowLongA(HWND h, int i, LONG v) { return (LONG)SetWindowLongPtrA(h, i, v); }
EXPORT LONG WINAPI SetWindowLongW(HWND h, int i, LONG v) { return (LONG)SetWindowLongPtrA(h, i, v); }
EXPORT ULONG_PTR WINAPI GetClassLongPtrA(HWND h, int i)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    switch (i) {
    case GCLP_HBRBACKGROUND: return (ULONG_PTR)w->cls->bg;
    case -24: return (ULONG_PTR)w->cls->proc;  /* GCLP_WNDPROC */
    case -26: return w->cls->style;            /* GCL_STYLE */
    case -14: return (ULONG_PTR)w->cls->icon;  /* GCLP_HICON */
    }
    return 0;
}
EXPORT ULONG_PTR WINAPI SetClassLongPtrA(HWND h, int i, LONG_PTR v)
{
    wnd_t *w = W(h);
    if (!w)
        return 0;
    ULONG_PTR old = GetClassLongPtrA(h, i);
    if (i == GCLP_HBRBACKGROUND) w->cls->bg = (HBRUSH)v;
    if (i == -26) w->cls->style = (UINT)v;
    if (i == -14) w->cls->icon = (HICON)v;
    return old;
}
EXPORT ULONG_PTR WINAPI GetClassLongPtrW(HWND h, int i) { return GetClassLongPtrA(h, i); }
EXPORT ULONG_PTR WINAPI SetClassLongPtrW(HWND h, int i, LONG_PTR v) { return SetClassLongPtrA(h, i, v); }
EXPORT DWORD WINAPI GetClassLongA(HWND h, int i) { return (DWORD)GetClassLongPtrA(h, i); }
EXPORT DWORD WINAPI GetClassLongW(HWND h, int i) { return (DWORD)GetClassLongPtrA(h, i); }
EXPORT DWORD WINAPI SetClassLongA(HWND h, int i, LONG v) { return (DWORD)SetClassLongPtrA(h, i, v); }
EXPORT DWORD WINAPI SetClassLongW(HWND h, int i, LONG v) { return (DWORD)SetClassLongPtrA(h, i, v); }

EXPORT BOOL WINAPI SetPropA(HWND h, LPCSTR name, HANDLE v)
{
    wnd_t *w = W(h);
    if (!w)
        return FALSE;
    char n[24];
    if ((uintptr_t)name < 0x10000)
        w_snprintf(n, sizeof n, "#%u", (unsigned)(uintptr_t)name);
    else
        w_strncpy0(n, name, sizeof n);
    int free_i = -1;
    for (int i = 0; i < 6; i++) {
        if (w->props[i].name[0] && !w_stricmp(w->props[i].name, n)) {
            w->props[i].value = v;
            return TRUE;
        }
        if (!w->props[i].name[0] && free_i < 0)
            free_i = i;
    }
    if (free_i < 0)
        return FALSE;
    w_strncpy0(w->props[free_i].name, n, 24);
    w->props[free_i].value = v;
    return TRUE;
}
EXPORT HANDLE WINAPI GetPropA(HWND h, LPCSTR name)
{
    wnd_t *w = W(h);
    char n[24];
    if (!w)
        return NULL;
    if ((uintptr_t)name < 0x10000)
        w_snprintf(n, sizeof n, "#%u", (unsigned)(uintptr_t)name);
    else
        w_strncpy0(n, name, sizeof n);
    for (int i = 0; i < 6; i++)
        if (w->props[i].name[0] && !w_stricmp(w->props[i].name, n))
            return w->props[i].value;
    return NULL;
}
EXPORT HANDLE WINAPI RemovePropA(HWND h, LPCSTR name)
{
    wnd_t *w = W(h);
    HANDLE v = GetPropA(h, name);
    for (int i = 0; w && i < 6; i++)
        if (w->props[i].value == v && v)
            w->props[i].name[0] = 0;
    return v;
}
EXPORT BOOL WINAPI SetPropW(HWND h, LPCWSTR n, HANDLE v) { char a[24]; return SetPropA(h, wide_name(n, a, 24), v); }
EXPORT HANDLE WINAPI GetPropW(HWND h, LPCWSTR n) { char a[24]; return GetPropA(h, wide_name(n, a, 24)); }
EXPORT HANDLE WINAPI RemovePropW(HWND h, LPCWSTR n) { char a[24]; return RemovePropA(h, wide_name(n, a, 24)); }

/* ---- the default window procedure ------------------------------------------------------------ */

static LRESULT defproc(wnd_t *w, UINT msg, WPARAM wp, LPARAM lp, BOOL wide)
{
    if (!w)
        return 0;
    switch (msg) {
    case WM_NCCREATE: {
        const CREATESTRUCTA *cs = (const CREATESTRUCTA *)lp;
        if (cs && cs->lpszName && (uintptr_t)cs->lpszName >= 0x10000) {
            char t[256];
            if (wide)
                w_to_utf8((LPCWSTR)cs->lpszName, -1, t, sizeof t);
            else
                w_strncpy0(t, cs->lpszName, sizeof t);
            set_text(w, t);
        }
        return TRUE;
    }
    case WM_CLOSE:
        DestroyWindow((HWND)w);
        return 0;
    case WM_ERASEBKGND: {
        HBRUSH b = w->cls->bg;
        if (!b)
            return 0;
        RECT r = { 0, 0, client_w(w), client_h(w) };
        RibFillRect((HDC)wp, &r, b, FALSE);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint((HWND)w, &ps);
        EndPaint((HWND)w, &ps);
        return 0;
    }
    case WM_SETTEXT: {
        char t[256];
        if (wide)
            w_to_utf8((LPCWSTR)lp, -1, t, sizeof t);
        else
            w_strncpy0(t, (LPCSTR)lp, sizeof t);
        set_text(w, t);
        return TRUE;
    }
    case WM_GETTEXT:
        if (!wp)
            return 0;
        if (wide)
            return w_from_utf8(w->text, -1, (LPWSTR)lp, (int)wp);
        w_strncpy0((LPSTR)lp, w->text, wp);
        return w_strlen((LPSTR)lp);
    case WM_GETTEXTLENGTH:
        return wide ? w_from_utf8(w->text, -1, NULL, 0) : w_strlen(w->text);
    case WM_SYSCOMMAND:
        switch (wp & 0xFFF0) {
        case 0xF060: post(w, WM_CLOSE, 0, 0); break;           /* SC_CLOSE */
        case 0xF020: ShowWindow((HWND)w, SW_MINIMIZE); break;  /* SC_MINIMIZE */
        case 0xF030: ShowWindow((HWND)w, SW_SHOWMAXIMIZED); break;
        case 0xF120: ShowWindow((HWND)w, SW_RESTORE); break;
        }
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_F4)
            post(top_of(w), WM_CLOSE, 0, 0);
        return 0;
    case WM_NCHITTEST:
        return 1;                           /* HTCLIENT */
    case WM_SETCURSOR:
        return FALSE;
    case WM_SETFONT:
        w->font = (HFONT)wp;
        if (lp)
            w->invalid = TRUE;
        return 0;
    case WM_GETFONT:
        return (LRESULT)w->font;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: case WM_CTLCOLOREDIT: case 0x0134: /* LISTBOX */
        return 0;
    case WM_MOUSEWHEEL:
        if (is_child(w))
            return send(w->parent, msg, wp, lp, wide);
        return 0;
    }
    return 0;
}

EXPORT LRESULT WINAPI DefWindowProcA(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return defproc(W(h), msg, wp, lp, FALSE); }
EXPORT LRESULT WINAPI DefWindowProcW(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return defproc(W(h), msg, wp, lp, TRUE); }
EXPORT LRESULT WINAPI DefDlgProcA(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return defproc(W(h), msg, wp, lp, FALSE); }
EXPORT LRESULT WINAPI DefDlgProcW(HWND h, UINT msg, WPARAM wp, LPARAM lp) { return defproc(W(h), msg, wp, lp, TRUE); }

/* ---- dialog items -------------------------------------------------------------------------------- */

static wnd_t *find_id(wnd_t *w, UINT_PTR id)
{
    for (wnd_t *c = w ? w->child : NULL; c; c = c->next) {
        if (c->id == id)
            return c;
        wnd_t *d = find_id(c, id);
        if (d)
            return d;
    }
    return NULL;
}
EXPORT HWND WINAPI GetDlgItem(HWND h, int id) { return (HWND)find_id(W(h), (UINT_PTR)id); }
EXPORT int WINAPI GetDlgCtrlID(HWND h) { wnd_t *w = W(h); return w ? (int)w->id : 0; }
EXPORT LRESULT WINAPI SendDlgItemMessageA(HWND h, int id, UINT m, WPARAM wp, LPARAM lp) { return SendMessageA(GetDlgItem(h, id), m, wp, lp); }
EXPORT LRESULT WINAPI SendDlgItemMessageW(HWND h, int id, UINT m, WPARAM wp, LPARAM lp) { return SendMessageW(GetDlgItem(h, id), m, wp, lp); }
EXPORT BOOL WINAPI SetDlgItemTextA(HWND h, int id, LPCSTR s) { return SetWindowTextA(GetDlgItem(h, id), s); }
EXPORT BOOL WINAPI SetDlgItemTextW(HWND h, int id, LPCWSTR s) { return SetWindowTextW(GetDlgItem(h, id), s); }
EXPORT UINT WINAPI GetDlgItemTextA(HWND h, int id, LPSTR s, int n) { return GetWindowTextA(GetDlgItem(h, id), s, n); }
EXPORT UINT WINAPI GetDlgItemTextW(HWND h, int id, LPWSTR s, int n) { return GetWindowTextW(GetDlgItem(h, id), s, n); }
EXPORT BOOL WINAPI SetDlgItemInt(HWND h, int id, UINT v, BOOL sign)
{
    char b[24];
    w_snprintf(b, sizeof b, sign ? "%d" : "%u", v);
    return SetDlgItemTextA(h, id, b);
}
EXPORT UINT WINAPI GetDlgItemInt(HWND h, int id, BOOL *ok, BOOL sign)
{
    char b[32];
    GetDlgItemTextA(h, id, b, sizeof b);
    int i = 0, neg = 0;
    long long v = 0;
    while (b[i] == ' ')
        i++;
    if (sign && b[i] == '-')
        neg = 1, i++;
    BOOL any = FALSE;
    for (; b[i] >= '0' && b[i] <= '9'; i++, any = TRUE)
        v = v * 10 + (b[i] - '0');
    if (ok)
        *ok = any && !b[i];
    return (UINT)(neg ? -v : v);
}
EXPORT BOOL WINAPI CheckDlgButton(HWND h, int id, UINT c) { SendMessageA(GetDlgItem(h, id), BM_SETCHECK, c, 0); return TRUE; }
EXPORT UINT WINAPI IsDlgButtonChecked(HWND h, int id) { return (UINT)SendMessageA(GetDlgItem(h, id), BM_GETCHECK, 0, 0); }
EXPORT BOOL WINAPI CheckRadioButton(HWND h, int first, int last, int check)
{
    for (int i = first; i <= last; i++)
        CheckDlgButton(h, i, i == check);
    return TRUE;
}
EXPORT HWND WINAPI GetNextDlgTabItem(HWND d, HWND c, BOOL prev) { wnd_t *w = W(c); return w && w->next ? (HWND)w->next : NULL; }

/* ---- the built-in controls --------------------------------------------------------------------- */

static HFONT ctl_font(wnd_t *w)
{
    return w->font ? w->font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

static void fill(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    HBRUSH br = CreateSolidBrush(c);
    RECT rc = { l, t, r, b };
    RibFillRect(dc, &rc, br, FALSE);
    DeleteObject(br);
}

static void frame_rect(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    HBRUSH br = CreateSolidBrush(c);
    RECT rc = { l, t, r, b };
    RibFillRect(dc, &rc, br, TRUE);
    DeleteObject(br);
}


/* a parent's colours for a control: WM_CTLCOLOR* */
static HBRUSH ctl_brush(wnd_t *w, HDC dc, UINT msg)
{
    SetTextColor(dc, w->enabled ? RGB(0, 0, 0) : RGB(0x6D, 0x6D, 0x6D));
    SetBkColor(dc, RGB(0xF0, 0xF0, 0xF0));
    if (w->parent) {
        HBRUSH b = (HBRUSH)send(w->parent, msg, (WPARAM)dc, (LPARAM)w, w->parent->unicode);
        if (b)
            return b;
    }
    return NULL;
}

static void paint_label(HDC dc, const char *s, RECT *r, UINT fmt)
{
    char buf[256];
    int n = 0;
    for (int i = 0; s[i] && n < 255; i++) {            /* "&File": the & marks a shortcut */
        if (s[i] == '&' && s[i + 1] != '&')
            continue;
        if (s[i] == '&')
            i++;
        buf[n++] = s[i];
    }
    buf[n] = 0;
    DrawTextA(dc, buf, n, r, fmt | DT_NOPREFIX);
}

static void click(wnd_t *w)
{
    int type = w->style & BS_TYPEMASK;
    if (type == BS_AUTOCHECKBOX)
        w->checked = !w->checked;
    else if (type == BS_AUTO3STATE)
        w->checked = (w->checked + 1) % 3;
    else if (type == BS_AUTORADIOBUTTON && w->parent) {
        for (wnd_t *c = w->parent->child; c; c = c->next)
            if (c != w && c->cls == w->cls && (c->style & BS_TYPEMASK) == BS_AUTORADIOBUTTON && c->checked) {
                c->checked = 0;
                c->invalid = TRUE;
            }
        w->checked = 1;
    }
    w->invalid = TRUE;
    if (w->parent)
        send(w->parent, WM_COMMAND, MAKEWPARAM(w->id, BN_CLICKED), (LPARAM)w, w->parent->unicode);
}

static LRESULT CALLBACK button_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    int type = w->style & BS_TYPEMASK;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (!dc)
            return 0;
        HBRUSH bg = ctl_brush(w, dc, WM_CTLCOLORBTN);
        RECT r = { 0, 0, w->w, w->h };
        SelectObject(dc, ctl_font(w));
        SetBkMode(dc, TRANSPARENT);
        COLORREF text = w->enabled ? RGB(0, 0, 0) : RGB(0x83, 0x83, 0x83);
        if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || type == BS_OWNERDRAW) {
            if (bg)
                RibFillRect(dc, &r, bg, FALSE);
            else
                fill(dc, 0, 0, w->w, w->h, w->parent && w->parent->cls->bg ? RGB(0xF0, 0xF0, 0xF0) : RGB(0xF0, 0xF0, 0xF0));
            BOOL down = (w->state & 1) && (w->state & 2), over = (w->state & 2) != 0;
            /* Windows 10's flat button: grey, blue when the pointer is on it, an accent border when default */
            COLORREF face = !w->enabled ? RGB(0xCC, 0xCC, 0xCC) : down ? RGB(0xCC, 0xE4, 0xF7) :
                            over ? RGB(0xE5, 0xF1, 0xFB) : RGB(0xE1, 0xE1, 0xE1);
            COLORREF border = !w->enabled ? RGB(0xBF, 0xBF, 0xBF) : down ? RGB(0x00, 0x54, 0x99) :
                              over || type == BS_DEFPUSHBUTTON || w == focus ? RGB(0x00, 0x78, 0xD7) : RGB(0xAD, 0xAD, 0xAD);
            fill(dc, 0, 0, w->w, w->h, face);
            frame_rect(dc, 0, 0, w->w, w->h, border);
            if ((type == BS_DEFPUSHBUTTON || w == focus) && w->enabled && !down)
                frame_rect(dc, 1, 1, w->w - 1, w->h - 1, border);
            SetTextColor(dc, text);
            paint_label(dc, w->text, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (type == BS_GROUPBOX) {
            if (bg)
                RibFillRect(dc, &r, bg, FALSE);
            frame_rect(dc, 0, 7, w->w, w->h, RGB(0xDC, 0xDC, 0xDC));
            SIZE sz;
            GetTextExtentPoint32A(dc, w->text, w_strlen(w->text), &sz);
            if (w->text[0]) {
                fill(dc, 6, 0, 10 + sz.cx, 16, bg ? RGB(0xF0, 0xF0, 0xF0) : RGB(0xF0, 0xF0, 0xF0));
                SetTextColor(dc, RGB(0, 0, 0));
                TextOutA(dc, 8, -1, w->text, w_strlen(w->text));
            }
        } else {                            /* check boxes and radio buttons */
            if (bg)
                RibFillRect(dc, &r, bg, FALSE);
            else
                fill(dc, 0, 0, w->w, w->h, RGB(0xF0, 0xF0, 0xF0));
            BOOL radio = type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON;
            int by = (w->h - 13) / 2;
            COLORREF edge = (w->state & 2) ? RGB(0x3C, 0x7F, 0xB1) : RGB(0x8E, 0x8F, 0x8F);
            if (radio) {
                HPEN pen = CreatePen(PS_SOLID, 1, edge);
                HBRUSH br = CreateSolidBrush(RGB(0xF4, 0xF4, 0xF4));
                HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, br);
                Ellipse(dc, 0, by, 13, by + 13);
                SelectObject(dc, op);
                SelectObject(dc, ob);
                DeleteObject(pen);
                DeleteObject(br);
                if (w->checked) {
                    HBRUSH dot = CreateSolidBrush(RGB(0x22, 0x22, 0x22));
                    HPEN np = CreatePen(PS_NULL, 1, 0);
                    op = SelectObject(dc, np);
                    ob = SelectObject(dc, dot);
                    Ellipse(dc, 3, by + 3, 10, by + 10);
                    SelectObject(dc, op);
                    SelectObject(dc, ob);
                    DeleteObject(dot);
                    DeleteObject(np);
                }
            } else {
                BOOL on = w->checked != 0;
                fill(dc, 0, by, 13, by + 13, on ? RGB(0x00, 0x78, 0xD7) : RGB(0xFF, 0xFF, 0xFF));
                frame_rect(dc, 0, by, 13, by + 13, on ? RGB(0x00, 0x78, 0xD7) : (w->state & 2) ? RGB(0x00, 0x78, 0xD7) : RGB(0x33, 0x33, 0x33));
                if (w->checked == 1) {
                    HPEN pen = CreatePen(PS_SOLID, 2, RGB(0xFF, 0xFF, 0xFF));
                    HGDIOBJ op = SelectObject(dc, pen);
                    MoveToEx(dc, 3, by + 6, NULL);
                    LineTo(dc, 5, by + 9);
                    LineTo(dc, 10, by + 3);
                    SelectObject(dc, op);
                    DeleteObject(pen);
                } else if (w->checked == 2) {
                    fill(dc, 3, by + 3, 10, by + 10, RGB(0xFF, 0xFF, 0xFF));
                }
            }
            RECT tr = { 18, 0, w->w, w->h };
            SetTextColor(dc, text);
            paint_label(dc, w->text, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        if (type == BS_GROUPBOX)
            return 0;
        w->state |= 3;
        SetCapture(h);
        SetFocus(h);
        w->invalid = TRUE;
        return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        BOOL in = x >= 0 && y >= 0 && x < w->w && y < w->h;
        int st = (w->state & 1) | (in ? 2 : 0);
        if (st != w->state) {
            w->state = st;
            w->invalid = TRUE;
        }
        return 0;
    }
    case WM_USER + 0x7F00:                  /* the mouse left */
        if (w->state & 2) {
            w->state &= ~2;
            w->invalid = TRUE;
        }
        return 0;
    case WM_LBUTTONUP: {
        BOOL was = (w->state & 3) == 3;
        w->state &= ~1;
        if (capture == w)
            ReleaseCapture();
        w->invalid = TRUE;
        if (was)
            click(w);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_SPACE || wp == VK_RETURN)
            click(w);
        return 0;
    case BM_GETCHECK:
        return w->checked;
    case BM_SETCHECK:
        w->checked = (int)wp;
        w->invalid = TRUE;
        return 0;
    case BM_CLICK:
        click(w);
        return 0;
    case 0x00F4:                            /* BM_SETSTYLE */
        w->style = (w->style & ~0xFFFF) | (wp & 0xFFFF);
        w->invalid = TRUE;
        return 0;
    case WM_SETTEXT:
        defproc(w, msg, wp, lp, FALSE);
        if (w->parent)
            w->parent->invalid = TRUE;
        return TRUE;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

static LRESULT CALLBACK static_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (!dc)
            return 0;
        HBRUSH bg = ctl_brush(w, dc, WM_CTLCOLORSTATIC);
        RECT r = { 0, 0, client_w(w), client_h(w) };
        if (bg)
            RibFillRect(dc, &r, bg, FALSE);
        else
            fill(dc, r.left, r.top, r.right, r.bottom, RGB(0xF0, 0xF0, 0xF0));
        int ss = w->style & 0x1F;
        if (ss == 0x10) {                   /* SS_ETCHEDHORZ */
            fill(dc, 0, 0, w->w, 1, RGB(0xA0, 0xA0, 0xA0));
            fill(dc, 0, 1, w->w, 2, RGB(0xFF, 0xFF, 0xFF));
        } else if (ss <= 2 || ss == 0xB || ss == 0xC) {
            SelectObject(dc, ctl_font(w));
            SetBkMode(dc, TRANSPARENT);
            UINT fmt = (ss == 1 ? DT_CENTER : ss == 2 ? DT_RIGHT : DT_LEFT) | (ss == 0xC ? DT_SINGLELINE : DT_WORDBREAK);
            if (w->style & 0x200)           /* SS_CENTERIMAGE */
                fmt |= DT_SINGLELINE | DT_VCENTER;
            if (w->style & 0x80)            /* SS_NOPREFIX */
                DrawTextA(dc, w->text, -1, &r, fmt | DT_NOPREFIX);
            else
                paint_label(dc, w->text, &r, fmt);
        }
        if (w->style & SS_SUNKEN)
            frame_rect(dc, 0, 0, w->w, w->h, RGB(0xA0, 0xA0, 0xA0));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTEXT:
        defproc(w, msg, wp, lp, FALSE);
        return TRUE;
    case WM_LBUTTONDOWN:
        if ((w->style & 0x100) && w->parent)    /* SS_NOTIFY */
            send(w->parent, WM_COMMAND, MAKEWPARAM(w->id, 0), (LPARAM)w, w->parent->unicode);
        return 0;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

/* ---- EDIT ------------------------------------------------------------------------------------ */

static BOOL edit_grow(wnd_t *w, int need)
{
    if (need + 1 <= w->ecap)
        return TRUE;
    int cap = w->ecap ? w->ecap : 64;
    while (cap < need + 1)
        cap *= 2;
    if (cap > 1 << 20)
        return FALSE;
    char *t = HeapReAlloc(GetProcessHeap(), 0, w->etext, cap);
    if (!t && !w->etext)
        t = HeapAlloc(GetProcessHeap(), 0, cap);
    if (!t)
        return FALSE;
    w->etext = t;
    w->ecap = cap;
    return TRUE;
}

static void edit_set(wnd_t *w, const char *s)
{
    int n = s ? w_strlen(s) : 0;
    if (!edit_grow(w, n))
        return;
    w_memcpy(w->etext, s ? s : "", n);
    w->etext[n] = 0;
    w->elen = n;
    w->caret = w->anchor = n;
    w->scroll = w->vscroll = 0;
    w->invalid = TRUE;
}

static void edit_changed(wnd_t *w)
{
    w->invalid = TRUE;
    if (w->parent)
        send(w->parent, WM_COMMAND, MAKEWPARAM(w->id, EN_CHANGE), (LPARAM)w, w->parent->unicode);
}

static void edit_delete_sel(wnd_t *w)
{
    int a = w->anchor < w->caret ? w->anchor : w->caret, b = w->anchor < w->caret ? w->caret : w->anchor;
    if (a == b)
        return;
    w_memcpy(w->etext + a, w->etext + b, w->elen - b + 1);
    w->elen -= b - a;
    w->caret = w->anchor = a;
}

static void edit_insert(wnd_t *w, const char *s, int n)
{
    if (w->style & ES_READONLY)
        return;
    edit_delete_sel(w);
    if (!edit_grow(w, w->elen + n))
        return;
    for (int i = w->elen; i >= w->caret; i--)
        w->etext[i + n] = w->etext[i];
    w_memcpy(w->etext + w->caret, s, n);
    w->elen += n;
    w->caret += n;
    w->anchor = w->caret;
}

/* lines of a multi-line edit: the start of line k */
static int line_start(wnd_t *w, int k)
{
    int i = 0;
    while (k > 0 && i < w->elen) {
        if (w->etext[i] == '\n')
            k--;
        i++;
    }
    return i;
}
static int line_of(wnd_t *w, int pos, int *col)
{
    int line = 0, start = 0;
    for (int i = 0; i < pos && i < w->elen; i++)
        if (w->etext[i] == '\n')
            line++, start = i + 1;
    if (col)
        *col = pos - start;
    return line;
}
static int line_end(wnd_t *w, int start)
{
    int i = start;
    while (i < w->elen && w->etext[i] != '\n' && w->etext[i] != '\r')
        i++;
    return i;
}

static int text_px(HDC dc, const char *s, int n, BOOL password)
{
    if (password) {
        SIZE sz;
        GetTextExtentPoint32A(dc, "*", 1, &sz);
        return sz.cx * n;
    }
    SIZE sz;
    GetTextExtentPoint32A(dc, s, n, &sz);
    return sz.cx;
}

static int pos_at(wnd_t *w, HDC dc, int start, int end, int x, BOOL password)
{
    int best = start, bestd = 1 << 30;
    for (int i = start; i <= end; i++) {
        int px = text_px(dc, w->etext + start, i - start, password);
        int d = px > x ? px - x : x - px;
        if (d < bestd)
            bestd = d, best = i;
    }
    return best;
}

static LRESULT CALLBACK edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    BOOL multi = (w->style & ES_MULTILINE) != 0, password = (w->style & ES_PASSWORD) != 0;
    switch (msg) {
    case WM_NCCREATE:
        if (!w->style || !(w->exstyle & WS_EX_CLIENTEDGE))
            ;
        defproc(w, msg, wp, lp, FALSE);
        edit_set(w, w->text);
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (!dc)
            return 0;
        SetTextColor(dc, w->enabled ? RGB(0, 0, 0) : RGB(0x6D, 0x6D, 0x6D));
        SetBkColor(dc, RGB(255, 255, 255));
        HBRUSH bg = w->parent ? (HBRUSH)send(w->parent, (w->style & ES_READONLY) ? WM_CTLCOLORSTATIC : WM_CTLCOLOREDIT,
                                             (WPARAM)dc, (LPARAM)w, w->parent->unicode) : NULL;
        RECT r = { 0, 0, client_w(w), client_h(w) };
        if (bg)
            RibFillRect(dc, &r, bg, FALSE);
        else
            fill(dc, 0, 0, r.right, r.bottom, w->enabled && !(w->style & ES_READONLY) ? RGB(255, 255, 255) : RGB(0xF0, 0xF0, 0xF0));
        SelectObject(dc, ctl_font(w));
        SetBkMode(dc, TRANSPARENT);
        TEXTMETRICA tm;
        GetTextMetricsA(dc, &tm);
        int lh = tm.tmHeight, a = w->anchor < w->caret ? w->anchor : w->caret, b = w->anchor < w->caret ? w->caret : w->anchor;
        int nlines = multi ? line_of(w, w->elen, NULL) + 1 : 1;
        int visible = r.bottom / (lh ? lh : 16);
        int cline = multi ? line_of(w, w->caret, NULL) : 0;
        if (cline < w->vscroll) w->vscroll = cline;
        if (cline >= w->vscroll + visible) w->vscroll = cline - visible + 1;
        if (w->vscroll < 0) w->vscroll = 0;
        int y = multi ? 1 : (r.bottom - lh) / 2;
        for (int k = w->vscroll; k < nlines && y < r.bottom; k++, y += lh) {
            int s = multi ? line_start(w, k) : 0, e = multi ? line_end(w, s) : w->elen;
            int x = 2 - (multi ? 0 : w->scroll);
            if (!multi) {                   /* keep the caret in view */
                int cx = text_px(dc, w->etext, w->caret, password);
                if (cx - w->scroll > r.right - 6) w->scroll = cx - (r.right - 6);
                if (cx - w->scroll < 0) w->scroll = cx;
                x = 2 - w->scroll;
            }
            /* the selection */
            int sa = a > s ? a : s, sb = b < e ? b : e;
            if (sa < sb && w == focus) {
                int x0 = x + text_px(dc, w->etext + s, sa - s, password), x1 = x + text_px(dc, w->etext + s, sb - s, password);
                fill(dc, x0, y, x1, y + lh, RGB(0x33, 0x99, 0xFF));
            }
            if (password) {
                char stars[256];
                int n = e - s < 255 ? e - s : 255;
                w_memset(stars, '*', n);
                TextOutA(dc, x, y, stars, n);
            } else {
                TextOutA(dc, x, y, w->etext + s, e - s);
            }
            if (sa < sb && w == focus) {
                SetTextColor(dc, RGB(255, 255, 255));
                int x0 = x + text_px(dc, w->etext + s, sa - s, password);
                if (!password)
                    TextOutA(dc, x0, y, w->etext + sa, sb - sa);
                SetTextColor(dc, RGB(0, 0, 0));
            }
            if (w == focus && w->caret >= s && w->caret <= e && (multi ? line_of(w, w->caret, NULL) == k : TRUE)) {
                int cx = x + text_px(dc, w->etext + s, w->caret - s, password);
                fill(dc, cx, y, cx + 1, y + lh, RGB(0, 0, 0));
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTEXT:
        edit_set(w, (LPCSTR)lp);
        edit_changed(w);
        return TRUE;
    case WM_GETTEXT:
        if (!wp)
            return 0;
        w_strncpy0((LPSTR)lp, w->etext ? w->etext : "", wp);
        return w_strlen((LPSTR)lp);
    case WM_GETTEXTLENGTH:
        return w->elen;
    case WM_SETFOCUS: case WM_KILLFOCUS:
        w->invalid = TRUE;
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        SetFocus(h);
        SetCapture(h);
        HDC dc = GetDC(h);
        SelectObject(dc, ctl_font(w));
        TEXTMETRICA tm;
        GetTextMetricsA(dc, &tm);
        int x = GET_X_LPARAM(lp) - 2, y = GET_Y_LPARAM(lp);
        int s = 0, e = w->elen;
        if (multi) {
            int k = w->vscroll + (y - 1) / (tm.tmHeight ? tm.tmHeight : 16);
            int nl = line_of(w, w->elen, NULL);
            if (k > nl) k = nl;
            if (k < 0) k = 0;
            s = line_start(w, k);
            e = line_end(w, s);
        } else {
            x += w->scroll;
        }
        w->caret = pos_at(w, dc, s, e, x, password);
        if (!(wp & MK_SHIFT))
            w->anchor = w->caret;
        if (msg == WM_LBUTTONDBLCLK) {      /* a word */
            int a = w->caret, b = w->caret;
            while (a > s && w->etext[a - 1] != ' ')
                a--;
            while (b < e && w->etext[b] != ' ')
                b++;
            w->anchor = a;
            w->caret = b;
        }
        ReleaseDC(h, dc);
        w->invalid = TRUE;
        return 0;
    }
    case WM_MOUSEMOVE:
        if (capture == w && (wp & MK_LBUTTON)) {
            WPARAM keep = MK_SHIFT;
            int anchor = w->anchor;
            edit_proc(h, WM_LBUTTONDOWN, keep, lp);
            w->anchor = anchor;
        }
        return 0;
    case WM_LBUTTONUP:
        if (capture == w)
            ReleaseCapture();
        return 0;
    case WM_CHAR: {
        if (w->style & ES_READONLY)
            return 0;
        if (wp == 1) {                      /* Ctrl+A */
            w->anchor = 0;
            w->caret = w->elen;
            w->invalid = TRUE;
            return 0;
        }
        if (wp == 3 || wp == 24) {          /* Ctrl+C, Ctrl+X */
            int a = w->anchor < w->caret ? w->anchor : w->caret, b = w->anchor < w->caret ? w->caret : w->anchor;
            if (b > a && !password)
                SYS3(SYS_CLIPBOARD, w->etext + a, b - a, 1);
            if (wp == 24 && b > a) {
                edit_delete_sel(w);
                edit_changed(w);
            }
            return 0;
        }
        if (wp == 22) {                     /* Ctrl+V */
            int n = (int)SYS3(SYS_CLIPBOARD, NULL, 0, 0);
            if (n > 0) {
                char *t = HeapAlloc(GetProcessHeap(), 0, n + 1);
                if (t) {
                    SYS3(SYS_CLIPBOARD, t, n, 0);
                    if (!multi)
                        for (int i = 0; i < n; i++)
                            if (t[i] == '\n' || t[i] == '\r')
                                n = i;
                    edit_insert(w, t, n);
                    HeapFree(GetProcessHeap(), 0, t);
                    edit_changed(w);
                }
            }
            return 0;
        }
        if (wp == 8) {
            if (w->anchor == w->caret && w->caret > 0) {
                w->anchor = w->caret - 1;
                if (w->anchor > 0 && w->etext[w->anchor] == '\n' && w->etext[w->anchor - 1] == '\r')
                    w->anchor--;
            }
            edit_delete_sel(w);
            edit_changed(w);
            return 0;
        }
        if (wp == 13) {
            if (multi) {
                edit_insert(w, "\r\n", 2);
                edit_changed(w);
            } else if (w->parent) {
                /* Enter in a single-line field: like a dialog's default button */
                wnd_t *top = top_of(w);
                for (wnd_t *c = top->child; c; c = c->next)
                    if (c->cls == find_class("BUTTON") && (c->style & BS_TYPEMASK) == BS_DEFPUSHBUTTON) {
                        click(c);
                        break;
                    }
            }
            return 0;
        }
        if (wp < 32 || wp == 127)
            return 0;
        if ((w->style & ES_NUMBER) && (wp < '0' || wp > '9'))
            return 0;
        char c[4];
        WCHAR wc = (WCHAR)wp;
        int n = w_to_utf8(&wc, 1, c, sizeof c);
        edit_insert(w, c, n);
        edit_changed(w);
        return 0;
    }
    case WM_KEYDOWN: {
        BOOL shift = (key_mods & RIBOS_MOD_SHIFT) != 0;
        int col, line = line_of(w, w->caret, &col);
        switch (wp) {
        case VK_LEFT:
            if (w->caret > 0) w->caret--;
            if (w->caret > 0 && w->etext[w->caret] == '\n' && w->etext[w->caret - 1] == '\r') w->caret--;
            break;
        case VK_RIGHT:
            if (w->caret < w->elen) w->caret++;
            if (w->caret < w->elen && w->etext[w->caret - 1] == '\r' && w->etext[w->caret] == '\n') w->caret++;
            break;
        case VK_HOME: w->caret = multi ? line_start(w, line) : 0; break;
        case VK_END: w->caret = multi ? line_end(w, line_start(w, line)) : w->elen; break;
        case VK_UP: case VK_DOWN:
            if (multi) {
                int nl = wp == VK_UP ? line - 1 : line + 1;
                if (nl >= 0 && nl <= line_of(w, w->elen, NULL)) {
                    int s = line_start(w, nl), e = line_end(w, s);
                    w->caret = s + col < e ? s + col : e;
                }
            }
            break;
        case VK_DELETE:
            if (w->style & ES_READONLY)
                return 0;
            if (w->anchor == w->caret && w->caret < w->elen) {
                w->anchor = w->caret + 1;
                if (w->etext[w->caret] == '\r' && w->anchor < w->elen && w->etext[w->anchor] == '\n')
                    w->anchor++;
            }
            edit_delete_sel(w);
            edit_changed(w);
            return 0;
        default:
            return 0;
        }
        if (!shift)
            w->anchor = w->caret;
        w->invalid = TRUE;
        return 0;
    }
    case EM_GETSEL: {
        int a = w->anchor < w->caret ? w->anchor : w->caret, b = w->anchor < w->caret ? w->caret : w->anchor;
        if (wp) *(DWORD *)wp = a;
        if (lp) *(DWORD *)lp = b;
        return MAKELONG(a, b);
    }
    case EM_SETSEL: {
        int a = (int)(INT_PTR)wp, b = (int)lp;
        if (a < 0) { w->anchor = w->caret; w->invalid = TRUE; return 0; }
        if (b < 0 || b > w->elen) b = w->elen;
        if (a > w->elen) a = w->elen;
        w->anchor = a;
        w->caret = b;
        w->invalid = TRUE;
        return 0;
    }
    case EM_REPLACESEL: {
        const char *s = (const char *)lp;
        BOOL ro = (w->style & ES_READONLY) != 0;
        w->style &= ~ES_READONLY;
        edit_insert(w, s, w_strlen(s));
        if (ro)
            w->style |= ES_READONLY;
        edit_changed(w);
        return 0;
    }
    case EM_SETREADONLY:
        if (wp) w->style |= ES_READONLY; else w->style &= ~ES_READONLY;
        w->invalid = TRUE;
        return TRUE;
    case EM_LIMITTEXT: case 0x00C9: /* EM_LINEFROMCHAR */
        return msg == EM_LIMITTEXT ? 0 : line_of(w, wp == (WPARAM)-1 ? w->caret : (int)wp, NULL);
    case 0x00BA:                            /* EM_GETLINECOUNT */
        return line_of(w, w->elen, NULL) + 1;
    case 0x00BB:                            /* EM_LINEINDEX */
        return line_start(w, wp == (WPARAM)-1 ? line_of(w, w->caret, NULL) : (int)wp);
    case 0x00B6:                            /* EM_LINESCROLL */
        w->vscroll += (int)lp;
        w->invalid = TRUE;
        return TRUE;
    case 0x00B7:                            /* EM_SCROLLCARET */
        w->invalid = TRUE;
        return TRUE;
    case 0x00B8: return 0;                  /* EM_GETMODIFY */
    case 0x00CC:                            /* EM_SETPASSWORDCHAR */
        if (wp) w->style |= ES_PASSWORD; else w->style &= ~ES_PASSWORD;
        w->invalid = TRUE;
        return 0;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

/* ---- LISTBOX ----------------------------------------------------------------------------------- */

#define LB_ADDSTRING 0x0180
#define LB_INSERTSTRING 0x0181
#define LB_DELETESTRING 0x0182
#define LB_RESETCONTENT 0x0184
#define LB_SETCURSEL 0x0186
#define LB_GETCURSEL 0x0188
#define LB_GETTEXT 0x0189
#define LB_GETTEXTLEN 0x018A
#define LB_GETCOUNT 0x018B
#define LB_FINDSTRING 0x018F
#define LB_GETITEMDATA 0x0199
#define LB_SETITEMDATA 0x019A
#define LB_FINDSTRINGEXACT 0x01A2
#define LB_SETTOPINDEX 0x0197
#define LB_GETTOPINDEX 0x018E

static void lb_notify(wnd_t *w, int code)
{
    if ((w->style & 1) && w->parent)        /* LBS_NOTIFY */
        send(w->parent, WM_COMMAND, MAKEWPARAM(w->id, code), (LPARAM)w, w->parent->unicode);
}

static LRESULT CALLBACK listbox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    const int row = 16;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (!dc)
            return 0;
        int cw = client_w(w), ch = client_h(w);
        fill(dc, 0, 0, cw, ch, RGB(255, 255, 255));
        SelectObject(dc, ctl_font(w));
        SetBkMode(dc, TRANSPARENT);
        int visible = ch / row;
        if (w->sel >= 0 && w->sel < w->top) w->top = w->sel;
        if (w->sel >= w->top + visible) w->top = w->sel - visible + 1;
        if (w->top < 0) w->top = 0;
        for (int i = w->top, y = 0; i < w->nitems && y < ch; i++, y += row) {
            BOOL sel = i == w->sel;
            if (sel)
                fill(dc, 0, y, cw, y + row, w == focus ? RGB(0x33, 0x99, 0xFF) : RGB(0xF0, 0xF0, 0xF0));
            SetTextColor(dc, sel && w == focus ? RGB(255, 255, 255) : RGB(0, 0, 0));
            const char *s = w->items[i] + sizeof(LPARAM);
            TextOutA(dc, 3, y, s, w_strlen(s));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS:
        w->invalid = TRUE;
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        SetFocus(h);
        int i = w->top + GET_Y_LPARAM(lp) / row;
        if (i < w->nitems && i != w->sel) {
            w->sel = i;
            w->invalid = TRUE;
            lb_notify(w, 1);                /* LBN_SELCHANGE */
        }
        if (msg == WM_LBUTTONDBLCLK && i < w->nitems)
            lb_notify(w, 2);                /* LBN_DBLCLK */
        return 0;
    }
    case WM_KEYDOWN: {
        int s = w->sel;
        if (wp == VK_UP && s > 0) s--;
        else if (wp == VK_DOWN && s + 1 < w->nitems) s++;
        else if (wp == VK_HOME) s = 0;
        else if (wp == VK_END) s = w->nitems - 1;
        if (s != w->sel) {
            w->sel = s;
            w->invalid = TRUE;
            lb_notify(w, 1);
        }
        return 0;
    }
    case LB_ADDSTRING: case LB_INSERTSTRING: {
        const char *s = (const char *)lp;
        int n = w_strlen(s);
        char *item = alloc(sizeof(LPARAM) + n + 1);
        char **items = HeapReAlloc(GetProcessHeap(), 0, w->items, (w->nitems + 1) * sizeof(char *));
        if (!items && !w->items)
            items = alloc((w->nitems + 1) * sizeof(char *));
        if (!item || !items)
            return -2;                      /* LB_ERRSPACE */
        w->items = items;
        w_memcpy(item + sizeof(LPARAM), s, n + 1);
        int at = w->nitems;
        if (msg == LB_ADDSTRING && (w->style & 2)) {     /* LBS_SORT */
            at = 0;
            while (at < w->nitems && w_stricmp(w->items[at] + sizeof(LPARAM), s) <= 0)
                at++;
        } else if (msg == LB_INSERTSTRING && (int)(INT_PTR)wp >= 0 && (int)wp < w->nitems) {
            at = (int)wp;
        }
        for (int i = w->nitems; i > at; i--)
            w->items[i] = w->items[i - 1];
        w->items[at] = item;
        w->nitems++;
        w->invalid = TRUE;
        return at;
    }
    case LB_DELETESTRING: {
        int i = (int)wp;
        if (i < 0 || i >= w->nitems)
            return -1;
        release(w->items[i]);
        for (; i + 1 < w->nitems; i++)
            w->items[i] = w->items[i + 1];
        w->nitems--;
        if (w->sel >= w->nitems)
            w->sel = w->nitems - 1;
        w->invalid = TRUE;
        return w->nitems;
    }
    case LB_RESETCONTENT:
        for (int i = 0; i < w->nitems; i++)
            release(w->items[i]);
        w->nitems = 0;
        w->sel = -1;
        w->top = 0;
        w->invalid = TRUE;
        return 0;
    case LB_SETCURSEL:
        w->sel = (int)(INT_PTR)wp < w->nitems ? (int)(INT_PTR)wp : -1;
        w->invalid = TRUE;
        return w->sel;
    case LB_GETCURSEL:
        return w->sel;
    case LB_GETCOUNT:
        return w->nitems;
    case LB_GETTEXT:
        if ((int)wp < 0 || (int)wp >= w->nitems)
            return -1;
        w_strncpy0((char *)lp, w->items[wp] + sizeof(LPARAM), 1024);
        return w_strlen((char *)lp);
    case LB_GETTEXTLEN:
        return (int)wp >= 0 && (int)wp < w->nitems ? w_strlen(w->items[wp] + sizeof(LPARAM)) : -1;
    case LB_GETITEMDATA:
        if ((int)wp < 0 || (int)wp >= w->nitems)
            return -1;
        return *(LPARAM *)w->items[wp];
    case LB_SETITEMDATA:
        if ((int)wp < 0 || (int)wp >= w->nitems)
            return -1;
        *(LPARAM *)w->items[wp] = lp;
        return 0;
    case LB_FINDSTRING: case LB_FINDSTRINGEXACT: {
        const char *s = (const char *)lp;
        int n = w_strlen(s);
        for (int k = 0; k < w->nitems; k++) {
            int i = ((int)(INT_PTR)wp + 1 + k) % (w->nitems ? w->nitems : 1);
            const char *t = w->items[i] + sizeof(LPARAM);
            char pre[256];
            w_strncpy0(pre, t, n + 1 < 256 ? n + 1 : 256);
            if (msg == LB_FINDSTRINGEXACT ? !w_stricmp(t, s) : !w_stricmp(pre, s))
                return i;
        }
        return -1;
    }
    case LB_SETTOPINDEX:
        w->top = (int)wp;
        w->invalid = TRUE;
        return 0;
    case LB_GETTOPINDEX:
        return w->top;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

/* ---- COMBOBOX: a box showing the chosen item; clicking it drops the list down
 * as a RibOS popup menu. The items live as in a list box. -------------------------- */

#define CB_ADDSTRING 0x0143
#define CB_DELETESTRING 0x0144
#define CB_GETCOUNT 0x0146
#define CB_GETCURSEL 0x0147
#define CB_GETLBTEXT 0x0148
#define CB_GETLBTEXTLEN 0x0149
#define CB_INSERTSTRING 0x014A
#define CB_RESETCONTENT 0x014B
#define CB_FINDSTRING 0x014C
#define CB_SETCURSEL 0x014E
#define CB_SHOWDROPDOWN 0x014F
#define CB_GETITEMDATA 0x0150
#define CB_SETITEMDATA 0x0151
#define CB_GETDROPPEDSTATE 0x0157
#define CB_FINDSTRINGEXACT 0x0158

static void cb_notify(wnd_t *w, int code)
{
    if (w->parent)
        send(w->parent, WM_COMMAND, MAKEWPARAM(w->id, code), (LPARAM)w, w->parent->unicode);
}

static void cb_drop(wnd_t *w)
{
    if (!w->nitems)
        return;
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < w->nitems; i++)
        AppendMenuA(m, i == w->sel ? MF_STRING | MF_CHECKED : MF_STRING, i + 1, w->items[i] + sizeof(LPARAM));
    POINT p = { 0, client_h(w) };
    ClientToScreen((HWND)w, &p);
    cb_notify(w, 7);                                /* CBN_DROPDOWN */
    int id = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, (HWND)w, NULL);
    DestroyMenu(m);
    cb_notify(w, 8);                                /* CBN_CLOSEUP */
    if (id > 0 && id - 1 != w->sel) {
        w->sel = id - 1;
        w->invalid = TRUE;
        cb_notify(w, 9);                            /* CBN_SELENDOK */
        cb_notify(w, 1);                            /* CBN_SELCHANGE */
    }
}

static LRESULT CALLBACK combobox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    wnd_t *w = W(h);
    static const UINT map[][2] = {
        { CB_ADDSTRING, LB_ADDSTRING }, { CB_DELETESTRING, LB_DELETESTRING }, { CB_GETCOUNT, LB_GETCOUNT },
        { CB_GETCURSEL, LB_GETCURSEL }, { CB_GETLBTEXT, LB_GETTEXT }, { CB_GETLBTEXTLEN, LB_GETTEXTLEN },
        { CB_INSERTSTRING, LB_INSERTSTRING }, { CB_RESETCONTENT, LB_RESETCONTENT }, { CB_FINDSTRING, LB_FINDSTRING },
        { CB_SETCURSEL, LB_SETCURSEL }, { CB_GETITEMDATA, LB_GETITEMDATA }, { CB_SETITEMDATA, LB_SETITEMDATA },
        { CB_FINDSTRINGEXACT, LB_FINDSTRINGEXACT },
    };
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
        if (msg == map[i][0]) {
            /* the list box code reads bit 2 as LBS_SORT, which CBS_DROPDOWNLIST also has: sort only for CBS_SORT */
            DWORD style = w->style;
            w->style = (style & ~3u) | ((style & 0x100) ? 2 : 0);
            LRESULT r = listbox_proc(h, map[i][1], wp, lp);
            w->style = style;
            return r;
        }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (!dc)
            return 0;
        int cw = client_w(w), ch = client_h(w);
        BOOL f = w == focus;
        fill(dc, 0, 0, cw, ch, w->enabled ? RGB(255, 255, 255) : RGB(0xF0, 0xF0, 0xF0));
        frame_rect(dc, 0, 0, cw, ch, f ? RGB(0x00, 0x78, 0xD7) : RGB(0x7A, 0x7A, 0x7A));
        SelectObject(dc, ctl_font(w));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, w->enabled ? RGB(0, 0, 0) : RGB(0x83, 0x83, 0x83));
        if (w->sel >= 0 && w->sel < w->nitems) {
            const char *t = w->items[w->sel] + sizeof(LPARAM);
            TextOutA(dc, 4, (ch - 16) / 2, t, w_strlen(t));
        }
        int ax = cw - 12, ay = ch / 2 - 2;          /* the arrow */
        for (int k = 0; k < 4; k++)
            fill(dc, ax - 3 + k, ay + k, ax + 4 - k, ay + k + 1, RGB(0x33, 0x33, 0x33));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS:
        w->invalid = TRUE;
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        SetFocus(h);
        cb_drop(w);
        return 0;
    case CB_SHOWDROPDOWN:
        if (wp)
            cb_drop(w);
        return TRUE;
    case CB_GETDROPPEDSTATE:
        return FALSE;
    case WM_KEYDOWN: {
        int s0 = w->sel;
        if (wp == VK_DOWN && w->sel + 1 < w->nitems) w->sel++;
        else if (wp == VK_UP && w->sel > 0) w->sel--;
        else if (wp == VK_F4 || wp == VK_SPACE) cb_drop(w);
        if (w->sel != s0) {
            w->invalid = TRUE;
            cb_notify(w, 1);
        }
        return 0;
    }
    case WM_GETTEXT:
        if (w->sel < 0 || w->sel >= w->nitems) {
            if (wp)
                ((char *)lp)[0] = 0;
            return 0;
        }
        w_strncpy0((char *)lp, w->items[w->sel] + sizeof(LPARAM), (int)wp);
        return w_strlen((char *)lp);
    case WM_GETTEXTLENGTH:
        return w->sel >= 0 && w->sel < w->nitems ? w_strlen(w->items[w->sel] + sizeof(LPARAM)) : 0;
    }
    return defproc(w, msg, wp, lp, FALSE);
}

/* ---- message boxes ------------------------------------------------------------------------------ */

EXPORT int WINAPI MessageBoxA(HWND h, LPCSTR text, LPCSTR caption, UINT type)
{
    flush();
    char t[64], m[512];
    w_strncpy0(t, caption ? caption : "Error", sizeof t);
    w_strncpy0(m, text ? text : "", sizeof m);
    int r = (int)SYS3(SYS_MSGBOX, t, m, type & 0xFF);
    return r ? r : IDOK;
}
EXPORT int WINAPI MessageBoxW(HWND h, LPCWSTR text, LPCWSTR caption, UINT type)
{
    char t[64], m[512];
    w_to_utf8(caption ? caption : L"Error", -1, t, sizeof t);
    w_to_utf8(text ? text : L"", -1, m, sizeof m);
    return MessageBoxA(h, m, t, type);
}
EXPORT int WINAPI MessageBoxExA(HWND h, LPCSTR t, LPCSTR c, UINT type, WORD lang) { return MessageBoxA(h, t, c, type); }
EXPORT int WINAPI MessageBoxExW(HWND h, LPCWSTR t, LPCWSTR c, UINT type, WORD lang) { return MessageBoxW(h, t, c, type); }
EXPORT BOOL WINAPI MessageBeep(UINT type)
{
    /* a high note for information, a low one for errors */
    return Beep(type == MB_ICONHAND ? 330 : type == MB_ICONQUESTION ? 660 : 880, 120);
}

/* ---- drawing helpers ------------------------------------------------------------------------------ */

EXPORT int WINAPI FillRect(HDC dc, const RECT *r, HBRUSH b) { RibFillRect(dc, r, b, FALSE); return 1; }
EXPORT int WINAPI FrameRect(HDC dc, const RECT *r, HBRUSH b) { RibFillRect(dc, r, b, TRUE); return 1; }
EXPORT BOOL WINAPI InvertRect(HDC dc, const RECT *r) { return PatBlt(dc, r->left, r->top, r->right - r->left, r->bottom - r->top, DSTINVERT); }
EXPORT BOOL WINAPI DrawFocusRect(HDC dc, const RECT *r)
{
    for (int x = r->left; x < r->right; x += 2) {
        SetPixel(dc, x, r->top, 0);
        SetPixel(dc, x, r->bottom - 1, 0);
    }
    for (int y = r->top; y < r->bottom; y += 2) {
        SetPixel(dc, r->left, y, 0);
        SetPixel(dc, r->right - 1, y, 0);
    }
    return TRUE;
}
EXPORT BOOL WINAPI DrawEdge(HDC dc, LPRECT r, UINT edge, UINT flags)
{
    BOOL raised = (edge & 5) != 0;
    COLORREF lt = raised ? RGB(255, 255, 255) : RGB(0xA0, 0xA0, 0xA0), dk = raised ? RGB(0xA0, 0xA0, 0xA0) : RGB(255, 255, 255);
    fill(dc, r->left, r->top, r->right, r->top + 1, lt);
    fill(dc, r->left, r->top, r->left + 1, r->bottom, lt);
    fill(dc, r->left, r->bottom - 1, r->right, r->bottom, dk);
    fill(dc, r->right - 1, r->top, r->right, r->bottom, dk);
    return TRUE;
}

static int draw_text(HDC dc, const char *s, int n, LPRECT r, UINT fmt)
{
    if (n < 0)
        n = w_strlen(s);
    char buf[2048];
    int k = 0;
    for (int i = 0; i < n && k < 2047; i++) {
        if (!(fmt & DT_NOPREFIX) && s[i] == '&') {
            if (i + 1 < n && s[i + 1] == '&')
                buf[k++] = '&', i++;
            continue;
        }
        if (s[i] == '\t' && (fmt & DT_EXPANDTABS)) {
            for (int t = 0; t < 4 && k < 2047; t++)
                buf[k++] = ' ';
            continue;
        }
        buf[k++] = s[i];
    }
    buf[k] = 0;
    TEXTMETRICA tm;
    GetTextMetricsA(dc, &tm);
    int lh = tm.tmHeight, width = r->right - r->left;
    /* break into lines */
    int starts[128], lens[128], nl = 0, pos = 0, maxw = 0;
    while (pos <= k && nl < 128) {
        int end = pos;
        if (fmt & DT_SINGLELINE) {
            end = k;
        } else {
            while (end < k && buf[end] != '\n' && buf[end] != '\r')
                end++;
            if (fmt & DT_WORDBREAK) {
                SIZE sz;
                GetTextExtentPoint32A(dc, buf + pos, end - pos, &sz);
                if (sz.cx > width) {
                    int last_space = -1, e = pos;
                    while (e < end) {
                        GetTextExtentPoint32A(dc, buf + pos, e - pos + 1, &sz);
                        if (sz.cx > width)
                            break;
                        if (buf[e] == ' ')
                            last_space = e;
                        e++;
                    }
                    end = last_space > pos ? last_space : (e > pos ? e : pos + 1);
                }
            }
        }
        starts[nl] = pos;
        lens[nl] = end - pos;
        SIZE sz;
        GetTextExtentPoint32A(dc, buf + pos, end - pos, &sz);
        if (sz.cx > maxw)
            maxw = sz.cx;
        nl++;
        if (end >= k)
            break;
        pos = end;
        if (buf[pos] == '\r' && pos + 1 < k && buf[pos + 1] == '\n')
            pos += 2;
        else if (buf[pos] == '\r' || buf[pos] == '\n' || buf[pos] == ' ')
            pos++;
    }
    int total = nl * lh;
    if (fmt & DT_CALCRECT) {
        r->right = r->left + ((fmt & DT_SINGLELINE) || !(fmt & DT_WORDBREAK) ? maxw : (maxw < width ? maxw : width));
        r->bottom = r->top + total;
        return total;
    }
    int y = r->top;
    if (fmt & DT_SINGLELINE) {
        if (fmt & DT_VCENTER) y = r->top + (r->bottom - r->top - lh) / 2;
        else if (fmt & DT_BOTTOM) y = r->bottom - lh;
    }
    UINT oldalign = SetTextAlign(dc, TA_LEFT | TA_TOP);
    for (int i = 0; i < nl; i++, y += lh) {
        SIZE sz;
        GetTextExtentPoint32A(dc, buf + starts[i], lens[i], &sz);
        int x = r->left;
        if (fmt & DT_CENTER) x = r->left + (width - sz.cx) / 2;
        else if (fmt & DT_RIGHT) x = r->right - sz.cx;
        if (fmt & DT_NOCLIP)
            TextOutA(dc, x, y, buf + starts[i], lens[i]);
        else
            ExtTextOutA(dc, x, y, 4, r, buf + starts[i], lens[i], NULL);   /* ETO_CLIPPED */
    }
    SetTextAlign(dc, oldalign);
    return total;
}

EXPORT int WINAPI DrawTextA(HDC dc, LPCSTR s, int n, LPRECT r, UINT fmt) { return draw_text(dc, s, n, r, fmt); }
EXPORT int WINAPI DrawTextW(HDC dc, LPCWSTR s, int n, LPRECT r, UINT fmt)
{
    char buf[2048];
    int k = w_to_utf8(s, n, buf, sizeof buf);
    return draw_text(dc, buf, k, r, fmt);
}
EXPORT int WINAPI DrawTextExA(HDC dc, LPSTR s, int n, LPRECT r, UINT fmt, void *p) { return draw_text(dc, s, n, r, fmt); }
EXPORT int WINAPI DrawTextExW(HDC dc, LPWSTR s, int n, LPRECT r, UINT fmt, void *p) { return DrawTextW(dc, s, n, r, fmt); }

EXPORT BOOL WINAPI SetRect(LPRECT r, int l, int t, int ri, int b) { *r = (RECT){ l, t, ri, b }; return TRUE; }
EXPORT BOOL WINAPI SetRectEmpty(LPRECT r) { *r = (RECT){ 0, 0, 0, 0 }; return TRUE; }
EXPORT BOOL WINAPI CopyRect(LPRECT d, const RECT *s) { *d = *s; return TRUE; }
EXPORT BOOL WINAPI InflateRect(LPRECT r, int dx, int dy) { r->left -= dx; r->right += dx; r->top -= dy; r->bottom += dy; return TRUE; }
EXPORT BOOL WINAPI OffsetRect(LPRECT r, int dx, int dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; return TRUE; }
EXPORT BOOL WINAPI PtInRect(const RECT *r, POINT p) { return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom; }
EXPORT BOOL WINAPI IsRectEmpty(const RECT *r) { return r->right <= r->left || r->bottom <= r->top; }
EXPORT BOOL WINAPI EqualRect(const RECT *a, const RECT *b)
{
    return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}
EXPORT BOOL WINAPI IntersectRect(LPRECT d, const RECT *a, const RECT *b)
{
    RECT r = { a->left > b->left ? a->left : b->left, a->top > b->top ? a->top : b->top,
               a->right < b->right ? a->right : b->right, a->bottom < b->bottom ? a->bottom : b->bottom };
    if (IsRectEmpty(&r)) {
        SetRectEmpty(d);
        return FALSE;
    }
    *d = r;
    return TRUE;
}
EXPORT BOOL WINAPI UnionRect(LPRECT d, const RECT *a, const RECT *b)
{
    if (IsRectEmpty(a)) { *d = *b; return !IsRectEmpty(b); }
    if (IsRectEmpty(b)) { *d = *a; return TRUE; }
    *d = (RECT){ a->left < b->left ? a->left : b->left, a->top < b->top ? a->top : b->top,
                 a->right > b->right ? a->right : b->right, a->bottom > b->bottom ? a->bottom : b->bottom };
    return TRUE;
}
EXPORT BOOL WINAPI SubtractRect(LPRECT d, const RECT *a, const RECT *b) { *d = *a; return TRUE; }

/* ---- the system ---------------------------------------------------------------------------------- */

static const COLORREF sys_colors[31] = {
    RGB(0xC8, 0xC8, 0xC8), RGB(0x00, 0x00, 0x00), RGB(0x99, 0xB4, 0xD1), RGB(0xBF, 0xCD, 0xDB), RGB(0xF0, 0xF0, 0xF0),
    RGB(0xFF, 0xFF, 0xFF), RGB(0x64, 0x64, 0x64), RGB(0x00, 0x00, 0x00), RGB(0x00, 0x00, 0x00), RGB(0x00, 0x00, 0x00),
    RGB(0xB4, 0xB4, 0xB4), RGB(0xF4, 0xF7, 0xFC), RGB(0xAB, 0xAB, 0xAB), RGB(0x33, 0x99, 0xFF), RGB(0xFF, 0xFF, 0xFF),
    RGB(0xF0, 0xF0, 0xF0), RGB(0xA0, 0xA0, 0xA0), RGB(0x6D, 0x6D, 0x6D), RGB(0x00, 0x00, 0x00), RGB(0x43, 0x4E, 0x54),
    RGB(0xFF, 0xFF, 0xFF), RGB(0x69, 0x69, 0x69), RGB(0xE3, 0xE3, 0xE3), RGB(0x00, 0x00, 0x00), RGB(0xFF, 0xFF, 0xE1),
    RGB(0x00, 0x00, 0x00), RGB(0x00, 0x66, 0xCC), RGB(0xB9, 0xD1, 0xEA), RGB(0xD7, 0xE4, 0xF2), RGB(0x33, 0x99, 0xFF),
    RGB(0xF0, 0xF0, 0xF0),
};
EXPORT DWORD WINAPI GetSysColor(int i) { return i >= 0 && i < 31 ? sys_colors[i] : 0; }
EXPORT HBRUSH WINAPI GetSysColorBrush(int i)
{
    static HBRUSH brushes[31];
    if (i < 0 || i >= 31)
        return NULL;
    if (!brushes[i])
        brushes[i] = CreateSolidBrush(sys_colors[i]);
    return brushes[i];
}
EXPORT BOOL WINAPI SetSysColors(int n, const INT *e, const COLORREF *v) { return TRUE; }

EXPORT int WINAPI GetSystemMetrics(int i)
{
    int32_t info[8];
    SYS2(SYS_WIN_INFO, 0, info);
    frame_ext();
    switch (i) {
    case SM_CXSCREEN: case 78: return info[0];          /* SM_CXVIRTUALSCREEN */
    case SM_CYSCREEN: case 79: return info[1];
    case SM_CXFULLSCREEN: return info[4];
    case SM_CYFULLSCREEN: return info[5] - (ext[1] - ext[3]);
    case SM_CXMAXIMIZED: return info[4] + ext[0] + ext[2];
    case SM_CYMAXIMIZED: return info[5] + ext[3] * 2;
    case SM_CXVSCROLL: case SM_CYHSCROLL: case 9: case 10: case 20: case 21: return 17;
    case SM_CYCAPTION: return ext[1] - ext[3];
    case SM_CXBORDER: case SM_CYBORDER: return 1;
    case SM_CXDLGFRAME: case SM_CYDLGFRAME: return ext[4];
    case SM_CXFRAME: case SM_CYFRAME: return ext[0];
    case SM_CXICON: case SM_CYICON: case SM_CXCURSOR: case SM_CYCURSOR: return 32;
    case SM_CXSMICON: case SM_CYSMICON: return 16;
    case SM_CYMENU: return 20;
    case SM_CXMIN: return 136;
    case SM_CYMIN: return ext[1] + ext[3];
    case 19: return 1;                                  /* SM_MOUSEPRESENT */
    case 36: case 37: return 4;                         /* SM_CXDOUBLECLK */
    case 45: case 46: return 2;                         /* SM_CXEDGE */
    case 43: return 3;                                  /* SM_CMOUSEBUTTONS */
    case SM_CMONITORS: return 1;
    case 75: return 1;                                  /* SM_MOUSEWHEELPRESENT */
    case 76: case 77: return 0;
    case 0x1000: return 0;                              /* SM_REMOTESESSION */
    }
    return 0;
}
EXPORT int WINAPI GetSystemMetricsForDpi(int i, UINT dpi) { return GetSystemMetrics(i); }

EXPORT BOOL WINAPI SystemParametersInfoA(UINT a, UINT b, PVOID p, UINT c)
{
    if (a == SPI_GETWORKAREA && p) {
        int32_t info[8];
        SYS2(SYS_WIN_INFO, 0, info);
        *(RECT *)p = (RECT){ info[2], info[3], info[2] + info[4], info[3] + info[5] };
        return TRUE;
    }
    if (a == 0x0029 && p) {                 /* SPI_GETNONCLIENTMETRICS */
        w_memset((char *)p + 4, 0, b > 4 ? b - 4 : 0);
        return TRUE;
    }
    if (a == 0x0068 && p) { *(UINT *)p = 3; return TRUE; }      /* SPI_GETWHEELSCROLLLINES */
    if (a == 0x0016 && p) { *(BOOL *)p = FALSE; return TRUE; }  /* SPI_GETKEYBOARDDELAY */
    return FALSE;
}
EXPORT BOOL WINAPI SystemParametersInfoW(UINT a, UINT b, PVOID p, UINT c) { return SystemParametersInfoA(a, b, p, c); }

typedef struct { DWORD cbSize; RECT rcMonitor, rcWork; DWORD dwFlags; } MONITORINFO;
EXPORT HMONITOR WINAPI MonitorFromWindow(HWND h, DWORD f) { return (HMONITOR)(uintptr_t)0x4D4F4E; }
EXPORT HMONITOR WINAPI MonitorFromPoint(POINT p, DWORD f) { return (HMONITOR)(uintptr_t)0x4D4F4E; }
EXPORT HMONITOR WINAPI MonitorFromRect(const RECT *r, DWORD f) { return (HMONITOR)(uintptr_t)0x4D4F4E; }
EXPORT BOOL WINAPI GetMonitorInfoA(HMONITOR m, MONITORINFO *mi)
{
    int32_t info[8];
    SYS2(SYS_WIN_INFO, 0, info);
    mi->rcMonitor = (RECT){ 0, 0, info[0], info[1] };
    mi->rcWork = (RECT){ info[2], info[3], info[2] + info[4], info[3] + info[5] };
    mi->dwFlags = 1;
    return TRUE;
}
EXPORT BOOL WINAPI GetMonitorInfoW(HMONITOR m, MONITORINFO *mi) { return GetMonitorInfoA(m, mi); }
EXPORT BOOL WINAPI SetProcessDPIAware(void) { return TRUE; }
EXPORT BOOL WINAPI IsProcessDPIAware(void) { return TRUE; }
EXPORT UINT WINAPI GetDpiForWindow(HWND h) { return 96; }
EXPORT UINT WINAPI GetDpiForSystem(void) { return 96; }
EXPORT BOOL WINAPI SetProcessDpiAwarenessContext(HANDLE c) { return TRUE; }

EXPORT BOOL WINAPI GetCursorPos(LPPOINT p)
{
    int32_t info[8];
    SYS2(SYS_WIN_INFO, 0, info);
    p->x = info[6];
    p->y = info[7];
    return TRUE;
}
EXPORT BOOL WINAPI GetPhysicalCursorPos(LPPOINT p) { return GetCursorPos(p); }
EXPORT BOOL WINAPI SetCursorPos(int x, int y) { return FALSE; }
EXPORT BOOL WINAPI ClipCursor(const RECT *r) { return TRUE; }
EXPORT HCURSOR WINAPI LoadCursorA(HINSTANCE i, LPCSTR n) { return (HCURSOR)(uintptr_t)(0x10000 + ((uintptr_t)n & 0xFFFF)); }
EXPORT HCURSOR WINAPI LoadCursorW(HINSTANCE i, LPCWSTR n) { return LoadCursorA(i, (LPCSTR)n); }
EXPORT HICON WINAPI LoadIconA(HINSTANCE i, LPCSTR n) { return (HICON)(uintptr_t)(0x20000 + ((uintptr_t)n & 0xFFFF)); }
EXPORT HICON WINAPI LoadIconW(HINSTANCE i, LPCWSTR n) { return LoadIconA(i, (LPCSTR)n); }
EXPORT HANDLE WINAPI LoadImageA(HINSTANCE i, LPCSTR n, UINT type, int cx, int cy, UINT f)
{
    return type == 0 ? NULL : (HANDLE)(uintptr_t)(0x20000 + ((uintptr_t)n & 0xFFFF));   /* icons and cursors */
}
EXPORT HANDLE WINAPI LoadImageW(HINSTANCE i, LPCWSTR n, UINT type, int cx, int cy, UINT f) { return LoadImageA(i, (LPCSTR)n, type, cx, cy, f); }
EXPORT BOOL WINAPI DestroyIcon(HICON i) { return TRUE; }
EXPORT BOOL WINAPI DestroyCursor(HCURSOR c) { return TRUE; }
EXPORT BOOL WINAPI DrawIcon(HDC dc, int x, int y, HICON i) { return TRUE; }
EXPORT BOOL WINAPI DrawIconEx(HDC dc, int x, int y, HICON i, int cx, int cy, UINT s, HBRUSH b, UINT f) { return TRUE; }
static HCURSOR cursor;
EXPORT HCURSOR WINAPI SetCursor(HCURSOR c) { HCURSOR o = cursor; cursor = c; return o; }
EXPORT HCURSOR WINAPI GetCursor(void) { return cursor; }
static int cursor_count;
EXPORT int WINAPI ShowCursor(BOOL show) { return show ? ++cursor_count : --cursor_count; }
typedef struct { DWORD cbSize, dwFlags; HWND hwndTrack; DWORD dwHoverTime; } TRACKMOUSEEVENT;
EXPORT BOOL WINAPI TrackMouseEvent(TRACKMOUSEEVENT *t)
{
    wnd_t *w = W(t->hwndTrack);
    if (w && (t->dwFlags & 2))              /* TME_LEAVE */
        w->tracking = !(t->dwFlags & 0x80000000);
    return TRUE;
}
EXPORT BOOL WINAPI CreateCaret(HWND h, HBITMAP b, int w, int hh) { return TRUE; }
EXPORT BOOL WINAPI DestroyCaret(void) { return TRUE; }
EXPORT BOOL WINAPI ShowCaret(HWND h) { return TRUE; }
EXPORT BOOL WINAPI HideCaret(HWND h) { return TRUE; }
EXPORT BOOL WINAPI SetCaretPos(int x, int y) { return TRUE; }
EXPORT UINT WINAPI GetCaretBlinkTime(void) { return 530; }
EXPORT UINT WINAPI GetDoubleClickTime(void) { return 500; }
EXPORT BOOL WINAPI SwapMouseButton(BOOL s) { return FALSE; }

/* scroll bars: remembered, not drawn */
typedef struct { UINT cbSize, fMask; int nMin, nMax; UINT nPage; int nPos, nTrackPos; } SCROLLINFO;
static SCROLLINFO scroll_info[2];
EXPORT int WINAPI SetScrollInfo(HWND h, int bar, const SCROLLINFO *si, BOOL redraw)
{
    SCROLLINFO *s = &scroll_info[bar & 1];
    if (si->fMask & 1) { s->nMin = si->nMin; s->nMax = si->nMax; }
    if (si->fMask & 2) s->nPage = si->nPage;
    if (si->fMask & 4) s->nPos = si->nPos;
    return s->nPos;
}
EXPORT BOOL WINAPI GetScrollInfo(HWND h, int bar, SCROLLINFO *si)
{
    SCROLLINFO *s = &scroll_info[bar & 1];
    if (si->fMask & 1) { si->nMin = s->nMin; si->nMax = s->nMax; }
    if (si->fMask & 2) si->nPage = s->nPage;
    if (si->fMask & 4) si->nPos = s->nPos;
    if (si->fMask & 0x10) si->nTrackPos = s->nPos;
    return TRUE;
}
EXPORT int WINAPI SetScrollPos(HWND h, int bar, int pos, BOOL r) { int o = scroll_info[bar & 1].nPos; scroll_info[bar & 1].nPos = pos; return o; }
EXPORT int WINAPI GetScrollPos(HWND h, int bar) { return scroll_info[bar & 1].nPos; }
EXPORT BOOL WINAPI SetScrollRange(HWND h, int bar, int a, int b, BOOL r) { scroll_info[bar & 1].nMin = a; scroll_info[bar & 1].nMax = b; return TRUE; }
EXPORT BOOL WINAPI GetScrollRange(HWND h, int bar, LPINT a, LPINT b) { *a = scroll_info[bar & 1].nMin; *b = scroll_info[bar & 1].nMax; return TRUE; }
EXPORT BOOL WINAPI ShowScrollBar(HWND h, int bar, BOOL show) { return TRUE; }
EXPORT BOOL WINAPI EnableScrollBar(HWND h, UINT bar, UINT arrows) { return TRUE; }
EXPORT BOOL WINAPI ScrollWindow(HWND h, int dx, int dy, const RECT *r, const RECT *c) { InvalidateRect(h, NULL, TRUE); return TRUE; }
EXPORT int WINAPI ScrollWindowEx(HWND h, int dx, int dy, const RECT *r, const RECT *c, HRGN g, LPRECT u, UINT f)
{
    InvalidateRect(h, NULL, TRUE);
    return 2;
}

/* menus: RibOS does not show menus of Windows programs yet; these keep programs going */
EXPORT HMENU WINAPI GetSystemMenu(HWND h, BOOL r) { return (HMENU)(uintptr_t)0x5359534D; }

/* the clipboard (text) */
static char *clip_set;
EXPORT BOOL WINAPI OpenClipboard(HWND h) { return TRUE; }
EXPORT BOOL WINAPI CloseClipboard(void) { return TRUE; }
EXPORT BOOL WINAPI EmptyClipboard(void) { SYS3(SYS_CLIPBOARD, "", 0, 1); return TRUE; }
EXPORT HANDLE WINAPI SetClipboardData(UINT fmt, HANDLE h)
{
    if (!h)
        return NULL;
    if (fmt == CF_TEXT || fmt == 7)
        SYS3(SYS_CLIPBOARD, h, w_strlen(h), 1);
    else if (fmt == CF_UNICODETEXT) {
        int n = w_to_utf8(h, -1, NULL, 0);
        char *t = HeapAlloc(GetProcessHeap(), 0, n + 1);
        if (t) {
            w_to_utf8(h, -1, t, n + 1);
            SYS3(SYS_CLIPBOARD, t, n, 1);
            HeapFree(GetProcessHeap(), 0, t);
        }
    }
    return h;
}
EXPORT HANDLE WINAPI GetClipboardData(UINT fmt)
{
    int n = (int)SYS3(SYS_CLIPBOARD, NULL, 0, 0);
    if (n < 0)
        return NULL;
    char *t = GlobalAlloc(GMEM_ZEROINIT, n + 1);
    if (!t)
        return NULL;
    SYS3(SYS_CLIPBOARD, t, n, 0);
    if (fmt == CF_UNICODETEXT) {
        WCHAR *u = GlobalAlloc(GMEM_ZEROINIT, (n + 1) * 2);
        if (u)
            w_from_utf8(t, n, u, n + 1);
        GlobalFree(t);
        t = (char *)u;
    }
    release(clip_set);
    clip_set = t;
    return t;
}
EXPORT BOOL WINAPI IsClipboardFormatAvailable(UINT fmt)
{
    return (fmt == CF_TEXT || fmt == CF_UNICODETEXT || fmt == 7) && SYS3(SYS_CLIPBOARD, NULL, 0, 0) > 0;
}

/* text */
EXPORT int WINAPIV wsprintfA(LPSTR buf, LPCSTR fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(buf, 1024, fmt, ap);
    va_end(ap);
    return r;
}
EXPORT int WINAPI wvsprintfA(LPSTR buf, LPCSTR fmt, va_list ap) { return w_vsnprintf(buf, 1024, fmt, ap); }

typedef struct { WCHAR *out; int n, used; } wbuf_t;
static void wbuf_out(void *ctx, const char *s, int n)
{
    wbuf_t *b = ctx;
    WCHAR tmp[256];
    while (n > 0) {
        int k = n > 200 ? 200 : n;
        int m = w_from_utf8(s, k, tmp, 256);
        for (int i = 0; i < m && b->used < b->n - 1; i++)
            b->out[b->used++] = tmp[i];
        s += k;
        n -= k;
    }
}
EXPORT int WINAPI wvsprintfW(LPWSTR buf, LPCWSTR fmt, va_list ap)
{
    char f[1024];
    w_to_utf8(fmt, -1, f, sizeof f);
    wbuf_t b = { buf, 1024, 0 };
    w_format(wbuf_out, &b, f, ap, 1);
    buf[b.used] = 0;
    return b.used;
}
EXPORT int WINAPIV wsprintfW(LPWSTR buf, LPCWSTR fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = wvsprintfW(buf, fmt, ap);
    va_end(ap);
    return r;
}

EXPORT LPSTR WINAPI CharUpperA(LPSTR s)
{
    if ((uintptr_t)s < 0x10000)
        return (LPSTR)(uintptr_t)w_toupper((int)(uintptr_t)s);
    for (char *p = s; *p; p++)
        *p = (char)w_toupper((unsigned char)*p);
    return s;
}
EXPORT LPSTR WINAPI CharLowerA(LPSTR s)
{
    if ((uintptr_t)s < 0x10000)
        return (LPSTR)(uintptr_t)w_tolower((int)(uintptr_t)s);
    for (char *p = s; *p; p++)
        *p = (char)w_tolower((unsigned char)*p);
    return s;
}
EXPORT LPWSTR WINAPI CharUpperW(LPWSTR s)
{
    if ((uintptr_t)s < 0x10000)
        return (LPWSTR)(uintptr_t)w_toupper((int)(uintptr_t)s);
    for (WCHAR *p = s; *p; p++)
        *p = (WCHAR)w_toupper(*p);
    return s;
}
EXPORT LPWSTR WINAPI CharLowerW(LPWSTR s)
{
    if ((uintptr_t)s < 0x10000)
        return (LPWSTR)(uintptr_t)w_tolower((int)(uintptr_t)s);
    for (WCHAR *p = s; *p; p++)
        *p = (WCHAR)w_tolower(*p);
    return s;
}
EXPORT DWORD WINAPI CharUpperBuffA(LPSTR s, DWORD n) { for (DWORD i = 0; i < n; i++) s[i] = (char)w_toupper((unsigned char)s[i]); return n; }
EXPORT DWORD WINAPI CharLowerBuffA(LPSTR s, DWORD n) { for (DWORD i = 0; i < n; i++) s[i] = (char)w_tolower((unsigned char)s[i]); return n; }
EXPORT LPSTR WINAPI CharNextA(LPCSTR s) { return (LPSTR)(*s ? s + 1 : s); }
EXPORT LPSTR WINAPI CharPrevA(LPCSTR start, LPCSTR s) { return (LPSTR)(s > start ? s - 1 : s); }
EXPORT LPWSTR WINAPI CharNextW(LPCWSTR s) { return (LPWSTR)(*s ? s + 1 : s); }
EXPORT BOOL WINAPI IsCharAlphaA(CHAR c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
EXPORT BOOL WINAPI IsCharAlphaNumericA(CHAR c) { return IsCharAlphaA(c) || (c >= '0' && c <= '9'); }
EXPORT BOOL WINAPI IsCharUpperA(CHAR c) { return c >= 'A' && c <= 'Z'; }
EXPORT BOOL WINAPI IsCharLowerA(CHAR c) { return c >= 'a' && c <= 'z'; }
EXPORT BOOL WINAPI IsCharAlphaW(WCHAR c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0xC0; }
EXPORT BOOL WINAPI ExitWindowsEx(UINT f, DWORD r) { return FALSE; }
EXPORT BOOL WINAPI LockWindowUpdate(HWND h) { return TRUE; }
EXPORT HWND WINAPI WindowFromPoint(POINT p) { return NULL; }
EXPORT HWND WINAPI ChildWindowFromPoint(HWND h, POINT p)
{
    wnd_t *w = W(h);
    if (!w)
        return NULL;
    int x = p.x, y = p.y;
    return (HWND)child_at(w, &x, &y);
}
EXPORT BOOL WINAPI AnimateWindow(HWND h, DWORD t, DWORD f) { return ShowWindow(h, (f & 0x10000) ? SW_HIDE : SW_SHOW); }
EXPORT BOOL WINAPI SetLayeredWindowAttributes(HWND h, COLORREF k, BYTE a, DWORD f) { return TRUE; }
EXPORT BOOL WINAPI RegisterHotKey(HWND h, int id, UINT m, UINT vk) { return TRUE; }
EXPORT BOOL WINAPI UnregisterHotKey(HWND h, int id) { return TRUE; }
EXPORT int WINAPI GetKeyNameTextA(LONG lp, LPSTR buf, int n) { if (n > 0) buf[0] = 0; return 0; }
EXPORT HANDLE WINAPI GetKeyboardLayout(DWORD t) { return (HANDLE)(uintptr_t)0x04090409; }
EXPORT BOOL WINAPI GetUserObjectInformationW(HANDLE h, int i, PVOID p, DWORD n, LPDWORD need) { return FALSE; }
EXPORT HANDLE WINAPI GetProcessWindowStation(void) { return (HANDLE)(uintptr_t)0x5753; }

#include "u32res.c"
