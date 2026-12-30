/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for the thumbnails of DwmRegisterThumbnail
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <winuser.h>
#include <wingdi.h>
#include <dwmapi.h>

#define RED RGB(255, 0, 0)
#define GREEN RGB(0, 255, 0)
#define BLUE RGB(0, 0, 255)
#define WHITE RGB(255, 255, 255)

#define DEST_X 20
#define DEST_Y 20

static COLORREF LeftColor = RED;

static LRESULT CALLBACK
HalvesProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    PAINTSTRUCT Paint;
    RECT Client, Half;
    HBRUSH Brush;
    HDC Dc;

    switch (Message)
    {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            Dc = BeginPaint(Window, &Paint);
            GetClientRect(Window, &Client);
            Half = Client;
            Half.right = Client.right / 2;
            Brush = CreateSolidBrush(LeftColor);
            FillRect(Dc, &Half, Brush);
            DeleteObject(Brush);
            Half.left = Half.right;
            Half.right = Client.right;
            Brush = CreateSolidBrush(GREEN);
            FillRect(Dc, &Half, Brush);
            DeleteObject(Brush);
            EndPaint(Window, &Paint);
            return 0;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static HWND
CreateHalves(DWORD ExStyle, DWORD Style, int x, int y, int Width, int Height)
{
    return CreateWindowExW(ExStyle, L"ThumbnailHalves", L"", Style, x, y, Width, Height, NULL, NULL, NULL, NULL);
}

static void
Compose(void)
{
    MSG Message;
    int Frame;

    for (Frame = 0; Frame < 6; ++Frame)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&Message);
            DispatchMessageW(&Message);
        }
        DwmFlush();
    }
}

#define CheckScreen(What, x, y, Expected) CheckScreen_(__LINE__, What, x, y, Expected)
static void
CheckScreen_(int Line, const char *What, int x, int y, COLORREF Expected)
{
    HDC Screen = GetDC(NULL);
    COLORREF Color = GetPixel(Screen, x, y);
    BOOL Near = abs(GetRValue(Color) - GetRValue(Expected)) <= 1 && abs(GetGValue(Color) - GetGValue(Expected)) <= 1 &&
                abs(GetBValue(Color) - GetBValue(Expected)) <= 1;

    ReleaseDC(NULL, Screen);
    ok_(__FILE__, Line)(Near, "%s: %d,%d is %06lx, expected %06lx\n", What, x, y, Color, Expected);
}

/* The colours in the middle of the left and of the right half of a rectangle of the destination */
#define CheckHalves(What, Left, Top, Right, Bottom, First, Second) \
    do \
    { \
        CheckScreen(What, DEST_X + (Left) + ((Right) - (Left)) / 4, DEST_Y + ((Top) + (Bottom)) / 2, First); \
        CheckScreen(What, DEST_X + (Right) - ((Right) - (Left)) / 4, DEST_Y + ((Top) + (Bottom)) / 2, Second); \
    } while (0)

static HRESULT
Place(HTHUMBNAIL Thumbnail, LONG Left, LONG Top, LONG Right, LONG Bottom)
{
    DWM_THUMBNAIL_PROPERTIES Properties = {DWM_TNP_RECTDESTINATION};

    SetRect(&Properties.rcDestination, Left, Top, Right, Bottom);
    return DwmUpdateThumbnailProperties(Thumbnail, &Properties);
}

static HRESULT
Take(HTHUMBNAIL Thumbnail, LONG Left, LONG Top, LONG Right, LONG Bottom)
{
    DWM_THUMBNAIL_PROPERTIES Properties = {DWM_TNP_RECTSOURCE};

    SetRect(&Properties.rcSource, Left, Top, Right, Bottom);
    return DwmUpdateThumbnailProperties(Thumbnail, &Properties);
}

