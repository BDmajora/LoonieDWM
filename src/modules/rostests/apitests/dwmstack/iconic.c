/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for iconic thumbnails and the preview of a window (DwmSetIconicThumbnail, DwmpActivateLivePreview)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <winuser.h>
#include <wingdi.h>
#include <dwmapi.h>

#ifndef WM_DWMSENDICONICTHUMBNAIL
#define WM_DWMSENDICONICTHUMBNAIL 0x0323
#define WM_DWMSENDICONICLIVEPREVIEWBITMAP 0x0326
#endif

#define BLUE RGB(0, 0, 255)
#define YELLOW RGB(255, 255, 0)
#define MAGENTA RGB(255, 0, 255)
#define CYAN RGB(0, 255, 255)
#define WHITE RGB(255, 255, 255)
#define SOURCE_X 500
#define SOURCE_Y 20

typedef HRESULT (WINAPI *PREVIEW)(BOOL Active, HWND Window, HWND InsertBefore, DWORD Trigger, const RECT *Rect);

static ULONG ThumbnailRequests, PreviewRequests;
static LPARAM RequestedSize;

static LRESULT CALLBACK
SourceProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_DWMSENDICONICTHUMBNAIL)
    {
        ok(!InSendMessage(), "the request was sent\n");
        ok(wParam == 0, "wParam %#lx\n", (ULONG)wParam);
        ++ThumbnailRequests;
        RequestedSize = lParam;
    }
    else if (Message == WM_DWMSENDICONICLIVEPREVIEWBITMAP)
    {
        ok(!InSendMessage(), "the request was sent\n");
        ok(wParam == 0 && lParam == 0, "wParam %#lx, lParam %#lx\n", (ULONG)wParam, (ULONG)lParam);
        ++PreviewRequests;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static void
Compose(int Frames)
{
    MSG Message;
    int Frame;

    for (Frame = 0; Frame < Frames; ++Frame)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&Message);
            DispatchMessageW(&Message);
        }
        DwmFlush();
    }
}

static COLORREF
ScreenColor(int x, int y)
{
    HDC Screen = GetDC(NULL);
    COLORREF Color = GetPixel(Screen, x, y);

    ReleaseDC(NULL, Screen);
    return Color;
}

#define CheckScreen(What, x, y, Expected) CheckScreen_(__LINE__, What, x, y, Expected)
static void
CheckScreen_(int Line, const char *What, int x, int y, COLORREF Expected)
{
    COLORREF Color = ScreenColor(x, y);
    BOOL Near = abs(GetRValue(Color) - GetRValue(Expected)) <= 1 && abs(GetGValue(Color) - GetGValue(Expected)) <= 1 &&
                abs(GetBValue(Color) - GetBValue(Expected)) <= 1;

    ok_(__FILE__, Line)(Near, "%s: %d,%d is %06lx, expected %06lx\n", What, x, y, Color, Expected);
}

#define CheckSize(What, Thumbnail, Width, Height) CheckSize_(__LINE__, What, Thumbnail, Width, Height)
static void
CheckSize_(int Line, const char *What, HTHUMBNAIL Thumbnail, LONG Width, LONG Height)
{
    SIZE Size = {-1, -1};
    HRESULT Result = DwmQueryThumbnailSourceSize(Thumbnail, &Size);

    ok_(__FILE__, Line)(Result == S_OK && Size.cx == Width && Size.cy == Height,
                        "%s: %#lx, size %ldx%ld, expected %ldx%ld\n", What, Result, Size.cx, Size.cy, Width, Height);
}

#define CheckRequests(What, Thumbnails, Previews) \
    do \
    { \
        ok(ThumbnailRequests == (Thumbnails), What ": %lu thumbnail requests, expected %u\n", ThumbnailRequests, Thumbnails); \
        ok(PreviewRequests == (Previews), What ": %lu preview requests, expected %u\n", PreviewRequests, Previews); \
        ThumbnailRequests = PreviewRequests = 0; \
    } while (0)

