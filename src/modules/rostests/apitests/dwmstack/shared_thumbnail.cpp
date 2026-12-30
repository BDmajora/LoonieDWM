/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The thumbnails that the shell shows in a DirectComposition visual, and the queries that go with them
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <winuser.h>
#include <wingdi.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dcomp.h>

#define RED RGB(255, 0, 0)
#define GREEN RGB(0, 255, 0)
#define BLUE RGB(0, 0, 255)
#define WHITE RGB(255, 255, 255)

#define DEST_X 20
#define DEST_Y 20

static COLORREF LeftColor;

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
    return CreateWindowExW(ExStyle, L"SharedHalves", L"", Style, x, y, Width, Height, NULL, NULL, NULL, NULL);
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


/* Ordinals 114, 124, 162, 147 and 163 */
typedef HRESULT (WINAPI *PFN_QUERY_TYPE)(HTHUMBNAIL, DWORD *);
typedef HRESULT (WINAPI *PFN_REGISTER)(HWND, HWND, DWORD, DWORD, HTHUMBNAIL *);
typedef HRESULT (WINAPI *PFN_WINDOW_SIZE)(HWND, BOOL, SIZE *);
typedef HRESULT (WINAPI *PFN_SHARED_VISUAL)(HWND, HWND, DWORD, const DWM_THUMBNAIL_PROPERTIES *, void *, void **, HTHUMBNAIL *);
typedef HRESULT (WINAPI *PFN_MULTI_VISUAL)(HWND, void *, void **, HTHUMBNAIL *);

static PFN_QUERY_TYPE QueryType;
static PFN_REGISTER Register;
static PFN_WINDOW_SIZE WindowSize;
static PFN_SHARED_VISUAL CreateShared;
static PFN_MULTI_VISUAL CreateMulti;

static void
TestQueries(HWND Dest, HWND Framed)
{
    HTHUMBNAIL Thumbnail = NULL;
    RECT Client;
    DWORD Type;
    SIZE Size, Whole;
    ULONG Flags;

    ok_long(DwmRegisterThumbnail(Dest, Framed, &Thumbnail), S_OK);
    Type = 0x55;
    ok_long(QueryType(Thumbnail, &Type), S_OK);
    ok_long(Type, 0);
    ok_long(QueryType(Thumbnail, NULL), E_INVALIDARG);
    ok_long(DwmQueryThumbnailSourceSize(Thumbnail, &Whole), S_OK);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    ok_long(QueryType(Thumbnail, &Type), E_INVALIDARG);
    for (Flags = 0; Flags < 6; ++Flags)
    {
        Thumbnail = NULL;
        ok_long(Register(Dest, Framed, Flags, 0, &Thumbnail), Flags == 0 ? S_OK : E_INVALIDARG);
        if (Thumbnail == NULL)
            continue;
        Size.cx = Size.cy = 0;
        ok_long(DwmQueryThumbnailSourceSize(Thumbnail, &Size), S_OK);
        ok(Size.cx == Whole.cx && Size.cy == Whole.cy, "%ldx%ld, expected %ldx%ld\n", Size.cx, Size.cy, Whole.cx, Whole.cy);
        ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    }
    Size.cx = Size.cy = 0;
    ok_long(WindowSize(Framed, FALSE, &Size), S_OK);
    ok(Size.cx == Whole.cx && Size.cy == Whole.cy, "%ldx%ld, expected %ldx%ld\n", Size.cx, Size.cy, Whole.cx, Whole.cy);
    GetClientRect(Framed, &Client);
    ok_long(WindowSize(Framed, TRUE, &Size), S_OK);
    ok(Size.cx == Client.right && Size.cy == Client.bottom, "%ldx%ld, expected %ldx%ld\n", Size.cx, Size.cy,
       Client.right, Client.bottom);
    ok_long(WindowSize(NULL, FALSE, &Size), E_INVALIDARG);
}

#define CheckShared(Expected, Dest, Source, Flags, Properties) \
    CheckShared_(__LINE__, Expected, Dest, Source, Flags, Properties, Device)
