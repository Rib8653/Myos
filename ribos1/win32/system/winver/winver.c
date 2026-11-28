/* winver.exe: "About RibOS", the version box. A Windows program in
 * C:\Windows\System32, like the one on Windows; type WINVER in the Command
 * Prompt or the Start menu's search box. */
#include <windows.h>
#include <stdio.h>

#define ID_OK 1

static char version[64], memory[64], computer[32];

static void fill(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    RECT r = { x, y, x + w, y + h };
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void paint(HWND w, HDC dc)
{
    RECT r;
    GetClientRect(w, &r);
    fill(dc, 0, 0, r.right, r.bottom, RGB(255, 255, 255));

    /* RibOS's mark: a flat blue tile with a white rib, then the name */
    fill(dc, 28, 22, 44, 44, RGB(0, 120, 215));
    fill(dc, 38, 32, 6, 24, RGB(255, 255, 255));
    fill(dc, 44, 32, 16, 6, RGB(255, 255, 255));
    fill(dc, 44, 41, 16, 6, RGB(255, 255, 255));
    fill(dc, 54, 38, 6, 3, RGB(255, 255, 255));
    fill(dc, 50, 47, 6, 9, RGB(255, 255, 255));
    HFONT big = CreateFontA(-34, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Segoe UI Light");
    HFONT text = CreateFontA(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Segoe UI");
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, big);
    SetTextColor(dc, RGB(0, 120, 215));
    TextOutA(dc, 86, 24, "RibOS 10", 8);
    SelectObject(dc, text);
    fill(dc, 20, 84, r.right - 40, 1, RGB(200, 200, 200));

    SetTextColor(dc, RGB(0, 0, 0));
    const char *lines[] = {
        "RibOS",
        version,
        "A Windows-like operating system written from scratch.",
        "",
        "Its kernel loads drivers (.sys) and runs programs (.exe) and",
        "DLLs: ARM64 ones directly, x64 ones through ribx64.dll.",
        "",
        memory,
        computer,
    };
    for (unsigned i = 0; i < sizeof lines / sizeof lines[0]; i++)
        TextOutA(dc, 28, 100 + i * 18, lines[i], (int)strlen(lines[i]));
    SelectObject(dc, of);
    DeleteObject(big);
    DeleteObject(text);
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE:
        CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 330, 280, 88, 26, w,
                        (HMENU)ID_OK, NULL, NULL);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        paint(w, dc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_OK)
            DestroyWindow(w);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_ESCAPE)
            DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    OSVERSIONINFOA v = { sizeof v };
    MEMORYSTATUSEX ms = { sizeof ms };
    DWORD n = sizeof computer - 20;
    char name[16];
    GetVersionExA(&v);
    GlobalMemoryStatusEx(&ms);
    if (!GetComputerNameA(name, &n))
        strcpy(name, "this computer");
    snprintf(version, sizeof version, "Version 10 (OS Build %lu.%lu.%lu)", v.dwMajorVersion, v.dwMinorVersion,
             v.dwBuildNumber);
    snprintf(memory, sizeof memory, "Physical memory available to RibOS: %llu KB",
             (unsigned long long)(ms.ullTotalPhys / 1024));
    snprintf(computer, sizeof computer, "Computer name: %s", name);

    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "RibWinver";
    RegisterClassA(&wc);
    HWND w = CreateWindowExA(0, "RibWinver", "About RibOS", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT,
                             CW_USEDEFAULT, 448, 352, NULL, NULL, inst, NULL);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
