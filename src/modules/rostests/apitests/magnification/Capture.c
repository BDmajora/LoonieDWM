/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests for the picture in a magnifier window and for full-screen magnification
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>
#include <magnification.h>

#define PATTERN_SIZE 256
#define LENS_X 310
#define LENS_Y 50
#define LENS_SIZE 200

static BOOL (WINAPI *pMagInitialize)(void);
static BOOL (WINAPI *pMagUninitialize)(void);
static BOOL (WINAPI *pMagSetWindowSource)(HWND, RECT);
static BOOL (WINAPI *pMagSetWindowTransform)(HWND, PMAGTRANSFORM);
static BOOL (WINAPI *pMagGetWindowTransform)(HWND, PMAGTRANSFORM);
static BOOL (WINAPI *pMagSetWindowFilterList)(HWND, DWORD, int, HWND *);
static BOOL (WINAPI *pMagSetImageScalingCallback)(HWND, MagImageScalingCallback);
static BOOL (WINAPI *pMagSetFullscreenTransform)(float, int, int);
static BOOL (WINAPI *pMagGetFullscreenTransform)(float *, int *, int *);
static BOOL (WINAPI *pMagSetFullscreenColorEffect)(PMAGCOLOREFFECT);
static BOOL (WINAPI *pMagGetFullscreenColorEffect)(PMAGCOLOREFFECT);
static BOOL (WINAPI *pMagShowSystemCursor)(BOOL);
static BOOL (WINAPI *pMagSetFullscreenUseBitmapSmoothing)(BOOL);
static BOOL (WINAPI *pMagSetLensUseBitmapSmoothing)(HWND, BOOL);
static BOOL (WINAPI *pMagSetInputTransform)(BOOL, const LPRECT, const LPRECT);

static ULONG g_Pixels[LENS_SIZE * LENS_SIZE];
static UINT g_Width, g_Height, g_Calls;

static LRESULT CALLBACK
PatternProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_PAINT)
    {
        COLORREF Color = (COLORREF)GetWindowLongPtrW(Window, GWLP_USERDATA);
        PAINTSTRUCT Paint;
        RECT Rect;
        HBRUSH Brush;
        HDC Dc = BeginPaint(Window, &Paint);
        LONG x, y;

        GetClientRect(Window, &Rect);
        Brush = CreateSolidBrush(Color);
        FillRect(Dc, &Rect, Brush);
        DeleteObject(Brush);
        for (y = 0; Color == CLR_INVALID && y < Rect.bottom; y += 8)
        {
            for (x = 0; x < Rect.right; x += 8)
            {
                RECT Cell = {x, y, x + 8, y + 8};

                Brush = CreateSolidBrush(RGB(x, y, 128));
                FillRect(Dc, &Cell, Brush);
                DeleteObject(Brush);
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
    MSG Message;
    int i;

    for (i = 0; i < 4; ++i)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        DwmFlush();
    }
}

static HWND
CreatePattern(LONG x, LONG y, LONG cx, LONG cy, COLORREF Color, DWORD ExStyle)
{
    HWND Window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | ExStyle, L"LensPattern", L"", WS_POPUP, x, y, cx,
                                  cy, NULL, NULL, NULL, NULL);

    SetWindowLongPtrW(Window, GWLP_USERDATA, (LONG_PTR)Color);
    ShowWindow(Window, SW_SHOWNA);
    UpdateWindow(Window);
    return Window;
}

/* The pattern's colour at a screen point, as 0xRRGGBB */
static ULONG
PatternAt(LONG x, LONG y)
{
    if (x < 0 || y < 0)
        return 0;
    return ((x & ~7) << 16) | ((y & ~7) << 8) | 128;
}

static BOOL
Near(ULONG A, ULONG B)
{
    return abs((int)((A >> 16) & 255) - (int)((B >> 16) & 255)) <= 2 &&
           abs((int)((A >> 8) & 255) - (int)((B >> 8) & 255)) <= 2 && abs((int)(A & 255) - (int)(B & 255)) <= 2;
}

