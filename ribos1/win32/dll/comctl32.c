/* RibOS - comctl32.dll: the common controls, written with the ordinary
 * Windows API: progress bars (msctls_progress32), trackbars
 * (msctls_trackbar32) and status bars (msctls_statusbar32), drawn flat in
 * the RibOS 10 style. Each keeps its state in a block GWLP_USERDATA points at. */
#define WINCOMMCTRLAPI __declspec(dllexport)
#include "w32.h"
#include <commctrl.h>

typedef struct {
    int lo, hi, pos, step, page;
    BOOL dragging;
    COLORREF bar;
    int nparts, parts[16];
    char text[16][128];
} ctl_t;

static ctl_t *state(HWND h)
{
    ctl_t *c = (ctl_t *)GetWindowLongPtrA(h, GWLP_USERDATA);
    if (!c) {
        c = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *c);
        if (!c)
            return NULL;
        c->hi = 100;
        c->step = 10;
        c->page = 10;
        c->bar = RGB(0x06, 0xB0, 0x25);
        c->nparts = 1;
        c->parts[0] = -1;
        SetWindowLongPtrA(h, GWLP_USERDATA, (LONG_PTR)c);
    }
    return c;
}

static void box(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc = { l, t, r, b };
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- progress bars -------------------------------------------------------------------- */

static LRESULT CALLBACK progress_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    ctl_t *c = state(h);
    if (!c)
        return DefWindowProcA(h, msg, wp, lp);
    int old = c->pos;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        box(dc, 0, 0, r.right, r.bottom, RGB(0xBC, 0xBC, 0xBC));
        box(dc, 1, 1, r.right - 1, r.bottom - 1, RGB(0xE6, 0xE6, 0xE6));
        int span = c->hi - c->lo, w = span > 0 ? (int)((long long)(c->pos - c->lo) * (r.right - 2) / span) : 0;
        if (w > 0)
            box(dc, 1, 1, 1 + w, r.bottom - 1, c->bar);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case PBM_SETRANGE: c->lo = LOWORD(lp); c->hi = HIWORD(lp); c->pos = clamp(c->pos, c->lo, c->hi); break;
    case PBM_SETRANGE32: c->lo = (int)wp; c->hi = (int)lp; c->pos = clamp(c->pos, c->lo, c->hi); break;
    case PBM_GETRANGE: return wp ? c->lo : c->hi;
    case PBM_SETPOS: c->pos = clamp((int)wp, c->lo, c->hi); break;
    case PBM_DELTAPOS: c->pos = clamp(c->pos + (int)wp, c->lo, c->hi); break;
    case PBM_SETSTEP: { int s = c->step; c->step = (int)wp; return s; }
    case PBM_STEPIT: c->pos += c->step; if (c->pos > c->hi) c->pos = c->lo + (c->pos - c->hi); break;
    case PBM_GETPOS: return c->pos;
    case PBM_SETBARCOLOR: { COLORREF o = c->bar; c->bar = lp == (LPARAM)CLR_DEFAULT ? RGB(6, 176, 37) : (COLORREF)lp; InvalidateRect(h, NULL, FALSE); return o; }
    case WM_DESTROY: HeapFree(GetProcessHeap(), 0, c); SetWindowLongPtrA(h, GWLP_USERDATA, 0); return 0;
    default: return DefWindowProcA(h, msg, wp, lp);
    }
    InvalidateRect(h, NULL, FALSE);
    return msg == PBM_SETRANGE ? MAKELONG(0, 100) : old;
}

/* ---- trackbars --------------------------------------------------------------------------- */

static int thumb_x(HWND h, ctl_t *c)
{
    RECT r;
    GetClientRect(h, &r);
    int span = c->hi - c->lo;
    return 8 + (span > 0 ? (int)((long long)(c->pos - c->lo) * (r.right - 16) / span) : 0);
}

static void tb_tell(HWND h, int code)
{
    HWND p = GetParent(h);
    if (p)
        SendMessageA(p, WM_HSCROLL, MAKEWPARAM(code, code == TB_THUMBTRACK || code == TB_THUMBPOSITION ? state(h)->pos : 0),
                     (LPARAM)h);
}

static void tb_set_from_x(HWND h, ctl_t *c, int x)
{
    RECT r;
    GetClientRect(h, &r);
    int span = c->hi - c->lo, width = r.right - 16;
    int pos = width > 0 ? c->lo + (int)(((long long)(x - 8) * span + width / 2) / width) : c->lo;
    pos = clamp(pos, c->lo, c->hi);
    if (pos != c->pos) {
        c->pos = pos;
        InvalidateRect(h, NULL, FALSE);
        tb_tell(h, TB_THUMBTRACK);
    }
}