static HBITMAP
MakeBitmap(LONG Width, LONG Height, DWORD Pixel)
{
    BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER), Width, -Height, 1, 32, BI_RGB}};
    DWORD *Bits = NULL;
    HBITMAP Bitmap = CreateDIBSection(NULL, &Info, DIB_RGB_COLORS, (void **)&Bits, NULL, 0);
    LONG i;

    ok(Bitmap != NULL, "no bitmap\n");
    for (i = 0; Bitmap != NULL && i < Width * Height; ++i)
        Bits[i] = Pixel;
    return Bitmap;
}

static HRESULT
SetThumbnail(HWND Window, LONG Width, LONG Height, DWORD Pixel, DWORD Flags)
{
    HBITMAP Bitmap = MakeBitmap(Width, Height, Pixel);
    HRESULT Result = DwmSetIconicThumbnail(Window, Bitmap, Flags);

    DeleteObject(Bitmap);
    return Result;
}

static HRESULT
SetPreview(HWND Window, LONG Width, LONG Height, DWORD Pixel, POINT *Offset, DWORD Flags)
{
    HBITMAP Bitmap = MakeBitmap(Width, Height, Pixel);
    HRESULT Result = DwmSetIconicLivePreviewBitmap(Window, Bitmap, Offset, Flags);

    DeleteObject(Bitmap);
    return Result;
}

static HRESULT
SetFlag(HWND Window, DWORD Attribute, BOOL Value)
{
    return DwmSetWindowAttribute(Window, Attribute, &Value, sizeof(Value));
}

static HRESULT
Place(HTHUMBNAIL Thumbnail)
{
    DWM_THUMBNAIL_PROPERTIES Properties = {DWM_TNP_RECTDESTINATION};

    SetRect(&Properties.rcDestination, 0, 0, 200, 118);
    return DwmUpdateThumbnailProperties(Thumbnail, &Properties);
}

static HWND
CreateSource(LPCWSTR Class, DWORD ExStyle, DWORD Style, int x, int y, int Width, int Height, HWND Owner)
{
    HWND Window = CreateWindowExW(ExStyle, Class, L"", Style, x, y, Width, Height, Owner, NULL, NULL, NULL);

    ok(Window != NULL, "no window\n");
    SetFlag(Window, DWMWA_TRANSITIONS_FORCEDISABLED, TRUE);
    return Window;
}

static HTHUMBNAIL
Show(HWND Dest, HWND Source)
{
    HTHUMBNAIL Thumbnail = NULL;

    ok_long(DwmRegisterThumbnail(Dest, Source, &Thumbnail), S_OK);
    ok_long(Place(Thumbnail), S_OK);
    return Thumbnail;
}

