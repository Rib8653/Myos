/* Resource Demo: a Windows program whose menus, keyboard shortcuts, strings
 * and dialog boxes come from its resources (resdemo.rc), loaded with
 * LoadMenu, LoadAccelerators, LoadString and DialogBoxParam. Right-click
 * for a popup menu (TrackPopupMenu); the settings are kept in the registry. */
#include <windows.h>
#include <stdio.h>
#include "resource.h"

static HINSTANCE inst;
static HACCEL accel;
static int count;
static BOOL big, bold;
static char name[64] = "friend";
static COLORREF colour = RGB(200, 30, 30);
static char hello[128], hint[160];

static void load_settings(void)
{
    HKEY k;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\RibOS Samples\\Resource Demo", 0, KEY_READ, &k))
        return;
    DWORD n = sizeof name, c = sizeof colour, b = sizeof(DWORD);
    DWORD v;
    RegQueryValueExA(k, "Name", NULL, NULL, (BYTE *)name, &n);
    RegQueryValueExA(k, "Colour", NULL, NULL, (BYTE *)&colour, &c);
    if (!RegQueryValueExA(k, "Bold", NULL, NULL, (BYTE *)&v, &b))
        bold = v != 0;
    RegCloseKey(k);
}

static void save_settings(void)
{
    HKEY k;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\RibOS Samples\\Resource Demo", 0, NULL, 0, KEY_WRITE, NULL, &k,
                        NULL))
        return;
    DWORD v = bold;
    RegSetValueExA(k, "Name", 0, REG_SZ, (const BYTE *)name, (DWORD)strlen(name) + 1);
    RegSetValueExA(k, "Colour", 0, REG_DWORD, (const BYTE *)&colour, 4);
    RegSetValueExA(k, "Bold", 0, REG_DWORD, (const BYTE *)&v, 4);
    RegCloseKey(k);
}

static INT_PTR CALLBACK about_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INITDIALOG)
        return TRUE;
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        EndDialog(d, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK settings_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG:
        SetDlgItemTextA(d, IDC_NAME, name);
        CheckDlgButton(d, IDC_BOLD, bold ? BST_CHECKED : BST_UNCHECKED);
        CheckRadioButton(d, IDC_RED, IDC_BLUE,
                         colour == RGB(30, 150, 50) ? IDC_GREEN : colour == RGB(30, 80, 200) ? IDC_BLUE : IDC_RED);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            GetDlgItemTextA(d, IDC_NAME, name, sizeof name);
            bold = IsDlgButtonChecked(d, IDC_BOLD) == BST_CHECKED;
            colour = IsDlgButtonChecked(d, IDC_GREEN) ? RGB(30, 150, 50) :
                     IsDlgButtonChecked(d, IDC_BLUE) ? RGB(30, 80, 200) : RGB(200, 30, 30);
            save_settings();
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) {
            EndDialog(d, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static void paint(HWND w, HDC dc)
{
    RECT r;
    GetClientRect(w, &r);
    HBRUSH bg = CreateSolidBrush(RGB(250, 250, 250));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HFONT f = CreateFontA(-20, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Segoe UI");
    HGDIOBJ of = SelectObject(dc, f);
    char line[200];
    snprintf(line, sizeof line, "%s Hi, %s.", hello, name);
    SetTextColor(dc, colour);
    TextOutA(dc, 20, 20, line, (int)strlen(line));
    SelectObject(dc, of);
    DeleteObject(f);
    HFONT nf = CreateFontA(big ? -72 : -36, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, 0, 0, "Segoe UI");
    of = SelectObject(dc, nf);
    snprintf(line, sizeof line, "%d", count);
    SetTextColor(dc, RGB(0, 0, 0));
    TextOutA(dc, 20, 60, line, (int)strlen(line));
    SelectObject(dc, of);
    DeleteObject(nf);
    SetTextColor(dc, RGB(100, 100, 100));
    TextOutA(dc, 20, r.bottom - 30, hint, (int)strlen(hint));
}

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDM_NEW:        count = 0; break;
        case IDM_COUNT_UP:   count++; break;
        case IDM_COUNT_DOWN: count--; break;
        case IDM_BIG:
            big = !big;
            CheckMenuItem(GetMenu(w), IDM_BIG, big ? MF_CHECKED : MF_UNCHECKED);
            break;
        case IDM_SETTINGS:   DialogBoxParamA(inst, MAKEINTRESOURCEA(IDD_SETTINGS), w, settings_proc, 0); break;
        case IDM_ABOUT:      DialogBoxParamA(inst, MAKEINTRESOURCEA(IDD_ABOUT), w, about_proc, 0); break;
        case IDM_EXIT:       DestroyWindow(w); break;
        }
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_CONTEXTMENU: {
        HMENU m = LoadMenuA(inst, MAKEINTRESOURCEA(IDR_POPUP));
        POINT p = { (SHORT)LOWORD(lp), (SHORT)HIWORD(lp) };
        TrackPopupMenu(GetSubMenu(m, 0), TPM_LEFTALIGN | TPM_RIGHTBUTTON, p.x, p.y, 0, w, NULL);
        DestroyMenu(m);
        return 0;
    }
    case WM_RBUTTONUP: {                                    /* in case nothing sends WM_CONTEXTMENU */
        POINT p = { (SHORT)LOWORD(lp), (SHORT)HIWORD(lp) };
        ClientToScreen(w, &p);
        SendMessageA(w, WM_CONTEXTMENU, (WPARAM)w, MAKELPARAM(p.x, p.y));
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        paint(w, dc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE prev, LPSTR cmd, int show)
{
    inst = hinst;
    char title[64];
    LoadStringA(inst, IDS_TITLE, title, sizeof title);
    LoadStringA(inst, IDS_HELLO, hello, sizeof hello);
    LoadStringA(inst, IDS_HINT, hint, sizeof hint);
    load_settings();
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "RibResDemo";
    wc.lpszMenuName = MAKEINTRESOURCEA(IDR_MAINMENU);
    RegisterClassA(&wc);
    HWND w = CreateWindowExA(0, "RibResDemo", title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 520, 300, NULL,
                             NULL, inst, NULL);
    ShowWindow(w, show);
    accel = LoadAcceleratorsA(inst, MAKEINTRESOURCEA(IDR_ACCEL));
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!TranslateAcceleratorA(w, accel, &m)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
    return 0;
}
