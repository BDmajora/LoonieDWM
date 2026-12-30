/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The alpha of a window's picture with DWMWA_REDIRECTIONBITMAP_ALPHA, and a caption without a colour
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

#define ROW 40

static const DWORD Rows[] = {0x00000000, 0xff00ff00, 0x80008000, 0x000000ff};

static LRESULT CALLBACK
WindowProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_PAINT)
    {
        PAINTSTRUCT Paint;
        HDC Dc = BeginPaint(Window, &Paint);
        RECT Client;

        GetClientRect(Window, &Client);
        if (GetWindowLongPtrW(Window, GWLP_USERDATA) != 0)
        {
            HBRUSH Red = CreateSolidBrush(RGB(255, 0, 0));

            FillRect(Dc, &Client, Red);
            DeleteObject(Red);
        }
        else
        {
            BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER), 1, -(LONG)_countof(Rows), 1, 32}};
            ULONG Row;

            for (Row = 0; Row < _countof(Rows); ++Row)
            {
                HDC Memory = CreateCompatibleDC(Dc);
                DWORD *Pixels;
                HBITMAP Bitmap;
                LONG i;

                Info.bmiHeader.biWidth = Client.right;
                Info.bmiHeader.biHeight = -ROW;
                Bitmap = CreateDIBSection(Dc, &Info, DIB_RGB_COLORS, (void **)&Pixels, NULL, 0);
                for (i = 0; i < Client.right * ROW; ++i)
                    Pixels[i] = Rows[Row];
                SelectObject(Memory, Bitmap);
                BitBlt(Dc, 0, Row * ROW, Client.right, ROW, Memory, 0, 0, SRCCOPY);
                DeleteDC(Memory);
                DeleteObject(Bitmap);
            }
        }
        EndPaint(Window, &Paint);
        return 0;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static void
Settle(void)
{
    ULONG Frames;
    MSG Message;

    for (Frames = 0; Frames < 40; ++Frames)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        DwmFlush();
    }
}

static BOOL
Near(COLORREF One, COLORREF Other)
{
    return abs(GetRValue(One) - GetRValue(Other)) <= 2 && abs(GetGValue(One) - GetGValue(Other)) <= 2 &&
           abs(GetBValue(One) - GetBValue(Other)) <= 2;
}

/* What the four rows show over one colour */
static void
CheckRows(HWND Window, COLORREF Behind, const char *What)
{
    HDC Screen = GetDC(NULL);
    POINT Point = {100, 0};
    ULONG Row;

    ClientToScreen(Window, &Point);
    for (Row = 0; Row < _countof(Rows); ++Row)
    {
        const DWORD Left = 255 - (Rows[Row] >> 24);
        const COLORREF Expected = RGB(min(255, GetBValue(Rows[Row]) + GetRValue(Behind) * Left / 255),
                                      min(255, GetGValue(Rows[Row]) + GetGValue(Behind) * Left / 255),
                                      min(255, GetRValue(Rows[Row]) + GetBValue(Behind) * Left / 255));
        const COLORREF Shown = GetPixel(Screen, Point.x, Point.y + Row * ROW + ROW / 2);

        ok(Near(Shown, Expected), "%s: row %lu shows %06lx, expected %06lx\n", What, Row, Shown, Expected);
    }
    ReleaseDC(NULL, Screen);
}

static void
CheckOpaque(HWND Window, const char *What)
{
    static const COLORREF Expected[] = {RGB(0, 0, 0), RGB(0, 255, 0), RGB(0, 128, 0), RGB(0, 0, 255)};
    HDC Screen = GetDC(NULL);
    POINT Point = {100, 0};
    ULONG Row;

    ClientToScreen(Window, &Point);
    for (Row = 0; Row < _countof(Rows); ++Row)
    {
        const COLORREF Shown = GetPixel(Screen, Point.x, Point.y + Row * ROW + ROW / 2);

        ok(Near(Shown, Expected[Row]), "%s: row %lu shows %06lx, expected %06lx\n", What, Row, Shown, Expected[Row]);
    }
    ReleaseDC(NULL, Screen);
}

static COLORREF
CaptionPixel(HWND Window)
{
    HDC Screen = GetDC(NULL);
    COLORREF Shown;
    RECT Rect;

    GetWindowRect(Window, &Rect);
    Shown = GetPixel(Screen, Rect.left + 150, Rect.top + 20);
    ReleaseDC(NULL, Screen);
    return Shown;
}

static void
Set(HWND Window, DWORD Attribute, DWORD Value)
{
    ok_long(DwmSetWindowAttribute(Window, Attribute, &Value, sizeof(Value)), S_OK);
    Settle();
}

START_TEST(client_alpha)
{
    static const DWORD Styles[] = {WS_OVERLAPPEDWINDOW, WS_POPUP};
    WNDCLASSW Class = {0, WindowProc, 0, 0, GetModuleHandleW(NULL), NULL, NULL, NULL, NULL, L"ClientAlpha"};
    HWND Behind, Window;
    ULONG i;

    RegisterClassW(&Class);
    Behind = CreateWindowW(L"ClientAlpha", L"", WS_POPUP, 60, 60, 600, 500, NULL, NULL, NULL, NULL);
    SetWindowLongPtrW(Behind, GWLP_USERDATA, 1);
    ShowWindow(Behind, SW_SHOW);
    for (i = 0; i < _countof(Styles); ++i)
    {
        Window = CreateWindowW(L"ClientAlpha", L"", Styles[i] | WS_VISIBLE, 150, 150, 400, 300, NULL, NULL, NULL, NULL);
        SetForegroundWindow(Window);
        Settle();
        CheckOpaque(Window, i ? "popup" : "framed");
        Set(Window, 39, TRUE);
        CheckRows(Window, RGB(255, 0, 0), i ? "popup with alpha" : "framed with alpha");
        Set(Window, 39, FALSE);
        CheckOpaque(Window, i ? "popup again" : "framed again");
        DestroyWindow(Window);
    }

    Window = CreateWindowW(L"ClientAlpha", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 150, 150, 400, 300, NULL, NULL, NULL,
                           NULL);
    SetForegroundWindow(Window);
    Set(Window, DWMWA_CAPTION_COLOR, RGB(0, 255, 0));
    ok(Near(CaptionPixel(Window), RGB(0, 255, 0)), "green caption: %06lx\n", CaptionPixel(Window));
    Set(Window, DWMWA_CAPTION_COLOR, DWMWA_COLOR_NONE);
    ok(Near(CaptionPixel(Window), RGB(255, 255, 255)), "caption without a colour: %06lx\n", CaptionPixel(Window));
    Set(Window, DWMWA_USE_IMMERSIVE_DARK_MODE, TRUE);
    ok(Near(CaptionPixel(Window), RGB(0, 0, 0)), "dark caption without a colour: %06lx\n", CaptionPixel(Window));
    DestroyWindow(Window);
    DestroyWindow(Behind);
}