static void
TestArguments(HWND Source)
{
    HWND Dead = CreateSource(L"IconicBlue", 0, WS_POPUP, 0, 0, 10, 10, NULL);
    HBITMAP Bitmap = MakeBitmap(10, 10, 0xffff00ff), Other;
    HDC Screen;
    BOOL Set;

    DestroyWindow(Dead);
    ok_long(DwmInvalidateIconicBitmaps(NULL), E_INVALIDARG);
    ok_long(DwmInvalidateIconicBitmaps(Dead), E_INVALIDARG);
    ok_long(DwmInvalidateIconicBitmaps(GetShellWindow()), E_INVALIDARG);
    ok_long(DwmInvalidateIconicBitmaps(Source), S_OK);
    for (Set = FALSE; Set <= TRUE; ++Set)
    {
        ok_long(SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, Set), S_OK);
        ok_long(DwmSetIconicThumbnail(Source, Bitmap, 0), Set ? S_OK : E_INVALIDARG);
        ok_long(DwmSetIconicLivePreviewBitmap(Source, Bitmap, NULL, 0), Set ? S_OK : E_INVALIDARG);
    }
    ok_long(DwmSetIconicThumbnail(NULL, Bitmap, 0), E_INVALIDARG);
    ok_long(DwmSetIconicThumbnail(Dead, Bitmap, 0), E_INVALIDARG);
    ok_long(DwmSetIconicThumbnail(Source, NULL, 0), E_INVALIDARG);
    ok_long(DwmSetIconicLivePreviewBitmap(NULL, Bitmap, NULL, 0), E_INVALIDARG);
    ok_long(DwmSetIconicLivePreviewBitmap(Source, NULL, NULL, 0), E_INVALIDARG);
    ok_long(DwmSetIconicThumbnail(Source, Bitmap, 0x80000003), S_OK);
    ok_long(DwmSetIconicLivePreviewBitmap(Source, Bitmap, NULL, 0x80), S_OK);
    DeleteObject(Bitmap);

    ok_long(SetThumbnail(Source, 200, 118, 0xffff00ff, 0), S_OK);
    ok_long(SetThumbnail(Source, 201, 118, 0xffff00ff, 0), E_INVALIDARG);
    ok_long(SetThumbnail(Source, 200, 119, 0xffff00ff, 0), E_INVALIDARG);
    ok_long(SetThumbnail(Source, 1, 1, 0xffff00ff, 0), S_OK);
    ok_long(SetPreview(Source, 300, 200, 0xffff00ff, NULL, 0), S_OK);
    ok_long(SetPreview(Source, 301, 200, 0xffff00ff, NULL, 0), E_INVALIDARG);
    ok_long(SetPreview(Source, 300, 201, 0xffff00ff, NULL, 0), E_INVALIDARG);

    Other = CreateBitmap(50, 50, 1, 32, NULL);
    ok_long(DwmSetIconicThumbnail(Source, Other, 0), E_INVALIDARG);
    DeleteObject(Other);
    Other = CreateBitmap(50, 50, 1, 1, NULL);
    ok_long(DwmSetIconicThumbnail(Source, Other, 0), E_INVALIDARG);
    DeleteObject(Other);
    Screen = GetDC(NULL);
    Other = CreateCompatibleBitmap(Screen, 50, 50);
    ReleaseDC(NULL, Screen);
    ok_long(DwmSetIconicThumbnail(Source, Other, 0), E_INVALIDARG);
    DeleteObject(Other);
}