static BOOL CALLBACK
Captured(HWND Window, void *Source, MAGIMAGEHEADER SourceHeader, void *Target, MAGIMAGEHEADER TargetHeader,
         RECT Unclipped, RECT Clipped, HRGN Dirty)
{
    UINT y;

    ++g_Calls;
    g_Width = SourceHeader.width;
    g_Height = SourceHeader.height;
    ok(SourceHeader.stride >= SourceHeader.width * 4, "stride %u\n", SourceHeader.stride);
    ok(SourceHeader.cbSize >= (SIZE_T)SourceHeader.stride * SourceHeader.height, "size %lu\n", (ULONG)SourceHeader.cbSize);
    ok(SourceHeader.format.Data1 == 0xf5c7ad2d, "format %#lx\n", SourceHeader.format.Data1);
    for (y = 0; y < LENS_SIZE && y < SourceHeader.height; ++y)
        memcpy(g_Pixels + y * LENS_SIZE, (BYTE *)Source + SourceHeader.offset + y * SourceHeader.stride,
               min(SourceHeader.width, LENS_SIZE) * 4);
    return TRUE;
}

/* A capture of another source first: the same source twice takes no new picture */
static void
Capture(HWND Lens, LONG x, LONG y)
{
    RECT Source = {x + 64, y, x + 64 + LENS_SIZE, y + LENS_SIZE};

    pMagSetWindowSource(Lens, Source);
    OffsetRect(&Source, -64, 0);
    FillMemory(g_Pixels, sizeof(g_Pixels), 0xee);
    g_Calls = 0;
    ok(pMagSetWindowSource(Lens, Source), "MagSetWindowSource failed\n");
    ok(g_Calls == 1, "%u pictures\n", g_Calls);
    ok(g_Width == LENS_SIZE && g_Height == LENS_SIZE, "picture of %u x %u\n", g_Width, g_Height);
}

static ULONG
Lens(LONG x, LONG y)
{
    return g_Pixels[y * LENS_SIZE + x] & 0xffffff;
}

#define ok_lens(x, y, Expected) \
    ok(Near(Lens(x, y), Expected), "%s: %d,%d is %06lx, expected %06lx\n", Name, x, y, Lens(x, y), (ULONG)(Expected))