static LRESULT CALLBACK trackbar_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    ctl_t *c = state(h);
    if (!c)
        return DefWindowProcA(h, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        box(dc, 0, 0, r.right, r.bottom, RGB(0xF0, 0xF0, 0xF0));
        int cy = r.bottom / 2, tx = thumb_x(h, c);
        box(dc, 8, cy - 2, r.right - 8, cy + 2, RGB(0xC0, 0xC0, 0xC0));
        box(dc, 8, cy - 2, tx, cy + 2, RGB(0x00, 0x78, 0xD7));
        BOOL hot = GetFocus() == h || c->dragging;
        box(dc, tx - 4, cy - 10, tx + 4, cy + 10, hot ? RGB(0x00, 0x5A, 0x9E) : RGB(0x00, 0x78, 0xD7));
        if (GetWindowLongA(h, GWL_STYLE) & TBS_AUTOTICKS) {
            int span = c->hi - c->lo, f = c->page > 0 ? c->page : 10;
            for (int v = c->lo; span > 0 && v <= c->hi; v += f) {
                int x = 8 + (int)((long long)(v - c->lo) * (r.right - 16) / span);
                box(dc, x, r.bottom - 5, x + 1, r.bottom - 1, RGB(0x80, 0x80, 0x80));
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        SetCapture(h);
        c->dragging = TRUE;
        tb_set_from_x(h, c, (SHORT)LOWORD(lp));
        return 0;
    case WM_MOUSEMOVE:
        if (c->dragging)
            tb_set_from_x(h, c, (SHORT)LOWORD(lp));
        return 0;
    case WM_LBUTTONUP:
        if (c->dragging) {
            c->dragging = FALSE;
            ReleaseCapture();
            tb_tell(h, TB_THUMBPOSITION);
            tb_tell(h, TB_ENDTRACK);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_KEYDOWN: {
        int pos = c->pos, code = -1;
        if (wp == VK_LEFT || wp == VK_DOWN) pos--, code = TB_LINEUP;
        else if (wp == VK_RIGHT || wp == VK_UP) pos++, code = TB_LINEDOWN;
        else if (wp == VK_PRIOR) pos -= c->page, code = TB_PAGEUP;
        else if (wp == VK_NEXT) pos += c->page, code = TB_PAGEDOWN;
        else if (wp == VK_HOME) pos = c->lo, code = TB_TOP;
        else if (wp == VK_END) pos = c->hi, code = TB_BOTTOM;
        if (code >= 0) {
            c->pos = clamp(pos, c->lo, c->hi);
            InvalidateRect(h, NULL, FALSE);
            tb_tell(h, code);
            tb_tell(h, TB_ENDTRACK);
        }
        return 0;
    }
    case TBM_GETPOS: return c->pos;
    case TBM_GETRANGEMIN: return c->lo;
    case TBM_GETRANGEMAX: return c->hi;
    case TBM_SETPOS: c->pos = clamp((int)lp, c->lo, c->hi); InvalidateRect(h, NULL, FALSE); return 0;
    case TBM_SETRANGE: c->lo = LOWORD(lp); c->hi = HIWORD(lp); c->pos = clamp(c->pos, c->lo, c->hi); InvalidateRect(h, NULL, FALSE); return 0;
    case TBM_SETRANGEMIN: c->lo = (int)lp; c->pos = clamp(c->pos, c->lo, c->hi); InvalidateRect(h, NULL, FALSE); return 0;
    case TBM_SETRANGEMAX: c->hi = (int)lp; c->pos = clamp(c->pos, c->lo, c->hi); InvalidateRect(h, NULL, FALSE); return 0;
    case TBM_SETTICFREQ: c->page = (int)wp; InvalidateRect(h, NULL, FALSE); return 0;
    case TBM_SETPAGESIZE: { int o = c->page; c->page = (int)lp; return o; }
    case WM_GETDLGCODE: return DLGC_WANTARROWS;
    case WM_DESTROY: HeapFree(GetProcessHeap(), 0, c); SetWindowLongPtrA(h, GWLP_USERDATA, 0); return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

/* ---- status bars ------------------------------------------------------------------------- */

#define SB_HEIGHT 22

static void sb_place(HWND h)
{
    HWND p = GetParent(h);
    RECT r;
    if (!p || !GetClientRect(p, &r))
        return;
    MoveWindow(h, 0, r.bottom - SB_HEIGHT, r.right, SB_HEIGHT, TRUE);
}

static LRESULT CALLBACK status_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    ctl_t *c = state(h);
    if (!c)
        return DefWindowProcA(h, msg, wp, lp);
    switch (msg) {
    case WM_CREATE:
        GetWindowTextA(h, c->text[0], sizeof c->text[0]);      /* CreateStatusWindow's text */
        sb_place(h);
        return 0;
    case WM_SIZE:                       /* the parent passes its WM_SIZE on: stay at the bottom */
        if (GetParent(h)) {
            RECT r, pr;
            GetClientRect(GetParent(h), &pr);
            GetClientRect(h, &r);
            if (r.right != pr.right)
                sb_place(h);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        box(dc, 0, 0, r.right, r.bottom, RGB(0xF0, 0xF0, 0xF0));
        box(dc, 0, 0, r.right, 1, RGB(0xD7, 0xD7, 0xD7));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0, 0, 0));
        HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        int x = 0;
        for (int i = 0; i < c->nparts; i++) {
            int right = c->parts[i] < 0 || c->parts[i] > r.right ? r.right : c->parts[i];
            RECT tr = { x + 6, 2, right - 4, r.bottom };
            DrawTextA(dc, c->text[i], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (i + 1 < c->nparts)
                box(dc, right - 1, 4, right, r.bottom - 3, RGB(0xC8, 0xC8, 0xC8));
            x = right;
        }
        SelectObject(dc, of);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case SB_SETPARTS: {
        int n = (int)wp;
        if (n < 1 || n > 16)
            return FALSE;
        c->nparts = n;
        for (int i = 0; i < n; i++)
            c->parts[i] = ((const int *)lp)[i];
        InvalidateRect(h, NULL, FALSE);
        return TRUE;
    }
    case SB_SETTEXTA: case SB_SETTEXTW: case WM_SETTEXT: {
        int part = msg == WM_SETTEXT ? 0 : (int)(wp & 0xFF);
        if (part >= 16)
            return FALSE;
        if (msg == SB_SETTEXTW)
            w_to_utf8((LPCWSTR)lp, -1, c->text[part], sizeof c->text[part]);
        else
            w_strncpy0(c->text[part], lp ? (const char *)lp : "", sizeof c->text[part]);
        InvalidateRect(h, NULL, FALSE);
        if (msg == WM_SETTEXT)
            DefWindowProcA(h, msg, wp, lp);
        return TRUE;
    }
    case SB_GETTEXTA: {
        int part = (int)(wp & 0xFF);
        if (part >= 16)
            return 0;
        if (lp)
            w_strncpy0((char *)lp, c->text[part], 128);
        return w_strlen(c->text[part]);
    }
    case SB_SIMPLE: return TRUE;
    case WM_DESTROY: HeapFree(GetProcessHeap(), 0, c); SetWindowLongPtrA(h, GWLP_USERDATA, 0); return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

/* ---- registering ------------------------------------------------------------------------- */

EXPORT BOOL WINAPI InitCommonControlsEx(const INITCOMMONCONTROLSEX *icc)
{
    static BOOL done;
    if (done)
        return TRUE;
    done = TRUE;
    WNDCLASSA wc = { 0 };
    wc.style = CS_DBLCLKS;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpfnWndProc = progress_proc;
    wc.lpszClassName = PROGRESS_CLASSA;
    RegisterClassA(&wc);
    wc.lpfnWndProc = trackbar_proc;
    wc.lpszClassName = TRACKBAR_CLASSA;
    RegisterClassA(&wc);
    wc.lpfnWndProc = status_proc;
    wc.lpszClassName = STATUSCLASSNAMEA;
    RegisterClassA(&wc);
    return TRUE;
}
EXPORT void WINAPI InitCommonControls(void) { InitCommonControlsEx(NULL); }

EXPORT HWND WINAPI CreateStatusWindowA(LONG style, LPCSTR text, HWND parent, UINT id)
{
    InitCommonControls();
    return CreateWindowExA(0, STATUSCLASSNAMEA, text, (DWORD)style | WS_CHILD, 0, 0, 0, SB_HEIGHT, parent,
                           (HMENU)(UINT_PTR)id, NULL, NULL);
}
EXPORT HWND WINAPI CreateStatusWindowW(LONG style, LPCWSTR text, HWND parent, UINT id)
{
    char a[256] = "";
    if (text)
        w_to_utf8(text, -1, a, sizeof a);
    return CreateStatusWindowA(style, a, parent, id);
}