static void
TestIconic(HWND Dest)
{
    HWND Source = CreateSource(L"IconicBlue", 0, WS_POPUP | WS_VISIBLE, SOURCE_X, SOURCE_Y, 300, 200, NULL);
    HTHUMBNAIL Thumbnail, Second;

    SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, TRUE);
    Thumbnail = Show(Dest, Source);
    Compose(20);
    CheckRequests("a shown window", 0, 0);
    CheckSize("a shown window", Thumbnail, 300, 200);
    ok_long(SetThumbnail(Source, 60, 40, 0xffffff00, 0), S_OK);
    Compose(20);
    CheckSize("a bitmap that is not needed", Thumbnail, 300, 200);
    CheckScreen("a bitmap that is not needed", 100, 50, BLUE);
    ok_long(DwmInvalidateIconicBitmaps(Source), S_OK);
    Compose(20);
    CheckRequests("not needed", 0, 0);

    ok_long(SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, FALSE), S_OK);
    ok_long(SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, TRUE), S_OK);
    ok_long(SetFlag(Source, DWMWA_FORCE_ICONIC_REPRESENTATION, TRUE), S_OK);
    Compose(20);
    CheckRequests("forced", 1, 0);
    ok(RequestedSize == MAKELPARAM(118, 200), "asked for %#lx\n", (ULONG)RequestedSize);
    CheckSize("forced", Thumbnail, 200, 118);
    CheckScreen("forced", 30, 20, WHITE);
    ok_long(SetThumbnail(Source, 60, 40, 0xffffff00, 0), S_OK);
    Compose(20);
    CheckSize("set", Thumbnail, 60, 40);
    ok_long(Place(Thumbnail), S_OK);
    Compose(20);
    CheckScreen("set", 30, 30, YELLOW);
    CheckScreen("set", 210, 130, YELLOW);
    ok_long(SetThumbnail(Source, 60, 40, 0x80800000, 1), S_OK);
    Compose(20);
    CheckScreen("half red", 100, 70, RGB(255, 127, 127));

    ok_long(DwmInvalidateIconicBitmaps(Source), S_OK);
    Compose(20);
    CheckRequests("invalidated", 1, 0);
    CheckSize("invalidated", Thumbnail, 60, 40);
    CheckScreen("invalidated", 100, 70, RGB(255, 127, 127));
    ok_long(DwmInvalidateIconicBitmaps(Source), S_OK);
    Compose(20);
    CheckRequests("invalidated twice", 0, 0);
    ok_long(SetThumbnail(Source, 80, 40, 0xffff00ff, 0), S_OK);
    Second = Show(Dest, Source);
    Compose(20);
    CheckRequests("second thumbnail", 0, 0);
    CheckSize("second thumbnail", Second, 80, 40);
    CheckScreen("second thumbnail", 100, 70, MAGENTA);
    ok_long(DwmUnregisterThumbnail(Second), S_OK);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);

    Compose(20);
    ok_long(DwmInvalidateIconicBitmaps(Source), S_OK);
    Compose(20);
    CheckRequests("no thumbnail", 0, 0);
    Thumbnail = Show(Dest, Source);
    Compose(20);
    CheckRequests("registered after invalidating", 1, 0);
    CheckSize("registered after invalidating", Thumbnail, 200, 118);
    ok_long(SetThumbnail(Source, 20, 20, 0xffff00ff, 0), S_OK);
    ok_long(SetFlag(Source, DWMWA_FORCE_ICONIC_REPRESENTATION, FALSE), S_OK);
    Compose(20);
    CheckSize("not forced", Thumbnail, 300, 200);
    ok_long(SetFlag(Source, DWMWA_FORCE_ICONIC_REPRESENTATION, TRUE), S_OK);
    Compose(20);
    CheckSize("forced again", Thumbnail, 20, 20);
    ok_long(SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, FALSE), S_OK);
    Compose(20);
    CheckSize("no bitmap", Thumbnail, 200, 118);
    CheckRequests("bitmap kept", 0, 0);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    DestroyWindow(Source);
}

static void
TestHidden(HWND Dest, BOOL Transitions)
{
    HWND Source = CreateSource(L"IconicBlue", 0, WS_OVERLAPPEDWINDOW, SOURCE_X, SOURCE_Y, 300, 200, NULL);
    HTHUMBNAIL Thumbnail;

    ok_long(SetFlag(Source, DWMWA_TRANSITIONS_FORCEDISABLED, !Transitions), S_OK);
    SetFlag(Source, DWMWA_HAS_ICONIC_BITMAP, TRUE);
    Thumbnail = Show(Dest, Source);
    Compose(20);
    CheckRequests("never shown", 1, 0);
    CheckSize("never shown", Thumbnail, 200, 118);
    ok_long(SetThumbnail(Source, 50, 30, 0xffff00ff, 0), S_OK);
    Compose(20);
    CheckSize("never shown, set", Thumbnail, 50, 30);
    CheckScreen("never shown, set", 100, 70, MAGENTA);
    ShowWindow(Source, SW_SHOWNA);
    Compose(40);
    ok_long(Place(Thumbnail), S_OK);
    Compose(20);
    CheckScreen("shown", 100, 70, BLUE);
    ShowWindow(Source, SW_HIDE);
    Compose(40);
    CheckSize("hidden", Thumbnail, Transitions ? 300 : 50, Transitions ? 200 : 30);
    ok_long(Place(Thumbnail), S_OK);
    Compose(20);
    CheckScreen("hidden", 100, 70, Transitions ? BLUE : MAGENTA);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    Compose(20);
    Thumbnail = Show(Dest, Source);
    Compose(20);
    CheckSize("registered while hidden", Thumbnail, Transitions ? 300 : 50, Transitions ? 200 : 30);
    CheckScreen("registered while hidden", 100, 70, Transitions ? BLUE : MAGENTA);
    CheckRequests("hidden", 0, 0);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    DestroyWindow(Source);
}