static void
CheckShared_(int Line, HRESULT Expected, HWND Dest, HWND Source, DWORD Flags, const DWM_THUMBNAIL_PROPERTIES *Properties,
             IDCompositionDesktopDevice *Device)
{
    HTHUMBNAIL Thumbnail = NULL;
    void *Visual = NULL;
    HRESULT Hr = CreateShared(Dest, Source, Flags, Properties, Device, &Visual, &Thumbnail);

    ok_(__FILE__, Line)(Hr == Expected, "%#lx, expected %#lx\n", Hr, Expected);
    ok_(__FILE__, Line)((Visual != NULL) == SUCCEEDED(Expected), "visual %p\n", Visual);
    ok_(__FILE__, Line)((Thumbnail != NULL) == SUCCEEDED(Expected), "thumbnail %p\n", Thumbnail);
    if (Hr != S_OK)
        return;
    ok_(__FILE__, Line)(DwmUnregisterThumbnail(Thumbnail) == S_OK, "the thumbnail did not go\n");
    ((IUnknown *)Visual)->Release();
}

static void
TestSharedArguments(HWND Dest, HWND Source, IDCompositionDesktopDevice *Device)
{
    DWM_THUMBNAIL_PROPERTIES Properties = {DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE}, Other;
    HWND Child = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 20, 20, Source, NULL, NULL, NULL);

    Properties.fVisible = TRUE;
    SetRect(&Properties.rcDestination, 0, 0, 200, 100);
    CheckShared(S_OK, Dest, Source, 0, &Properties);
    CheckShared(E_INVALIDARG, Dest, Source, 1, &Properties);
    CheckShared(S_OK, Dest, Source, 2, &Properties);
    CheckShared(E_INVALIDARG, Dest, NULL, 0, &Properties);
    CheckShared(E_INVALIDARG, NULL, Source, 0, &Properties);
    CheckShared(E_INVALIDARG, Source, Source, 0, &Properties);
    CheckShared(E_INVALIDARG, Dest, Child, 0, &Properties);
    CheckShared(E_INVALIDARG, Dest, GetDesktopWindow(), 0, &Properties);
    CheckShared(E_INVALIDARG, GetDesktopWindow(), Source, 0, &Properties);
    Other = Properties;
    Other.fVisible = FALSE;
    CheckShared(E_INVALIDARG, Dest, Source, 0, &Other);
    Other = Properties;
    Other.dwFlags = DWM_TNP_VISIBLE;
    CheckShared(E_INVALIDARG, Dest, Source, 0, &Other);
    Other.dwFlags = 0;
    CheckShared(E_INVALIDARG, Dest, Source, 0, &Other);
    Other = Properties;
    SetRect(&Other.rcDestination, 10, 10, 10, 10);
    CheckShared(E_INVALIDARG, Dest, Source, 0, &Other);
    SetRect(&Other.rcDestination, 30, 20, 230, 120);
    CheckShared(E_INVALIDARG, Dest, Source, 0, &Other);
    DestroyWindow(Child);
}

