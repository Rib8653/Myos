/* Mandelbrot: draws the Mandelbrot set with floating point, pixel by pixel,
 * into a bitmap shown with SetDIBitsToDevice. Click to zoom in, right-click
 * to zoom out. The title says how long the picture took. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define W 400
#define H 300

static uint32_t pixels[W * H];
static double cx = -0.6, cy = 0.0, scale = 3.2 / W;
static DWORD took;

static uint32_t colour(int n, int max)
{
    if (n >= max)
        return 0x000000;
    double t = (double)n / max;
    int r = (int)(9 * (1 - t) * t * t * t * 255), g = (int)(15 * (1 - t) * (1 - t) * t * t * 255),
        b = (int)(8.5 * (1 - t) * (1 - t) * (1 - t) * t * 255);
    return (uint32_t)((r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b));
}

static void render(void)
{
    DWORD t0 = GetTickCount();
    int max = 64 + (int)(20 * -__builtin_log2(scale * W / 3.2));
    if (max > 600)
        max = 600;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double re = cx + (x - W / 2) * scale, im = cy + (y - H / 2) * scale;
            double zr = 0, zi = 0;
            int n = 0;
            while (n < max && zr * zr + zi * zi < 4.0) {
                double t = zr * zr - zi * zi + re;
                zi = 2 * zr * zi + im;
                zr = t;
                n++;
            }
            pixels[y * W + x] = colour(n, max);
        }
    took = GetTickCount() - t0;
}

static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        SetDIBitsToDevice(dc, 0, 0, W, H, 0, 0, 0, H, pixels, &bi, DIB_RGB_COLORS);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        cx += (x - W / 2) * scale;
        cy += (y - H / 2) * scale;
        scale *= msg == WM_LBUTTONDOWN ? 0.5 : 2.0;
        SetWindowTextA(w, "Mandelbrot - drawing...");
        render();
        char title[96];
        snprintf(title, sizeof title, "Mandelbrot - %lu ms, zoom %.0fx", took, 3.2 / W / scale);
        SetWindowTextA(w, title);
        InvalidateRect(w, NULL, FALSE);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.lpszClassName = "Mandelbrot";
    RegisterClassA(&wc);
    render();
    char title[96];
    snprintf(title, sizeof title, "Mandelbrot - %lu ms (click to zoom)", took);
    RECT r = { 0, 0, W, H };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND w = CreateWindowA("Mandelbrot", title, style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                           r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