static void
TestLens(void)
{
    HWND Pattern = CreatePattern(0, 0, PATTERN_SIZE, PATTERN_SIZE, CLR_INVALID, 0);
    HWND Host = CreatePattern(LENS_X - 10, LENS_Y - 10, LENS_SIZE + 20, LENS_SIZE + 20, RGB(0, 255, 0), WS_EX_LAYERED);
    HWND Top, List[25], Window;
    MAGTRANSFORM Transform = {{{2, 0, 0}, {0, 2, 0}, {0, 0, 1}}}, Out;
    MAGTRANSFORM Shifted = {{{2, 0, 20}, {0, 2, 0}, {0, 0, 1}}}, Turned = {{{0, -1, 60}, {1, 0, 0}, {0, 0, 1}}};
    RECT Source = {0, 0, LENS_SIZE, LENS_SIZE};
    const char *Name;
    ULONG Affinity;
    int i;

    SetLayeredWindowAttributes(Host, 0, 255, LWA_ALPHA);
    Window = CreateWindowW(WC_MAGNIFIERW, L"", WS_CHILD | WS_VISIBLE, 10, 10, LENS_SIZE, LENS_SIZE, Host, NULL, NULL, NULL);
    ok(Window != NULL, "no lens\n");
    ok(pMagSetImageScalingCallback(Window, Captured), "no callback\n");
    Settle();

    Name = "identity";
    Capture(Window, 16, 16);
    ok_lens(0, 0, PatternAt(16, 16));
    ok_lens(100, 60, PatternAt(116, 76));
    ok_lens(199, 199, PatternAt(215, 215));

    Name = "off the screen";
    Capture(Window, -50, -50);
    ok_lens(10, 10, 0);
    ok_lens(49, 100, 0);
    ok_lens(100, 100, PatternAt(50, 50));

    Name = "window above";
    Top = CreatePattern(16, 16, 30, 30, RGB(255, 0, 0), 0);
    Settle();
    Capture(Window, 16, 16);
    ok_lens(5, 5, 0xff0000);
    ok_lens(29, 29, 0xff0000);
    ok_lens(30, 5, PatternAt(46, 21));

    Name = "excluded";
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 1, &Top), "filter list refused\n");
    Capture(Window, 16, 16);
    ok_lens(5, 5, PatternAt(21, 21));
    ok_lens(29, 29, PatternAt(45, 45));
    ok_lens(30, 5, PatternAt(46, 21));

    Name = "include mode";
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_INCLUDE, 1, &Top), "filter list refused\n");
    Capture(Window, 16, 16);
    ok_lens(5, 5, PatternAt(21, 21));
    ok_lens(30, 5, PatternAt(46, 21));

    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 0, NULL), "filter list refused\n");
    Name = "protected";
    for (Affinity = 1; Affinity <= 0x11; Affinity += 0x10)
    {
        SetWindowDisplayAffinity(Top, Affinity);
        Settle();
        Capture(Window, 16, 16);
        ok_lens(5, 5, 0);
        ok_lens(30, 5, PatternAt(46, 21));
    }
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 1, &Top), "filter list refused\n");
    Name = "protected and excluded";
    Capture(Window, 16, 16);
    ok_lens(5, 5, PatternAt(21, 21));
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 0, NULL), "filter list refused\n");
    DestroyWindow(Top);

    Name = "half transparent";
    Top = CreatePattern(16, 16, 30, 30, RGB(255, 0, 0), WS_EX_LAYERED);
    SetLayeredWindowAttributes(Top, 0, 128, LWA_ALPHA);
    Settle();
    Capture(Window, 16, 16);
    ok_lens(5, 5, 0x880840);
    ok_lens(30, 5, PatternAt(46, 21));
    DestroyWindow(Top);

    Name = "under the lens";
    Top = CreatePattern(LENS_X - 10, LENS_Y - 10, 100, 100, RGB(0, 0, 255), 0);
    SetWindowPos(Top, Host, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Settle();
    Capture(Window, LENS_X, LENS_Y);
    ok_lens(5, 5, 0x0000ff);
    ok_lens(89, 89, 0x0000ff);
    DestroyWindow(Top);
    Settle();

    for (i = 0; i < (int)_countof(List); ++i)
        List[i] = CreatePattern(600 + 10 * i, 300, 8, 8, 0, 0);
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 22, List), "22 windows refused\n");
    ok(!pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 25, List), "25 windows accepted\n");
    SetLastError(0xdeadbeef);
    ok(!pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, -1, List), "-1 windows accepted\n");
    ok(!pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 1, NULL), "no list accepted\n");
    ok_err(ERROR_INVALID_PARAMETER);
    ok(pMagSetWindowFilterList(Window, 2, 1, List), "mode 2 refused\n");
    ok(pMagSetWindowFilterList(Window, MW_FILTERMODE_EXCLUDE, 0, NULL), "filter list refused\n");
    for (i = 0; i < (int)_countof(List); ++i)
        DestroyWindow(List[i]);

    Name = "twice";
    ok(pMagSetWindowTransform(Window, &Transform), "transform refused\n");
    Capture(Window, 16, 16);
    ok_lens(0, 0, PatternAt(16, 16));
    ok_lens(15, 0, PatternAt(23, 16));
    ok_lens(16, 0, PatternAt(24, 16));
    ok_lens(100, 60, PatternAt(66, 46));
    ok_lens(199, 199, PatternAt(115, 115));

    g_Calls = 0;
    pMagSetWindowSource(Window, Source);
    ok(g_Calls == 1, "%u pictures\n", g_Calls);
    pMagSetWindowSource(Window, Source);
    ok(g_Calls == 2, "the same source: %u\n", g_Calls);
    InvalidateRect(Window, NULL, FALSE);
    UpdateWindow(Window);
    ok(g_Calls == 3, "a repaint: %u\n", g_Calls);
    pMagSetWindowTransform(Window, &Transform);
    ok(g_Calls == 4, "the same transform: %u\n", g_Calls);
    pMagSetWindowTransform(Window, &Shifted);
    ok(g_Calls == 5, "another transform: %u\n", g_Calls);
    ok(pMagSetWindowTransform(Window, &Turned), "a turned lens is refused\n");
    ok(g_Calls == 6, "a turned one: %u\n", g_Calls);
    ok(pMagGetWindowTransform(Window, &Out) && !memcmp(&Out, &Turned, sizeof(Out)), "the turned transform was not kept\n");
    ok(pMagSetLensUseBitmapSmoothing(Window, TRUE), "smoothing refused\n");
    ok(!pMagSetLensUseBitmapSmoothing(Pattern, TRUE), "smoothing of another window\n");

    DestroyWindow(Host);
    DestroyWindow(Pattern);
}