/* Only a window whose hiding is animated leaves its picture */
static void
TestHiddenStyles(HWND Dest)
{
    static const struct { DWORD ExStyle, Style; BOOL Kept; } Tests[] =
    {
        {0, WS_POPUP, FALSE},
        {0, WS_POPUP | WS_THICKFRAME, FALSE},
        {0, WS_POPUP | WS_DLGFRAME, FALSE},
        {0, WS_POPUP | WS_CAPTION, TRUE},
        {0, WS_OVERLAPPEDWINDOW, TRUE},
        {WS_EX_TOOLWINDOW, WS_OVERLAPPEDWINDOW, FALSE},
        {WS_EX_LAYERED, WS_OVERLAPPEDWINDOW, FALSE},
        {WS_EX_TOPMOST, WS_OVERLAPPEDWINDOW, TRUE},
    };
    HTHUMBNAIL Thumbnail;
    HWND Window;
    SIZE Size;
    ULONG i;

    for (i = 0; i < ARRAYSIZE(Tests); ++i)
    {
        Window = CreateSource(L"IconicBlue", Tests[i].ExStyle, Tests[i].Style, SOURCE_X, SOURCE_Y, 300, 200, NULL);
        ok_long(SetFlag(Window, DWMWA_TRANSITIONS_FORCEDISABLED, FALSE), S_OK);
        if (Tests[i].ExStyle & WS_EX_LAYERED)
            SetLayeredWindowAttributes(Window, 0, 255, LWA_ALPHA);
        ShowWindow(Window, SW_SHOW);
        Compose(30);
        ShowWindow(Window, SW_HIDE);
        Compose(30);
        Thumbnail = NULL;
        ok_long(DwmRegisterThumbnail(Dest, Window, &Thumbnail), S_OK);
        ok_long(DwmQueryThumbnailSourceSize(Thumbnail, &Size), S_OK);
        ok(Size.cx == (Tests[i].Kept ? 300 : 200) && Size.cy == (Tests[i].Kept ? 200 : 118), "%lu: %ldx%ld\n", i,
           Size.cx, Size.cy);
        ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
        DestroyWindow(Window);
    }
}

