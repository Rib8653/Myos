/* Win32 Demo: an ordinary Windows GUI program. It registers a window class,
 * makes a window with buttons, a check box, an edit field and a list, draws
 * with GDI in WM_PAINT and answers clicks with message boxes. */
#include <windows.h>
#include <stdio.h>

#define ID_HELLO  101
#define ID_ADD    102
#define ID_CHECK  103
#define ID_EDIT   104
#define ID_LIST   105
#define ID_QUIT   106

static HWND edit, list, check;
static int clicks;

static void paint(HWND w, HDC dc)
{
    RECT r;
    GetClientRect(w, &r);
    /* a sky, a sun and some hills */
    for (int y = 0; y < 120; y++) {
        HBRUSH b = CreateSolidBrush(RGB(70 + y, 130 + y / 2, 230));
        RECT band = { 0, y, r.right, y + 1 };
        FillRect(dc, &band, b);
        DeleteObject(b);
    }
    HBRUSH sun = CreateSolidBrush(RGB(255, 220, 60));
    HPEN none = CreatePen(PS_NULL, 1, 0);
    HGDIOBJ ob = SelectObject(dc, sun), op = SelectObject(dc, none);
    Ellipse(dc, r.right - 90, 18, r.right - 40, 68);
    HBRUSH hill = CreateSolidBrush(RGB(60, 160, 70));
    SelectObject(dc, hill);
    Ellipse(dc, -60, 90, 260, 260);
    Ellipse(dc, 180, 100, r.right + 80, 280);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(sun);
    DeleteObject(hill);
    DeleteObject(none);

    HFONT big = CreateFontA(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, 0, 0, "Segoe UI");
    HGDIOBJ of = SelectObject(dc, big);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    TextOutA(dc, 22, 22, "Win32 on RibOS", 14);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutA(dc, 20, 20, "Win32 on RibOS", 14);
    SelectObject(dc, of);
    DeleteObject(big);

    char s[80];
    int n = snprintf(s, sizeof s, "Buttons clicked: %d", clicks);
    SetTextColor(dc, RGB(30, 30, 30));
    TextOutA(dc, 20, 60, s, n);

    /* a little bar chart with pens and brushes */
    static const int bars[] = { 40, 70, 55, 90, 65 };
    static const COLORREF colors[] = { RGB(230, 80, 60), RGB(250, 180, 40), RGB(80, 180, 80), RGB(60, 130, 220), RGB(150, 90, 200) };
    HPEN dark = CreatePen(PS_SOLID, 1, RGB(40, 40, 40));
    op = SelectObject(dc, dark);
    for (int i = 0; i < 5; i++) {
        HBRUSH b = CreateSolidBrush(colors[i]);
        ob = SelectObject(dc, b);
        Rectangle(dc, 300 + i * 34, 250 - bars[i], 326 + i * 34, 250);
        SelectObject(dc, ob);
        DeleteObject(b);
    }
    MoveToEx(dc, 292, 250, NULL);
    LineTo(dc, 470, 250);
    SelectObject(dc, op);
    DeleteObject(dark);
}

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE inst = ((CREATESTRUCTA *)lp)->hInstance;
        CreateWindowExA(0, "BUTTON", "Say &hello", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 20, 140, 110, 28, w,
                        (HMENU)ID_HELLO, inst, NULL);
        edit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "Type here", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 20, 180,
                               170, 24, w, (HMENU)ID_EDIT, inst, NULL);
        CreateWindowExA(0, "BUTTON", "Add to list", WS_CHILD | WS_VISIBLE, 196, 178, 90, 28, w, (HMENU)ID_ADD, inst, NULL);
        check = CreateWindowExA(0, "BUTTON", "Ask before quitting", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 20, 214,
                                170, 22, w, (HMENU)ID_CHECK, inst, NULL);
        SendMessageA(check, BM_SETCHECK, BST_CHECKED, 0);
        list = CreateWindowExA(WS_EX_CLIENTEDGE, "LISTBOX", NULL, WS_CHILD | WS_VISIBLE | 1, 20, 244, 266, 90, w,
                               (HMENU)ID_LIST, inst, NULL);
        SendMessageA(list, 0x0180 /* LB_ADDSTRING */, 0, (LPARAM)"Windows programs run on RibOS");
        CreateWindowExA(0, "BUTTON", "Quit", WS_CHILD | WS_VISIBLE, 380, 300, 90, 28, w, (HMENU)ID_QUIT, inst, NULL);
        SetFocus(edit);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_HELLO: {
            clicks++;
            InvalidateRect(w, NULL, TRUE);
            char name[64], msg2[128];
            GetWindowTextA(edit, name, sizeof name);
            snprintf(msg2, sizeof msg2, "Hello! The text field says \"%s\".", name);
            MessageBoxA(w, msg2, "Win32 Demo", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        case ID_ADD: {
            char text[64];
            clicks++;
            InvalidateRect(w, NULL, TRUE);
            if (GetWindowTextA(edit, text, sizeof text) > 0)
                SendMessageA(list, 0x0180, 0, (LPARAM)text);
            SetWindowTextA(edit, "");
            SetFocus(edit);
            return 0;
        }
        case ID_QUIT:
            SendMessageA(w, WM_CLOSE, 0, 0);
            return 0;
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        paint(w, dc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_CLOSE:
        if (SendMessageA(check, BM_GETCHECK, 0, 0) == BST_CHECKED &&
            MessageBoxA(w, "Do you really want to quit?", "Win32 Demo", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return 0;
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSEXA wc = { sizeof wc };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "Win32DemoWindow";
    if (!RegisterClassExA(&wc))
        return 1;
    RECT r = { 0, 0, 490, 350 };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND w = CreateWindowExA(0, "Win32DemoWindow", "Win32 Demo", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    if (!w)
        return 1;
    ShowWindow(w, show);
    UpdateWindow(w);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return (int)m.wParam;
}