static ULONG g_Row[320];

static void
ReadRow(LONG y)
{
    BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER), _countof(g_Row), -1, 1, 32}};
    HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen);
    PULONG Bits;
    HBITMAP Bitmap = CreateDIBSection(Screen, &Info, DIB_RGB_COLORS, (void **)&Bits, NULL, 0);
    HGDIOBJ Old = SelectObject(Memory, Bitmap);
    UINT i;

    Settle();
    BitBlt(Memory, 0, 0, _countof(g_Row), 1, Screen, 0, y, SRCCOPY);
    GdiFlush();
    for (i = 0; i < _countof(g_Row); ++i)
        g_Row[i] = Bits[i] & 0xffffff;
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteDC(Memory);
    ReleaseDC(NULL, Screen);
}

#define ok_row(x, Expected) \
    ok(Near(g_Row[x], Expected), "%s: %d is %06lx, expected %06lx\n", Name, x, g_Row[x], (ULONG)(Expected))

static void
TestFullScreen(void)
{
    static const float Refused[] = {0.0f, -1.0f, 0.5f, 0.99f, 4097.0f}, Accepted[] = {1.0f, 1.5f, 16.0f, 4096.0f};
    MAGCOLOREFFECT Identity = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, 1, 0}, {0, 0, 0, 0, 1}}};
    MAGCOLOREFFECT Inverted = {{{-1, 0, 0, 0, 0}, {0, -1, 0, 0, 0}, {0, 0, -1, 0, 0}, {0, 0, 0, 1, 0}, {1, 1, 1, 0, 1}}};
    MAGCOLOREFFECT Add = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, 1, 0}, {.5f, .25f, 0, 0, 1}}};
    MAGCOLOREFFECT Swap = {{{0, 0, 1, 0, 0}, {0, 1, 0, 0, 0}, {1, 0, 0, 0, 0}, {0, 0, 0, 1, 0}, {0, 0, 0, 0, 1}}}, Out;
    HWND Pattern = CreatePattern(0, 0, PATTERN_SIZE, PATTERN_SIZE, CLR_INVALID, 0), Window;
    RECT Rect = {0, 0, 100, 100}, Bounds;
    float Level;
    int X, Y;
    UINT i;
    const char *Name;
    POINT Point;
    HDC Dc;

    SetCursorPos(400, 400);
    for (i = 0; i < _countof(Refused); ++i)
    {
        SetLastError(0xdeadbeef);
        ok(!pMagSetFullscreenTransform(Refused[i], 0, 0), "level %d/100 accepted\n", (int)(Refused[i] * 100));
        ok_err(ERROR_INVALID_PARAMETER);
    }
    for (i = 0; i < _countof(Accepted); ++i)
        ok(pMagSetFullscreenTransform(Accepted[i], 0, 0), "level %d/100 refused\n", (int)(Accepted[i] * 100));

    Name = "level 2";
    ok(pMagSetFullscreenTransform(2.0f, 10, 20), "level 2 refused\n");
    ok(pMagGetFullscreenTransform(&Level, &X, &Y) && Level == 2.0f && X == 10 && Y == 20, "level %d/100 at %d,%d\n",
       (int)(Level * 100), X, Y);
    ReadRow(20);
    ok_row(0, PatternAt(10, 30));
    ok_row(11, PatternAt(15, 30));
    ok_row(12, PatternAt(16, 30));
    ok_row(200, PatternAt(110, 30));
    Point.x = Point.y = 100;
    SetCursorPos(100, 100);
    GetCursorPos(&Point);
    ok(Point.x == 100 && Point.y == 100, "the pointer is at %ld,%ld\n", Point.x, Point.y);
    ok(WindowFromPoint(Point) == Pattern, "another window under the pointer\n");
    SetCursorPos(400, 400);
    Dc = GetDC(Pattern);
    ok(GetPixel(Dc, 100, 100) == RGB(96, 96, 128), "the window's own picture: %06lx\n", GetPixel(Dc, 100, 100));
    ReleaseDC(Pattern, Dc);

    Name = "level 1.5";
    ok(pMagSetFullscreenTransform(1.5f, 0, 0), "level 1.5 refused\n");
    ReadRow(20);
    ok_row(11, PatternAt(7, 13));
    ok_row(12, PatternAt(8, 13));
    ok_row(300, PatternAt(200, 13));

    Name = "off the screen";
    ok(pMagSetFullscreenTransform(2.0f, -10, -20), "negative offsets refused\n");
    ok(pMagGetFullscreenTransform(&Level, &X, &Y) && X == -10 && Y == -20, "at %d,%d\n", X, Y);
    ReadRow(60);
    ok_row(19, 0);
    ok_row(20, PatternAt(0, 10));
    ok_row(200, PatternAt(90, 10));
    ReadRow(20);
    ok_row(200, 0);
    ok(pMagSetFullscreenTransform(2.0f, 30000, 30000), "large offsets refused\n");
    ReadRow(20);
    ok_row(200, 0);

    Name = "level 1 moved";
    ok(pMagSetFullscreenTransform(1.0f, 16, 24), "level 1 refused\n");
    ok(pMagGetFullscreenTransform(&Level, &X, &Y) && Level == 1.0f && X == 16 && Y == 24, "at %d,%d\n", X, Y);
    ReadRow(20);
    ok_row(0, PatternAt(0, 20));
    ok_row(200, PatternAt(200, 20));

    Name = "protected";
    ok(pMagSetFullscreenTransform(2.0f, 0, 0), "level 2 refused\n");
    Window = CreatePattern(40, 0, 40, 40, RGB(255, 0, 0), 0);
    ReadRow(20);
    ok_row(79, PatternAt(39, 10));
    ok_row(80, 0xff0000);
    ok_row(159, 0xff0000);
    ok_row(160, PatternAt(80, 10));
    GetWindowRect(Window, &Bounds);
    ok(Bounds.left == 40 && Bounds.right == 80, "the window is at %ld to %ld\n", Bounds.left, Bounds.right);
    SetWindowDisplayAffinity(Window, WDA_MONITOR);
    ReadRow(20);
    ok_row(50, PatternAt(25, 10));
    ok_row(79, PatternAt(39, 10));
    ok_row(80, 0);
    ok_row(159, 0);
    ok_row(160, PatternAt(80, 10));
    DestroyWindow(Window);

    Name = "inverted";
    ok(pMagSetFullscreenTransform(1.0f, 0, 0), "level 1 refused\n");
    ok(pMagSetFullscreenColorEffect(&Inverted), "colour effect refused\n");
    ok(pMagGetFullscreenColorEffect(&Out) && !memcmp(&Out, &Inverted, sizeof(Out)), "another colour effect\n");
    ReadRow(20);
    ok_row(100, 0xffffff ^ PatternAt(100, 20));
    Name = "add";
    ok(pMagSetFullscreenColorEffect(&Add), "colour effect refused\n");
    ReadRow(20);
    ok_row(16, 0x905080);
    ok_row(200, 0xff5080);
    Name = "swap";
    ok(pMagSetFullscreenColorEffect(&Swap), "colour effect refused\n");
    ReadRow(20);
    ok_row(100, 0x801060);
    Name = "none";
    ok(pMagSetFullscreenColorEffect(&Identity), "identity refused\n");
    ok(!pMagSetFullscreenColorEffect(NULL), "no colour effect accepted\n");
    ReadRow(20);
    ok_row(100, PatternAt(100, 20));

    ok(pMagSetFullscreenUseBitmapSmoothing(TRUE), "smoothing refused\n");
    ok(pMagSetFullscreenUseBitmapSmoothing(FALSE), "smoothing refused\n");
    ok(!pMagSetInputTransform(TRUE, &Rect, &Rect), "input transform without UI access\n");
    ok(pMagSetInputTransform(FALSE, &Rect, &Rect), "no input transform refused\n");
    ok(pMagShowSystemCursor(FALSE), "the pointer stays\n");
    ok(pMagShowSystemCursor(TRUE), "the pointer does not come back\n");

    Name = "uninitialized";
    ok(pMagSetFullscreenTransform(2.0f, 0, 0), "level 2 refused\n");
    ReadRow(20);
    ok_row(200, PatternAt(100, 10));
    pMagUninitialize();
    ReadRow(20);
    ok_row(200, PatternAt(200, 20));
    Level = 5;
    ok(!pMagGetFullscreenTransform(&Level, &X, &Y), "a transform without MagInitialize\n");
    ok(!pMagSetFullscreenTransform(2.0f, 0, 0), "a transform is accepted without MagInitialize\n");
    ok(pMagInitialize(), "MagInitialize failed\n");
    ok(pMagGetFullscreenTransform(&Level, &X, &Y) && Level == 1.0f && X == 0 && Y == 0, "level %d/100 at %d,%d\n",
       (int)(Level * 100), X, Y);
    DestroyWindow(Pattern);
}