/* What the visual shows at offset 20, 10 of the client area */
static void
TestSharedPicture(HWND Dest, HWND Source, IDCompositionDesktopDevice *Device, IDCompositionVisual2 *Root)
{
    static const struct
    {
        const char *Name;
        DWORD Flags;
        RECT Destination, Source;
        BYTE Opacity;
        RECT Shown;
        COLORREF Left, Right;
    } Tests[] =
    {
        {"whole", 0, {0, 0, 200, 100}, {0}, 0, {20, 10, 220, 110}, RED, GREEN},
        {"part", DWM_TNP_RECTSOURCE, {0, 0, 200, 100}, {75, 0, 225, 200}, 0, {20, 10, 220, 110}, RED, GREEN},
        {"right half", DWM_TNP_RECTSOURCE, {0, 0, 200, 100}, {150, 0, 300, 200}, 0, {20, 10, 220, 110}, GREEN, GREEN},
        {"faded", DWM_TNP_OPACITY, {0, 0, 200, 100}, {0}, 128, {20, 10, 220, 110}, RGB(255, 127, 127), RGB(127, 255, 127)},
    };
    IDCompositionVisual2 *Visual;
    DWM_THUMBNAIL_PROPERTIES Properties;
    HTHUMBNAIL Thumbnail;
    IUnknown *Created;
    const RECT *Shown;
    HRESULT Hr;
    ULONG i;

    for (i = 0; i < _countof(Tests); ++i)
    {
        Shown = &Tests[i].Shown;
        ZeroMemory(&Properties, sizeof(Properties));
        Properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | Tests[i].Flags;
        Properties.fVisible = TRUE;
        Properties.rcDestination = Tests[i].Destination;
        Properties.rcSource = Tests[i].Source;
        Properties.opacity = Tests[i].Opacity;
        Thumbnail = NULL;
        Created = NULL;
        Hr = CreateShared(Dest, Source, 0, &Properties, Device, (void **)&Created, &Thumbnail);
        ok(Hr == S_OK, "%s: %#lx\n", Tests[i].Name, Hr);
        if (Hr != S_OK)
            continue;
        Hr = Created->QueryInterface(__uuidof(IDCompositionVisual2), (void **)&Visual);
        ok(Hr == S_OK, "%s: no visual, %#lx\n", Tests[i].Name, Hr);
        if (Hr != S_OK)
            continue;
        ok_long(Visual->SetOffsetX(20.0f), S_OK);
        ok_long(Visual->SetOffsetY(10.0f), S_OK);
        ok_long(Root->AddVisual(Visual, TRUE, NULL), S_OK);
        ok_long(Device->Commit(), S_OK);
        Compose();
        CheckScreen(Tests[i].Name, DEST_X + Shown->left + 25, DEST_Y + Shown->top + 50, Tests[i].Left);
        CheckScreen(Tests[i].Name, DEST_X + Shown->right - 25, DEST_Y + Shown->top + 50, Tests[i].Right);
        CheckScreen(Tests[i].Name, DEST_X + Shown->left + 5, DEST_Y + Shown->top + 5, Tests[i].Left);
        CheckScreen(Tests[i].Name, DEST_X + Shown->right - 5, DEST_Y + Shown->bottom - 5, Tests[i].Right);
        CheckScreen(Tests[i].Name, DEST_X + Shown->left - 5, DEST_Y + Shown->top + 50, WHITE);
        CheckScreen(Tests[i].Name, DEST_X + Shown->right + 5, DEST_Y + Shown->top + 50, WHITE);
        CheckScreen(Tests[i].Name, DEST_X + Shown->left + 50, DEST_Y + Shown->bottom + 5, WHITE);
        if (i == 0)
        {
            LeftColor = BLUE;
            InvalidateRect(Source, NULL, FALSE);
            Compose();
            CheckScreen("repainted", DEST_X + Shown->left + 25, DEST_Y + Shown->top + 50, BLUE);
            LeftColor = RED;
            InvalidateRect(Source, NULL, FALSE);
            Compose();
            CheckScreen("painted back", DEST_X + Shown->left + 25, DEST_Y + Shown->top + 50, RED);
            ok_long(DwmUpdateThumbnailProperties(Thumbnail, &Properties), E_INVALIDARG);
        }
        ok_long(Root->RemoveAllVisuals(), S_OK);
        ok_long(Device->Commit(), S_OK);
        Compose();
        CheckScreen("removed", DEST_X + Shown->left + 25, DEST_Y + Shown->top + 50, WHITE);
        ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
        ok_long(DwmUnregisterThumbnail(Thumbnail), E_INVALIDARG);
        Visual->Release();
        Created->Release();
    }
}

