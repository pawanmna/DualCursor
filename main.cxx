#define UNICODE
#define _UNICODE
#include <windows.h>
#include <gdiplus.h>

using namespace Gdiplus;

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

static HWND   g_hwnd = nullptr;
static HHOOK  g_mouseHook = nullptr;
static ULONG_PTR g_gdiplusToken = 0;
static POINT  g_realPrev = {0, 0};
static POINT  g_virtualPos = {0, 0};
static bool   g_initialized = false;
static bool   g_clicking = false;

static int vx = 0, vy = 0, vw = 0, vh = 0;

void ClampVirtualPos()
{
    if (g_virtualPos.x < vx) g_virtualPos.x = vx;
    if (g_virtualPos.y < vy) g_virtualPos.y = vy;
    if (g_virtualPos.x >= vx + vw) g_virtualPos.x = vx + vw - 1;
    if (g_virtualPos.y >= vy + vh) g_virtualPos.y = vy + vh - 1;
}

void SendLeftClickAtVirtual()
{
    POINT saved;
    GetCursorPos(&saved);

    g_clicking = true;
    SetCursorPos(g_virtualPos.x, g_virtualPos.y);

    INPUT in[2] = {};
    in[0].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].type = INPUT_MOUSE;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof(INPUT));

    SetCursorPos(saved.x, saved.y);
    g_clicking = false;
}

LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        MSLLHOOKSTRUCT* ms = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);

        if (ms->flags & LLMHF_INJECTED)
            return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

        switch (wParam)
        {
        case WM_LBUTTONDOWN:
            SendLeftClickAtVirtual();
            return 1; // block real click
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            return 1; // block other real mouse actions too
        }
    }

    return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
}

void DrawVirtualCursor(HDC hdc)
{
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeHighQuality);

    int x = g_virtualPos.x - vx;
    int y = g_virtualPos.y - vy;

    Pen pen(Color(255, 255, 0, 0), 2.5f);
    SolidBrush brush(Color(140, 255, 0, 0));

    g.FillEllipse(&brush, x - 6, y - 6, 12, 12);
    g.DrawEllipse(&pen, x - 10, y - 10, 20, 20);
    g.DrawLine(&pen, x - 14, y, x + 14, y);
    g.DrawLine(&pen, x, y - 14, x, y + 14);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        SetTimer(hwnd, 1, 1, nullptr);
        return 0;

    case WM_TIMER:
    {
        POINT realNow;
        GetCursorPos(&realNow);

        if (!g_initialized)
        {
            g_initialized = true;
            g_realPrev = realNow;
            g_virtualPos = realNow;
        }
        else
        {
            int dx = realNow.x - g_realPrev.x;
            int dy = realNow.y - g_realPrev.y;

            g_virtualPos.x += dx * 2;
            g_virtualPos.y += dy * 2;
            ClampVirtualPos();

            g_realPrev = realNow;
        }

        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);

        HBRUSH back = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(hdc, &rc, back);
        DeleteObject(back);

        DrawVirtualCursor(hdc);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
            PostQuitMessage(0);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int)
{
    GdiplusStartupInput gdiplusStartupInput;
    if (GdiplusStartup(&g_gdiplusToken, &gdiplusStartupInput, nullptr) != Ok)
        return 3;

    vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"DualCursorOverlay";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT,
        wc.lpszClassName,
        L"Dual Cursor",
        WS_POPUP,
        vx, vy, vw, vh,
        nullptr, nullptr, hInst, nullptr
    );

    if (!hwnd)
    {
        GdiplusShutdown(g_gdiplusToken);
        return 1;
    }

    g_hwnd = hwnd;

    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255, LWA_COLORKEY);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, nullptr, 0);
    if (!g_mouseHook)
    {
        DestroyWindow(hwnd);
        GdiplusShutdown(g_gdiplusToken);
        return 2;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnhookWindowsHookEx(g_mouseHook);
    GdiplusShutdown(g_gdiplusToken);
    return 0;
}