static void
TestPreview(HWND Dest, PREVIEW Preview)
{
    HWND Target = CreateSource(L"IconicBlue", 0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, SOURCE_X, SOURCE_Y, 300, 200, NULL);
    HWND Owned = CreateSource(L"IconicYellow", 0, WS_POPUP | WS_VISIBLE, SOURCE_X + 320, SOURCE_Y, 60, 60, Target);
    HWND Other = CreateSource(L"IconicYellow", 0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 460, 300, 300, 200, NULL);
    HWND Topmost = CreateSource(L"IconicYellow", WS_EX_TOPMOST, WS_POPUP | WS_VISIBLE, 800, 300, 100, 100, NULL);
    HWND Excluded = CreateSource(L"IconicYellow", 0, WS_POPUP | WS_VISIBLE, 800, 420, 100, 100, NULL), New;
    POINT Offset = {10, 20}, Origin = {0, 0};
    DWORD Trigger, Cloaked = 1;
    COLORREF Desktop;

    ok_long(SetFlag(Excluded, DWMWA_EXCLUDED_FROM_PEEK, TRUE), S_OK);
    ok(GetWindow(Owned, GW_OWNER) == Target, "wrong owner\n");
    ClientToScreen(Target, &Origin);
    Compose(20);
    CheckScreen("before", Origin.x + 100, Origin.y + 100, BLUE);
    CheckScreen("before", 600, 400, YELLOW);
    ok_long(Preview(TRUE, Target, NULL, 0, NULL), E_INVALIDARG);
    ok_long(Preview(TRUE, Target, NULL, 7, NULL), E_INVALIDARG);
    CheckScreen("wrong trigger", 600, 400, YELLOW);
    for (Trigger = 1; Trigger <= 6; ++Trigger)
    {
        ok_long(Preview(TRUE, Target, NULL, Trigger, NULL), S_OK);
        Compose(40);
        CheckScreen("target", Origin.x + 100, Origin.y + 100, BLUE);
        CheckScreen("owned", 840, 50, YELLOW);
        ok(ScreenColor(600, 400) != YELLOW, "trigger %lu: the other window shows\n", Trigger);
        ok(ScreenColor(850, 350) != YELLOW, "trigger %lu: the topmost window shows\n", Trigger);
        ok(ScreenColor(100, 70) != WHITE, "trigger %lu: the destination shows\n", Trigger);
        CheckScreen("excluded", 850, 470, YELLOW);
        ok(IsWindowVisible(Other), "the other window is hidden\n");
        ok_long(DwmGetWindowAttribute(Other, DWMWA_CLOAKED, &Cloaked, sizeof(Cloaked)), S_OK);
        ok(Cloaked == 0, "cloaked %lu\n", Cloaked);
        ok_long(Preview(FALSE, Target, NULL, Trigger, NULL), S_OK);
        Compose(60);
        CheckScreen("after", 600, 400, YELLOW);
        CheckScreen("after", 850, 350, YELLOW);
    }

    ok_long(Preview(TRUE, Target, NULL, 3, NULL), S_OK);
    Compose(40);
    Desktop = ScreenColor(600, 400);
    New = CreateSource(L"IconicYellow", 0, WS_POPUP | WS_VISIBLE, 920, 300, 60, 60, NULL);
    Compose(20);
    CheckScreen("new window", 950, 330, YELLOW);
    ok_long(Preview(TRUE, Other, NULL, 3, NULL), S_OK);
    Compose(40);
    CheckScreen("the other one", 600, 400, YELLOW);
    ok(ScreenColor(Origin.x + 100, Origin.y + 100) != BLUE, "the first target shows\n");
    ok(ScreenColor(840, 50) != YELLOW, "the window of the first target shows\n");
    ok_long(Preview(TRUE, NULL, NULL, 1, NULL), S_OK);
    Compose(40);
    CheckScreen("desktop", 600, 400, Desktop);
    ok(ScreenColor(Origin.x + 100, Origin.y + 100) != BLUE, "the first target shows\n");
    ok_long(Preview(FALSE, NULL, NULL, 1, NULL), S_OK);
    ok_long(Preview(FALSE, NULL, NULL, 1, NULL), S_OK);
    DestroyWindow(New);

    ShowWindow(Target, SW_MINIMIZE);
    Compose(40);
    ok(ScreenColor(Origin.x + 100, Origin.y + 100) != BLUE, "the minimized window shows\n");
    ok_long(Preview(TRUE, Target, NULL, 3, NULL), S_OK);
    Compose(40);
    CheckScreen("minimized", Origin.x + 100, Origin.y + 100, BLUE);
    ok(IsIconic(Target), "the window was restored\n");
    ok_long(Preview(FALSE, Target, NULL, 3, NULL), S_OK);
    ShowWindow(Target, SW_RESTORE);
    Compose(60);

    ThumbnailRequests = PreviewRequests = 0;
    SetFlag(Target, DWMWA_HAS_ICONIC_BITMAP, TRUE);
    SetFlag(Target, DWMWA_FORCE_ICONIC_REPRESENTATION, TRUE);
    ok_long(Preview(TRUE, Target, NULL, 3, NULL), S_OK);
    Compose(40);
    CheckRequests("iconic", 0, 1);
    CheckScreen("no bitmap yet", Origin.x + 100, Origin.y + 100, RGB(192, 192, 192));
    ok_long(SetPreview(Target, 100, 60, 0xffff00ff, &Offset, 0), S_OK);
    Compose(20);
    CheckScreen("bitmap", Origin.x + 12, Origin.y + 22, MAGENTA);
    CheckScreen("bitmap", Origin.x + 108, Origin.y + 78, MAGENTA);
    ok(ScreenColor(Origin.x + 150, Origin.y + 100) != BLUE, "the window shows beside its bitmap\n");
    ok_long(SetPreview(Target, 280, 150, 0xff00ffff, NULL, 1), S_OK);
    Compose(20);
    CheckScreen("bitmap in the frame", Origin.x + 2, Origin.y + 2, CYAN);
    CheckScreen("bitmap in the frame", Origin.x + 278, Origin.y + 148, CYAN);
    ok_long(Preview(FALSE, Target, NULL, 3, NULL), S_OK);
    Compose(60);
    CheckScreen("after", Origin.x + 100, Origin.y + 100, BLUE);
    ok_long(Preview(TRUE, Target, NULL, 3, NULL), S_OK);
    Compose(20);
    CheckRequests("again", 0, 1);
    DestroyWindow(Target);
    Compose(20);
    ok(ScreenColor(600, 400) != YELLOW, "the preview ended with its window\n");
    ok_long(Preview(FALSE, NULL, NULL, 3, NULL), S_OK);
    Compose(60);
    CheckScreen("end", 600, 400, YELLOW);
    DestroyWindow(Other);
    DestroyWindow(Topmost);
    DestroyWindow(Excluded);
}