static HRESULT
Set(HTHUMBNAIL Thumbnail, DWORD Flag, DWORD Value)
{
    DWM_THUMBNAIL_PROPERTIES Properties = {Flag};

    Properties.opacity = (BYTE)Value;
    Properties.fVisible = Value;
    Properties.fSourceClientAreaOnly = Value;
    return DwmUpdateThumbnailProperties(Thumbnail, &Properties);
}

#define CheckSize(What, Thumbnail, Width, Height) CheckSize_(__LINE__, What, Thumbnail, Width, Height)
static void
CheckSize_(int Line, const char *What, HTHUMBNAIL Thumbnail, LONG Width, LONG Height)
{
    SIZE Size = {-1, -1};
    HRESULT Result = DwmQueryThumbnailSourceSize(Thumbnail, &Size);

    ok_(__FILE__, Line)(Result == S_OK, "%s: size %#lx\n", What, Result);
    ok_(__FILE__, Line)(Size.cx == Width && Size.cy == Height, "%s: size %ldx%ld, expected %ldx%ld\n", What, Size.cx,
                        Size.cy, Width, Height);
}

static void
TestArguments(HWND Dest, HWND Source)
{
    HTHUMBNAIL Thumbnail = (HTHUMBNAIL)0x1234, Other = NULL;
    HWND Child = CreateWindowW(L"static", L"", WS_CHILD, 0, 0, 10, 10, Source, NULL, NULL, NULL);
    HWND Messages = CreateWindowW(L"static", L"", 0, 0, 0, 10, 10, HWND_MESSAGE, NULL, NULL, NULL);
    HWND Gone = CreateWindowW(L"static", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    DWM_THUMBNAIL_PROPERTIES Properties = {0};
    SIZE Size = {-1, -1};

    DestroyWindow(Gone);
    ok_long(DwmRegisterThumbnail(NULL, Source, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, NULL, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, Dest, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, Child, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Child, Source, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Gone, Source, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, Gone, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, Messages, &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(Dest, GetDesktopWindow(), &Thumbnail), E_INVALIDARG);
    ok_long(DwmRegisterThumbnail(GetDesktopWindow(), Source, &Thumbnail), E_INVALIDARG);
    ok_ptr(Thumbnail, (HTHUMBNAIL)0x1234);

    ok_long(DwmUnregisterThumbnail(NULL), E_INVALIDARG);
    ok_long(DwmUnregisterThumbnail((HTHUMBNAIL)0x1234), E_INVALIDARG);
    ok_long(DwmQueryThumbnailSourceSize(NULL, &Size), E_INVALIDARG);
    ok_long(DwmQueryThumbnailSourceSize((HTHUMBNAIL)0x1234, &Size), E_INVALIDARG);
    ok_long(Size.cx, -1);
    Properties.dwFlags = DWM_TNP_VISIBLE;
    ok_long(DwmUpdateThumbnailProperties((HTHUMBNAIL)0x1234, &Properties), E_INVALIDARG);

    ok_long(DwmRegisterThumbnail(Dest, Source, &Thumbnail), S_OK);
    ok_long(DwmRegisterThumbnail(Dest, Source, &Other), S_OK);
    ok(Thumbnail != NULL && Other != NULL, "handles %p and %p\n", Thumbnail, Other);
    ok(Thumbnail != Other, "the same handle twice, %p\n", Other);
    ok_long(DwmQueryThumbnailSourceSize(Thumbnail, NULL), E_INVALIDARG);
    ok_long(DwmUpdateThumbnailProperties(Thumbnail, NULL), E_INVALIDARG);
    Properties.dwFlags = 0;
    ok_long(DwmUpdateThumbnailProperties(Thumbnail, &Properties), E_INVALIDARG);
    Properties.dwFlags = 0x20;
    ok_long(DwmUpdateThumbnailProperties(Thumbnail, &Properties), S_OK);
    Properties.dwFlags = 0x80000000;
    ok_long(DwmUpdateThumbnailProperties(Thumbnail, &Properties), S_OK);
    ok_long(Place(Thumbnail, 100, 100, 50, 50), E_INVALIDARG);
    ok_long(Take(Thumbnail, 50, 0, 20, 10), E_INVALIDARG);
    ok_long(DwmUnregisterThumbnail(Other), S_OK);
    ok_long(DwmUnregisterThumbnail(Other), E_INVALIDARG);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    ok_long(DwmUpdateThumbnailProperties(Thumbnail, &Properties), E_INVALIDARG);
    ok_long(DwmQueryThumbnailSourceSize(Thumbnail, &Size), E_INVALIDARG);
    DestroyWindow(Child);
    DestroyWindow(Messages);
}

static void
TestProperties(HWND Dest, HWND Source)
{
    HTHUMBNAIL Thumbnail = NULL;

    ok_long(DwmRegisterThumbnail(Dest, Source, &Thumbnail), S_OK);
    Compose();
    CheckHalves("registered alone", 50, 50, 250, 150, WHITE, WHITE);
    ok_long(Place(Thumbnail, 50, 50, 250, 150), S_OK);
    Compose();
    CheckHalves("placed", 50, 50, 250, 150, RED, GREEN);
    CheckScreen("left of it", DEST_X + 48, DEST_Y + 100, WHITE);
    CheckScreen("its left edge", DEST_X + 50, DEST_Y + 100, RED);
    CheckScreen("its right edge", DEST_X + 249, DEST_Y + 100, GREEN);
    CheckScreen("right of it", DEST_X + 251, DEST_Y + 100, WHITE);
    CheckScreen("below it", DEST_X + 100, DEST_Y + 151, WHITE);

    ok_long(Set(Thumbnail, DWM_TNP_VISIBLE, FALSE), S_OK);
    Compose();
    CheckHalves("not visible", 50, 50, 250, 150, WHITE, WHITE);
    ok_long(Set(Thumbnail, DWM_TNP_VISIBLE, TRUE), S_OK);
    ok_long(Set(Thumbnail, DWM_TNP_OPACITY, 128), S_OK);
    Compose();
    CheckHalves("half opaque", 50, 50, 250, 150, RGB(255, 127, 127), RGB(127, 255, 127));
    ok_long(Set(Thumbnail, DWM_TNP_OPACITY, 0), S_OK);
    Compose();
    CheckHalves("transparent", 50, 50, 250, 150, WHITE, WHITE);
    ok_long(Set(Thumbnail, DWM_TNP_OPACITY, 255), S_OK);

    ok_long(Take(Thumbnail, 100, 0, 200, 100), S_OK);
    Compose();
    CheckHalves("right half of the source", 50, 50, 250, 150, GREEN, GREEN);
    ok_long(Take(Thumbnail, -200, 0, 200, 100), S_OK);
    Compose();
    CheckScreen("before the source", DEST_X + 100, DEST_Y + 100, WHITE);
    CheckScreen("the start of the source", DEST_X + 175, DEST_Y + 100, RED);
    CheckScreen("the end of more than the source", DEST_X + 240, DEST_Y + 100, GREEN);
    ok_long(Take(Thumbnail, 0, 0, 0, 0), S_OK);
    Compose();
    CheckHalves("nothing of the source", 50, 50, 250, 150, WHITE, WHITE);
    ok_long(Take(Thumbnail, 0, 0, 200, 100), S_OK);

    ok_long(Place(Thumbnail, 0, 0, 100, 200), S_OK);
    Compose();
    CheckHalves("tall", 0, 0, 100, 200, RED, GREEN);
    CheckScreen("the top of tall", DEST_X + 25, DEST_Y + 2, RED);
    CheckScreen("the end of tall", DEST_X + 25, DEST_Y + 197, RED);
    ok_long(Place(Thumbnail, 300, 200, 900, 500), S_OK);
    Compose();
    CheckScreen("past the window", DEST_X + 390, DEST_Y + 290, RED);
    ok_long(Place(Thumbnail, 0, 0, 0, 0), S_OK);
    Compose();
    CheckHalves("placed nowhere", 0, 0, 100, 200, WHITE, WHITE);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
}

static void
TestSource(HWND Dest, HWND Source)
{
    HTHUMBNAIL Thumbnail = NULL;
    BOOL Cloak = TRUE;
    HWND Cover;

    ok_long(DwmRegisterThumbnail(Dest, Source, &Thumbnail), S_OK);
    ok_long(Place(Thumbnail, 50, 50, 250, 150), S_OK);
    CheckSize("popup", Thumbnail, 200, 100);
    Compose();
    LeftColor = BLUE;
    InvalidateRect(Source, NULL, FALSE);
    Compose();
    CheckHalves("repainted", 50, 50, 250, 150, BLUE, GREEN);
    LeftColor = RED;
    InvalidateRect(Source, NULL, FALSE);

    Cover = CreateWindowW(L"static", L"", WS_POPUP | WS_VISIBLE, 500, 20, 200, 100, NULL, NULL, NULL, NULL);
    Compose();
    CheckHalves("covered", 50, 50, 250, 150, RED, GREEN);
    DestroyWindow(Cover);

    SetWindowPos(Source, NULL, -3000, 20, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    Compose();
    CheckHalves("off the screen", 50, 50, 250, 150, RED, GREEN);
    SetWindowPos(Source, NULL, 500, 20, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    ok_long(DwmSetWindowAttribute(Source, DWMWA_CLOAK, &Cloak, sizeof(Cloak)), S_OK);
    Compose();
    CheckHalves("cloaked", 50, 50, 250, 150, RED, GREEN);
    Cloak = FALSE;
    ok_long(DwmSetWindowAttribute(Source, DWMWA_CLOAK, &Cloak, sizeof(Cloak)), S_OK);

    SetWindowPos(Source, NULL, 0, 0, 300, 100, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(Source, NULL, FALSE);
    Compose();
    CheckSize("resized", Thumbnail, 300, 100);
    CheckHalves("resized", 50, 50, 250, 150, RED, GREEN);
    SetWindowPos(Source, NULL, 0, 0, 200, 100, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(Source, NULL, FALSE);
    Compose();

    SetWindowLongW(Source, GWL_EXSTYLE, WS_EX_LAYERED);
    SetLayeredWindowAttributes(Source, 0, 128, LWA_ALPHA);
    InvalidateRect(Source, NULL, FALSE);
    Compose();
    CheckHalves("translucent source", 50, 50, 250, 150, RED, GREEN);
    SetLayeredWindowAttributes(Source, RED, 255, LWA_COLORKEY);
    InvalidateRect(Source, NULL, FALSE);
    Compose();
    CheckHalves("source with a color key", 50, 50, 250, 150, WHITE, GREEN);
    SetLayeredWindowAttributes(Source, GREEN, 255, LWA_COLORKEY);
    Compose();
    CheckHalves("another color key without a repaint", 50, 50, 250, 150, RED, WHITE);
    SetWindowLongW(Source, GWL_EXSTYLE, 0);
    InvalidateRect(Source, NULL, FALSE);
    SetWindowRgn(Source, CreateRectRgn(100, 0, 200, 100), TRUE);
    Compose();
    CheckHalves("source with a region", 50, 50, 250, 150, WHITE, GREEN);
    SetWindowRgn(Source, NULL, TRUE);
    InvalidateRect(Source, NULL, FALSE);
    Compose();

    ShowWindow(Source, SW_HIDE);
    Compose();
    CheckSize("hidden", Thumbnail, 200, 118);
    ShowWindow(Source, SW_SHOWNA);
    InvalidateRect(Source, NULL, FALSE);
    Compose();
    CheckSize("shown again", Thumbnail, 200, 100);
    CheckHalves("shown again", 50, 50, 250, 150, RED, GREEN);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    Compose();
    CheckHalves("unregistered", 50, 50, 250, 150, WHITE, WHITE);
}

static void
TestFramedSource(HWND Dest)
{
    HWND Framed = CreateHalves(0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 500, 300, 300, 200);
    HTHUMBNAIL Thumbnail = NULL;
    RECT Client, Frame;
    BOOL Disable = TRUE;
    POINT Origin = {0, 0};
    LONG Width, Height;

    ok_long(DwmSetWindowAttribute(Framed, DWMWA_TRANSITIONS_FORCEDISABLED, &Disable, sizeof(Disable)), S_OK);
    Compose();
    GetClientRect(Framed, &Client);
    ok_long(DwmGetWindowAttribute(Framed, DWMWA_EXTENDED_FRAME_BOUNDS, &Frame, sizeof(Frame)), S_OK);
    Width = Frame.right - Frame.left;
    Height = Frame.bottom - Frame.top;
    ok(Height > Client.bottom, "frame %ld, client %ld\n", Height, Client.bottom);

    ok_long(DwmRegisterThumbnail(Dest, Framed, &Thumbnail), S_OK);
    CheckSize("framed", Thumbnail, Width, Height);
    ok_long(Place(Thumbnail, 0, 0, Width, Height), S_OK);
    Compose();
    CheckHalves("framed", 0, 0, Width, Height, RED, GREEN);
    ClientToScreen(Framed, &Origin);
    CheckScreen("bottom of the client in the frame", DEST_X + Width / 4, DEST_Y + Origin.y + Client.bottom - Frame.top - 2, RED);
    {
        HDC Screen = GetDC(NULL);
        COLORREF Caption = GetPixel(Screen, DEST_X + Width / 2, DEST_Y + 6);

        ok(Caption != RED && Caption != GREEN && Caption != WHITE, "the caption is %06lx\n", Caption);
        ReleaseDC(NULL, Screen);
    }

    ok_long(Set(Thumbnail, DWM_TNP_SOURCECLIENTAREAONLY, TRUE), S_OK);
    CheckSize("client area", Thumbnail, Client.right, Client.bottom);
    Compose();
    CheckHalves("client area", 0, 0, Width, Height, RED, GREEN);
    CheckScreen("top of the client area", DEST_X + Width / 4, DEST_Y + 4, RED);

    ShowWindow(Framed, SW_SHOWMINNOACTIVE);
    Compose();
    CheckSize("minimized client area", Thumbnail, Client.right, Client.bottom);
    CheckHalves("minimized client area", 0, 0, Width, Height, RED, GREEN);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    ok_long(DwmRegisterThumbnail(Dest, Framed, &Thumbnail), S_OK);
    CheckSize("registered while minimized", Thumbnail, Width, Height);
    ok_long(Place(Thumbnail, 0, 0, Width, Height), S_OK);
    Compose();
    CheckHalves("registered while minimized", 0, 0, Width, Height, RED, GREEN);
    DestroyWindow(Framed);
    Compose();
    CheckHalves("destroyed", 0, 0, Width, Height, WHITE, WHITE);
    ok_long(DwmUnregisterThumbnail(Thumbnail), E_INVALIDARG);
}

static LRESULT CALLBACK
ColumnsProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    PAINTSTRUCT Paint;
    RECT Client, Column;
    HDC Dc;

    if (Message == WM_ERASEBKGND)
        return 1;
    if (Message != WM_PAINT)
        return DefWindowProcW(Window, Message, wParam, lParam);
    Dc = BeginPaint(Window, &Paint);
    GetClientRect(Window, &Client);
    FillRect(Dc, &Client, GetStockObject(BLACK_BRUSH));
    for (Column = Client; Column.left < Client.right; Column.left += 4)
    {
        Column.right = Column.left + 1;
        FillRect(Dc, &Column, GetStockObject(WHITE_BRUSH));
    }
    EndPaint(Window, &Paint);
    return 0;
}

/* A thumbnail averages the source pixels that it covers */
static void
TestScaling(HWND Dest)
{
    HWND Columns = CreateWindowW(L"ThumbnailColumns", L"", WS_POPUP | WS_VISIBLE, 500, 20, 400, 200, NULL, NULL, NULL, NULL);
    HTHUMBNAIL Thumbnail = NULL;
    int x;

    ok_long(DwmRegisterThumbnail(Dest, Columns, &Thumbnail), S_OK);
    ok_long(Place(Thumbnail, 0, 0, 400, 200), S_OK);
    Compose();
    CheckScreen("full size, white column", DEST_X + 40, DEST_Y + 100, WHITE);
    CheckScreen("full size, black column", DEST_X + 41, DEST_Y + 100, 0);
    ok_long(Place(Thumbnail, 0, 0, 100, 50), S_OK);
    Compose();
    for (x = 40; x < 44; ++x)
        CheckScreen("a quarter of the size", DEST_X + x, DEST_Y + 25, RGB(64, 64, 64));
    ok_long(Place(Thumbnail, 0, 0, 50, 25), S_OK);
    Compose();
    for (x = 20; x < 24; ++x)
        CheckScreen("an eighth of the size", DEST_X + x, DEST_Y + 12, RGB(64, 64, 64));
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    DestroyWindow(Columns);
}

/* A hidden window is shown as its icon over a gray gradient */
static void
TestHiddenSource(HWND Dest)
{
    static const struct { LONG y; BYTE Gray; } Rows[] = {{0, 0xff}, {30, 0xe5}, {60, 0xcb}, {90, 0xb1}, {116, 0x9a}};
    HWND Hidden = CreateHalves(0, WS_POPUP, 500, 300, 300, 200);
    HTHUMBNAIL Thumbnail = NULL;
    ULONG i;

    ok_long(DwmRegisterThumbnail(Dest, Hidden, &Thumbnail), S_OK);
    CheckSize("never shown", Thumbnail, 200, 118);
    ok_long(Set(Thumbnail, DWM_TNP_SOURCECLIENTAREAONLY, TRUE), S_OK);
    ok_long(Place(Thumbnail, 0, 0, 200, 118), S_OK);
    Compose();
    for (i = 0; i < ARRAYSIZE(Rows); ++i)
    {
        CheckScreen("hidden", DEST_X + 10, DEST_Y + Rows[i].y, RGB(Rows[i].Gray, Rows[i].Gray, Rows[i].Gray));
        CheckScreen("hidden", DEST_X + 190, DEST_Y + Rows[i].y, RGB(Rows[i].Gray, Rows[i].Gray, Rows[i].Gray));
    }
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    DestroyWindow(Hidden);
}

static void
TestOrder(HWND Dest, HWND Source)
{
    HWND Framed = CreateHalves(0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 500, 300, 300, 200), Child;
    HTHUMBNAIL First = NULL, Second = NULL, Nested = NULL;
    POINT Origin = {0, 0};
    BOOL Disable = TRUE;
    RECT Client;

    ok_long(DwmSetWindowAttribute(Framed, DWMWA_TRANSITIONS_FORCEDISABLED, &Disable, sizeof(Disable)), S_OK);
    ok_long(DwmRegisterThumbnail(Dest, Source, &First), S_OK);
    ok_long(DwmRegisterThumbnail(Dest, Source, &Second), S_OK);
    ok_long(Place(Second, 100, 50, 300, 150), S_OK);
    ok_long(Place(First, 0, 50, 200, 150), S_OK);
    Compose();
    CheckScreen("the first alone", DEST_X + 50, DEST_Y + 100, RED);
    CheckScreen("the second over the first", DEST_X + 150, DEST_Y + 100, RED);
    CheckScreen("the second alone", DEST_X + 250, DEST_Y + 100, GREEN);
    ok_long(DwmUnregisterThumbnail(Second), S_OK);
    Compose();
    CheckScreen("the first below", DEST_X + 150, DEST_Y + 100, GREEN);
    CheckScreen("where the second was", DEST_X + 250, DEST_Y + 100, WHITE);
    ok_long(DwmUnregisterThumbnail(First), S_OK);

    ok_long(DwmRegisterThumbnail(Framed, Source, &First), S_OK);
    ok_long(Place(First, 0, 0, 100, 50), S_OK);
    Child = CreateWindowW(L"static", L"", WS_CHILD | WS_VISIBLE, 0, 0, 60, 60, Framed, NULL, NULL, NULL);
    ClientToScreen(Framed, &Origin);
    GetClientRect(Framed, &Client);
    Compose();
    CheckScreen("in the client area", Origin.x + 2, Origin.y + 2, RED);
    CheckScreen("over a child", Origin.x + 55, Origin.y + 25, GREEN);
    CheckScreen("the end in the client area", Origin.x + 97, Origin.y + 47, GREEN);
    DestroyWindow(Child);
    ok_long(Place(First, 0, 0, Client.right / 2, Client.bottom), S_OK);
    ok_long(DwmRegisterThumbnail(Dest, Framed, &Nested), S_OK);
    ok_long(Set(Nested, DWM_TNP_SOURCECLIENTAREAONLY, TRUE), S_OK);
    ok_long(Place(Nested, 0, 0, 400, 100), S_OK);
    Compose();
    CheckScreen("the start of a thumbnail in a thumbnail", DEST_X + 50, DEST_Y + 50, RED);
    CheckScreen("the end of a thumbnail in a thumbnail", DEST_X + 150, DEST_Y + 50, GREEN);
    CheckScreen("beside a thumbnail in a thumbnail", DEST_X + 300, DEST_Y + 50, GREEN);
    ok_long(DwmUnregisterThumbnail(Nested), S_OK);
    DestroyWindow(Framed);
    Compose();
    ok_long(DwmUnregisterThumbnail(First), E_INVALIDARG);
}

START_TEST(thumbnail)
{
    WNDCLASSW Halves = {0}, Blank = {0};
    HWND Dest, Source, Other;
    HTHUMBNAIL Thumbnail = NULL;
    BOOL Composed = FALSE;

    if (FAILED(DwmIsCompositionEnabled(&Composed)) || !Composed)
    {
        skip("no composition\n");
        return;
    }
    SetProcessDPIAware();
    Halves.lpfnWndProc = HalvesProc;
    Halves.lpszClassName = L"ThumbnailHalves";
    RegisterClassW(&Halves);
    Halves.lpfnWndProc = ColumnsProc;
    Halves.lpszClassName = L"ThumbnailColumns";
    RegisterClassW(&Halves);
    Blank.lpfnWndProc = DefWindowProcW;
    Blank.lpszClassName = L"ThumbnailBlank";
    Blank.hbrBackground = CreateSolidBrush(WHITE);
    RegisterClassW(&Blank);
    Dest = CreateWindowExW(WS_EX_TOPMOST, L"ThumbnailBlank", L"", WS_POPUP | WS_VISIBLE, DEST_X, DEST_Y, 400, 300, NULL,
                           NULL, NULL, NULL);
    Source = CreateHalves(0, WS_POPUP | WS_VISIBLE, 500, 20, 200, 100);
    ok(Dest != NULL && Source != NULL, "windows %p and %p\n", Dest, Source);
    Compose();

    TestArguments(Dest, Source);
    TestProperties(Dest, Source);
    TestSource(Dest, Source);
    TestFramedSource(Dest);
    TestOrder(Dest, Source);
    TestScaling(Dest);
    TestHiddenSource(Dest);

    Other = CreateHalves(0, WS_POPUP | WS_VISIBLE, 500, 600, 50, 50);
    ok_long(DwmRegisterThumbnail(Other, Source, &Thumbnail), S_OK);
    DestroyWindow(Other);
    Compose();
    ok_long(DwmUnregisterThumbnail(Thumbnail), E_INVALIDARG);
    DestroyWindow(Source);
    DestroyWindow(Dest);
}
