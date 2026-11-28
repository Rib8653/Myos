/* Snake: a small Windows game. A timer moves the snake, the arrow keys
 * steer it, and everything is drawn into an off-screen bitmap first
 * (CreateCompatibleDC + BitBlt), as Windows games do. Uses wide-character
 * (Unicode) API calls. */
#define UNICODE
#include <windows.h>
#include <stdlib.h>

#define CELL 16
#define COLS 30
#define ROWS 20
#define MAXLEN (COLS * ROWS)

static POINT body[MAXLEN];
static int len, dir, next_dir, score, best;
static POINT food;
static BOOL over, paused;

static void place_food(void)
{
    for (;;) {
        food.x = rand() % COLS;
        food.y = rand() % ROWS;
        BOOL clash = FALSE;
        for (int i = 0; i < len; i++)
            clash |= body[i].x == food.x && body[i].y == food.y;
        if (!clash)
            return;
    }
}

static void reset(void)
{
    len = 4;
    for (int i = 0; i < len; i++)
        body[i] = (POINT){ 8 - i, 10 };
    dir = next_dir = 0;
    score = 0;
    over = FALSE;
    place_food();
}

static void step(HWND w)
{
    static const int dx[] = { 1, 0, -1, 0 }, dy[] = { 0, 1, 0, -1 };
    if (over || paused)
        return;
    dir = next_dir;
    POINT h = { body[0].x + dx[dir], body[0].y + dy[dir] };
    if (h.x < 0 || h.y < 0 || h.x >= COLS || h.y >= ROWS)
        over = TRUE;
    for (int i = 0; i < len - 1 && !over; i++)
        if (body[i].x == h.x && body[i].y == h.y)
            over = TRUE;
    if (over) {
        if (score > best)
            best = score;
        InvalidateRect(w, NULL, FALSE);
        return;
    }
    BOOL ate = h.x == food.x && h.y == food.y;
    if (ate && len < MAXLEN)
        len++;
    for (int i = len - 1; i > 0; i--)
        body[i] = body[i - 1];
    body[0] = h;
    if (ate) {
        score += 10;
        place_food();
    }
    InvalidateRect(w, NULL, FALSE);
}

static void draw(HDC dc, int width, int height)
{
    RECT all = { 0, 0, width, height };
    HBRUSH bg = CreateSolidBrush(RGB(24, 32, 48));
    FillRect(dc, &all, bg);
    DeleteObject(bg);
    HBRUSH grid = CreateSolidBrush(RGB(30, 40, 58));
    for (int y = 0; y < ROWS; y++)
        for (int x = (y & 1); x < COLS; x += 2) {
            RECT c = { x * CELL, y * CELL + 30, x * CELL + CELL, y * CELL + CELL + 30 };
            FillRect(dc, &c, grid);
        }
    DeleteObject(grid);
    HPEN none = CreatePen(PS_NULL, 1, 0);
    HGDIOBJ op = SelectObject(dc, none);
    HBRUSH apple = CreateSolidBrush(RGB(230, 60, 60));
    HGDIOBJ ob = SelectObject(dc, apple);
    Ellipse(dc, food.x * CELL + 2, food.y * CELL + 32, food.x * CELL + CELL - 1, food.y * CELL + CELL + 29);
    for (int i = len - 1; i >= 0; i--) {
        int g = i == 0 ? 230 : 200 - (i * 80 / len);
        HBRUSH b = CreateSolidBrush(RGB(60, g, 90));
        SelectObject(dc, b);
        RoundRect(dc, body[i].x * CELL + 1, body[i].y * CELL + 31, body[i].x * CELL + CELL, body[i].y * CELL + CELL + 30, 6, 6);
        SelectObject(dc, apple);
        DeleteObject(b);
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(apple);
    DeleteObject(none);

    WCHAR s[96];
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(220, 230, 240));
    int n = wsprintfW(s, L"Score %d    Best %d    Arrows steer, P pauses", score, best);
    TextOutW(dc, 8, 7, s, n);
    if (over || paused) {
        HFONT f = CreateFontW(-24, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, 0, 0, L"Segoe UI");
        HGDIOBJ of = SelectObject(dc, f);
        RECT r = { 0, 30, width, height };
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, over ? L"Game over - press Space" : L"Paused", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, of);
        DeleteObject(f);
    }
}

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        srand(GetTickCount());
        reset();
        SetTimer(w, 1, 110, NULL);
        return 0;
    case WM_TIMER:
        step(w);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_RIGHT && dir != 2) next_dir = 0;
        if (wp == VK_DOWN && dir != 3) next_dir = 1;
        if (wp == VK_LEFT && dir != 0) next_dir = 2;
        if (wp == VK_UP && dir != 1) next_dir = 3;
        if (wp == 'P') { paused = !paused; InvalidateRect(w, NULL, FALSE); }
        if (wp == VK_SPACE && over) reset();
        if (wp == VK_ESCAPE) DestroyWindow(w);
        return 0;
    case WM_ERASEBKGND:
        return 1;                           /* the whole window is painted */
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT r;
        GetClientRect(w, &r);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        draw(mem, r.right, r.bottom);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(w, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"SnakeGame";
    RegisterClassW(&wc);
    RECT r = { 0, 0, COLS * CELL, ROWS * CELL + 30 };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND w = CreateWindowW(L"SnakeGame", L"Snake", style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                           r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
