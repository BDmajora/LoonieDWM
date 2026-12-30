/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for the motion of a window that is maximized and restored
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>
#include <libernt/dwmframe.h>

#define BACK_COLOR  RGB(200, 40, 40)
#define FACE_COLOR  RGB(30, 60, 160)

/* Where the window is after a part of its way in time, both in thousandths; measured on Windows 11 */
static const struct { UINT Time, Way; } Steps[] =
{
    {0, 0}, {100, 9}, {250, 34}, {400, 93}, {500, 357}, {600, 719}, {750, 860}, {900, 951}, {1000, 1000}
};

static LRESULT CALLBACK
WindowProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_ERASEBKGND)
    {
        HBRUSH Brush = CreateSolidBrush((COLORREF)GetWindowLongPtrW(Window, GWLP_USERDATA));
        RECT Client;

        GetClientRect(Window, &Client);
        FillRect((HDC)wParam, &Client, Brush);
        DeleteObject(Brush);
        return 1;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

/* The first row below the window */
static LONG
FindBottom(LONG x, LONG Height)
{
    BITMAPINFO Info = {{sizeof(Info.bmiHeader), 1, -Height, 1, 32, BI_RGB}};
    HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen);
    DWORD *Pixels, Back = RGB(GetBValue(BACK_COLOR), GetGValue(BACK_COLOR), GetRValue(BACK_COLOR));
    HBITMAP Bitmap = CreateDIBSection(Screen, &Info, DIB_RGB_COLORS, (void **)&Pixels, NULL, 0);
    HGDIOBJ Old = SelectObject(Memory, Bitmap);
    LONG y;

    ok(BitBlt(Memory, 0, 0, 1, Height, Screen, x, 0, SRCCOPY), "BitBlt failed: %lu\n", GetLastError());
    GdiFlush();
    for (y = Height - 1; y >= 0 && (Pixels[y] & 0xffffff) == Back; --y);
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteDC(Memory);
    ReleaseDC(NULL, Screen);
    return y + 1;
}

static void
CheckMotion(const char *Case, HWND Window, LONG From, LONG To, LONG x, LONG Height)
{
    UINT i;

    for (i = 0; i < ARRAYSIZE(Steps); ++i)
    {
        LONG Want = From + MulDiv(To - From, Steps[i].Way, 1000), Seen;

        SetPropW(Window, DWM_PROP_TRANSITION_PROGRESS, (HANDLE)(ULONG_PTR)(Steps[i].Time + 1));
        ok(DwmFlush() == S_OK, "DwmFlush failed\n");
        Seen = FindBottom(x, Height);
        ok(abs(Seen - Want) <= 5, "%s: after %u of 1000 the bottom edge is at %ld, expected %ld\n", Case, Steps[i].Time,
           Seen, Want);
    }
}

START_TEST(maximize_transition)
{
    ANIMATIONINFO Saved = {sizeof(Saved)}, Animate = {sizeof(Animate), 1};
    LONG Width = GetSystemMetrics(SM_CXSCREEN), Height = GetSystemMetrics(SM_CYSCREEN);
    WNDCLASSW Class = {0};
    HWND Back, Window;
    RECT Small, Large;

    SystemParametersInfoW(SPI_GETANIMATION, sizeof(Saved), &Saved, 0);
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(Animate), &Animate, 0);
    Class.lpfnWndProc = WindowProc;
    Class.lpszClassName = L"DwmMaximizeTransition";
    RegisterClassW(&Class);
    Back = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DwmMaximizeTransition", L"", WS_POPUP, 0, 0, Width, Height,
                           NULL, NULL, NULL, NULL);
    Window = CreateWindowExW(WS_EX_TOPMOST, L"DwmMaximizeTransition", L"", WS_POPUP | WS_MAXIMIZEBOX, 100, 40, 300, 100,
                             NULL, NULL, NULL, NULL);
    SetWindowLongPtrW(Back, GWLP_USERDATA, BACK_COLOR);
    SetWindowLongPtrW(Window, GWLP_USERDATA, FACE_COLOR);
    ShowWindow(Back, SW_SHOWNOACTIVATE);
    UpdateWindow(Back);
    ShowWindow(Window, SW_SHOWNOACTIVATE);
    UpdateWindow(Window);
    GetWindowRect(Window, &Small);
    ok(DwmFlush() == S_OK, "DwmFlush failed\n");

    SetPropW(Window, DWM_PROP_TRANSITION_PROGRESS, (HANDLE)1);
    ShowWindow(Window, SW_MAXIMIZE);
    UpdateWindow(Window);
    GetWindowRect(Window, &Large);
    ok(Large.bottom > Small.bottom + 200, "maximized to %s\n", wine_dbgstr_rect(&Large));
    CheckMotion("maximize", Window, Small.bottom, min(Large.bottom, Height), 200, Height);

    SetPropW(Window, DWM_PROP_TRANSITION_PROGRESS, (HANDLE)1);
    ShowWindow(Window, SW_RESTORE);
    UpdateWindow(Window);
    CheckMotion("restore", Window, min(Large.bottom, Height), Small.bottom, 200, Height);

    DestroyWindow(Window);
    DestroyWindow(Back);
    UnregisterClassW(L"DwmMaximizeTransition", NULL);
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(Saved), &Saved, 0);
}