START_TEST(iconic)
{
    WNDCLASSW Class = {0};
    PREVIEW Preview = (PREVIEW)GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), MAKEINTRESOURCEA(113));
    BOOL Enabled = FALSE, Wow64 = FALSE;
    HWND Dest, Source;

    if (DwmIsCompositionEnabled(&Enabled) != S_OK || !Enabled)
    {
        skip("no composition\n");
        return;
    }
    SetProcessDPIAware();
    Class.lpfnWndProc = SourceProc;
    Class.hbrBackground = CreateSolidBrush(BLUE);
    Class.lpszClassName = L"IconicBlue";
    RegisterClassW(&Class);
    Class.hbrBackground = CreateSolidBrush(YELLOW);
    Class.lpszClassName = L"IconicYellow";
    RegisterClassW(&Class);
    Class.lpfnWndProc = DefWindowProcW;
    Class.hbrBackground = GetStockObject(WHITE_BRUSH);
    Class.lpszClassName = L"IconicWhite";
    RegisterClassW(&Class);
    Dest = CreateSource(L"IconicWhite", 0, WS_POPUP | WS_VISIBLE, 20, 20, 400, 300, NULL);
    Source = CreateSource(L"IconicBlue", 0, WS_POPUP | WS_VISIBLE, SOURCE_X, SOURCE_Y, 300, 200, NULL);
    Compose(20);
    TestArguments(Source);
    DestroyWindow(Source);
    ThumbnailRequests = PreviewRequests = 0;
    TestIconic(Dest);
    TestHidden(Dest, TRUE);
    TestHidden(Dest, FALSE);
    TestHiddenStyles(Dest);
    ok(Preview != NULL, "no DwmpActivateLivePreview\n");
    if (IsWow64Process(GetCurrentProcess(), &Wow64) && Wow64)
        skip("Windows ignores the preview request of a 32-bit process\n");
    else if (Preview != NULL)
        TestPreview(Dest, Preview);
    DestroyWindow(Dest);
}