static BOOL
Load(void)
{
    HMODULE Module = LoadLibraryW(L"magnification.dll");

    if (Module == NULL)
        return FALSE;
#define LOAD(Function) \
    if ((p##Function = (void *)GetProcAddress(Module, #Function)) == NULL) \
        return FALSE
    LOAD(MagInitialize);
    LOAD(MagUninitialize);
    LOAD(MagSetWindowSource);
    LOAD(MagSetWindowTransform);
    LOAD(MagGetWindowTransform);
    LOAD(MagSetWindowFilterList);
    LOAD(MagSetImageScalingCallback);
    LOAD(MagSetFullscreenTransform);
    LOAD(MagGetFullscreenTransform);
    LOAD(MagSetFullscreenColorEffect);
    LOAD(MagGetFullscreenColorEffect);
    LOAD(MagShowSystemCursor);
    LOAD(MagSetFullscreenUseBitmapSmoothing);
    LOAD(MagSetLensUseBitmapSmoothing);
    LOAD(MagSetInputTransform);
#undef LOAD
    return TRUE;
}

START_TEST(Capture)
{
    WNDCLASSW Class = {0};

    if (!Load())
    {
        ok(FALSE, "magnification.dll lacks a function\n");
        return;
    }
    SetProcessDPIAware();
    Class.lpfnWndProc = PatternProc;
    Class.lpszClassName = L"LensPattern";
    Class.hInstance = GetModuleHandleW(NULL);
    RegisterClassW(&Class);
    ok(!pMagSetFullscreenTransform(2.0f, 0, 0), "a transform is accepted without MagInitialize\n");
    if (!pMagInitialize())
    {
        ok(FALSE, "MagInitialize failed\n");
        return;
    }
    TestLens();
    TestFullScreen();
    pMagUninitialize();
}
