/* Common Controls: a progress bar a timer fills, a trackbar, a combo box, a
 * status bar (comctl32.dll and user32.dll), and buttons that open the Open
 * and Color dialogs (comdlg32.dll). */
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>

enum { ID_PROGRESS = 10, ID_TRACK, ID_VALUE, ID_COMBO, ID_STATUS, ID_OPEN, ID_COLOR, ID_FILE };

static HWND progress, track, value, combo, status, file_label;
static COLORREF chosen = RGB(0, 120, 215);

static void show_status(const char *s) { SendMessageA(status, SB_SETTEXTA, 0, (LPARAM)s); }

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE inst = GetModuleHandleA(NULL);
        CreateWindowExA(0, "STATIC", "Progress:", WS_CHILD | WS_VISIBLE, 16, 16, 80, 20, w, NULL, inst, NULL);
        progress = CreateWindowExA(0, PROGRESS_CLASSA, "", WS_CHILD | WS_VISIBLE, 100, 16, 300, 18, w,
                                   (HMENU)ID_PROGRESS, inst, NULL);
        SendMessageA(progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        SendMessageA(progress, PBM_SETSTEP, 5, 0);
        CreateWindowExA(0, "STATIC", "Volume:", WS_CHILD | WS_VISIBLE, 16, 52, 80, 20, w, NULL, inst, NULL);
        track = CreateWindowExA(0, TRACKBAR_CLASSA, "", WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS, 100, 44, 300, 30, w,
                                (HMENU)ID_TRACK, inst, NULL);
        SendMessageA(track, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        SendMessageA(track, TBM_SETTICFREQ, 10, 0);
        SendMessageA(track, TBM_SETPOS, TRUE, 30);
        value = CreateWindowExA(0, "STATIC", "30", WS_CHILD | WS_VISIBLE, 410, 52, 40, 20, w, (HMENU)ID_VALUE, inst, NULL);
        CreateWindowExA(0, "STATIC", "Fruit:", WS_CHILD | WS_VISIBLE, 16, 92, 80, 20, w, NULL, inst, NULL);
        combo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 100, 88, 160, 24, w,
                                (HMENU)ID_COMBO, inst, NULL);
        static const char *const fruit[] = { "Apple", "Banana", "Cherry", "Grape", "Mango" };
        for (int i = 0; i < 5; i++)
            SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)fruit[i]);
        SendMessageA(combo, CB_SETCURSEL, 1, 0);
        CreateWindowExA(0, "BUTTON", "Open...", WS_CHILD | WS_VISIBLE, 16, 130, 100, 28, w, (HMENU)ID_OPEN, inst, NULL);
        CreateWindowExA(0, "BUTTON", "Color...", WS_CHILD | WS_VISIBLE, 126, 130, 100, 28, w, (HMENU)ID_COLOR, inst, NULL);
        file_label = CreateWindowExA(0, "STATIC", "(no file chosen)", WS_CHILD | WS_VISIBLE, 16, 168, 400, 20, w,
                                     (HMENU)ID_FILE, inst, NULL);
        status = CreateStatusWindowA(WS_VISIBLE, "Ready", w, ID_STATUS);
        int parts[2] = { 260, -1 };
        SendMessageA(status, SB_SETPARTS, 2, (LPARAM)parts);
        SendMessageA(status, SB_SETTEXTA, 1, (LPARAM)"Common controls on RibOS");
        SetTimer(w, 1, 200, NULL);
        return 0;
    }
    case WM_TIMER:
        SendMessageA(progress, PBM_STEPIT, 0, 0);
        return 0;
    case WM_HSCROLL:
        if ((HWND)lp == track) {
            char b[16];
            snprintf(b, sizeof b, "%d", (int)SendMessageA(track, TBM_GETPOS, 0, 0));
            SetWindowTextA(value, b);
            char s[40];
            snprintf(s, sizeof s, "Volume: %s", b);
            show_status(s);
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_COMBO && HIWORD(wp) == CBN_SELCHANGE) {
            char f[32], s[64];
            GetWindowTextA(combo, f, sizeof f);
            snprintf(s, sizeof s, "You picked %s", f);
            show_status(s);
        } else if (LOWORD(wp) == ID_OPEN) {
            char file[260] = "";
            OPENFILENAMEA o = { sizeof o };
            o.hwndOwner = w;
            o.lpstrFilter = "Text files\0*.txt\0All files\0*.*\0";
            o.lpstrFile = file;
            o.nMaxFile = sizeof file;
            o.Flags = OFN_FILEMUSTEXIST;
            if (GetOpenFileNameA(&o)) {
                SetWindowTextA(file_label, file);
                show_status("Opened a file");
            } else {
                show_status("Open cancelled");
            }
        } else if (LOWORD(wp) == ID_COLOR) {
            CHOOSECOLORA c = { sizeof c };
            c.hwndOwner = w;
            c.rgbResult = chosen;
            c.Flags = CC_RGBINIT;
            if (ChooseColorA(&c)) {
                chosen = c.rgbResult;
                SendMessageA(progress, PBM_SETBARCOLOR, 0, chosen);
                show_status("The progress bar has a new colour");
            }
        }
        return 0;
    case WM_SIZE:
        SendMessageA(status, WM_SIZE, wp, lp);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "RibControls";
    RegisterClassA(&wc);
    HWND w = CreateWindowExA(0, "RibControls", "Common Controls", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             480, 260, NULL, NULL, inst, NULL);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