static void
TestMultiWindow(HWND Dest, IDCompositionDesktopDevice *Device)
{
    HTHUMBNAIL Thumbnail = NULL;
    IDCompositionVisual2 *Visual = NULL;
    IUnknown *Created = NULL;

    ok_long(CreateMulti(Dest, Device, (void **)&Created, &Thumbnail), S_OK);
    ok(Created != NULL && Thumbnail != NULL, "visual %p, thumbnail %p\n", Created, Thumbnail);
    if (Created == NULL)
        return;
    ok_long(Created->QueryInterface(__uuidof(IDCompositionVisual2), (void **)&Visual), S_OK);
    ok_long(DwmUnregisterThumbnail(Thumbnail), S_OK);
    if (Visual != NULL)
        Visual->Release();
    Created->Release();
}

START_TEST(shared_thumbnail)
{
    HRESULT (WINAPI *CreateDevice)(IUnknown *, REFIID, void **);
    HMODULE Module = LoadLibraryW(L"dwmapi.dll");
    IDCompositionDesktopDevice *Device = NULL;
    IDCompositionTarget *Target = NULL;
    IDCompositionVisual2 *Root = NULL;
    ID3D11Device *D3d = NULL;
    IDXGIDevice *Dxgi = NULL;
    HWND Dest, Source, Framed;
    WNDCLASSW Class = {0};
    HRESULT Hr;

    QueryType = (PFN_QUERY_TYPE)GetProcAddress(Module, (LPCSTR)114);
    Register = (PFN_REGISTER)GetProcAddress(Module, (LPCSTR)124);
    WindowSize = (PFN_WINDOW_SIZE)GetProcAddress(Module, (LPCSTR)162);
    CreateShared = (PFN_SHARED_VISUAL)GetProcAddress(Module, (LPCSTR)147);
    CreateMulti = (PFN_MULTI_VISUAL)GetProcAddress(Module, (LPCSTR)163);
    ok(QueryType && Register && WindowSize && CreateShared && CreateMulti, "Missing exports\n");
    if (!QueryType || !Register || !WindowSize || !CreateShared || !CreateMulti)
        return;
    SetProcessDPIAware();
    LeftColor = RED;
    Class.lpfnWndProc = HalvesProc;
    Class.lpszClassName = L"SharedHalves";
    RegisterClassW(&Class);
    Class.lpfnWndProc = DefWindowProcW;
    Class.lpszClassName = L"SharedDest";
    Class.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassW(&Class);
    Dest = CreateWindowExW(WS_EX_TOPMOST, L"SharedDest", L"", WS_POPUP | WS_VISIBLE, DEST_X, DEST_Y, 400, 200, NULL, NULL,
                           NULL, NULL);
    Source = CreateHalves(0, WS_POPUP | WS_VISIBLE, 500, 20, 300, 200);
    Framed = CreateHalves(0, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 500, 260, 300, 200);
    Compose();
    TestQueries(Dest, Framed);

    CreateDevice = (HRESULT (WINAPI *)(IUnknown *, REFIID, void **))
        GetProcAddress(LoadLibraryW(L"dcomp.dll"), "DCompositionCreateDevice3");
    Hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION,
                           &D3d, NULL, NULL);
    ok(Hr == S_OK, "D3D11CreateDevice: %#lx\n", Hr);
    if (Hr != S_OK)
        return;
    ok_long(D3d->QueryInterface(__uuidof(IDXGIDevice), (void **)&Dxgi), S_OK);
    Hr = CreateDevice(Dxgi, __uuidof(IDCompositionDesktopDevice), (void **)&Device);
    ok(Hr == S_OK, "DCompositionCreateDevice3: %#lx\n", Hr);
    if (Hr != S_OK)
        return;
    ok_long(Device->CreateTargetForHwnd(Dest, TRUE, &Target), S_OK);
    ok_long(Device->CreateVisual(&Root), S_OK);
    ok_long(Target->SetRoot(Root), S_OK);
    TestSharedArguments(Dest, Source, Device);
    TestSharedPicture(Dest, Source, Device, Root);
    TestMultiWindow(Dest, Device);
    Root->Release();
    Target->Release();
    Device->Release();
    Dxgi->Release();
    D3d->Release();
    DestroyWindow(Framed);
    DestroyWindow(Source);
    DestroyWindow(Dest);
}
