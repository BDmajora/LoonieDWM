/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Visuals that show a composition surface handle or another window
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"
#include <dwmapi.h>

#define RETURNS(call, expected) do \
    { \
        HRESULT Returned = (call); \
        ok(Returned == (expected), #call " returned %#lx instead of %#lx\n", Returned, (HRESULT)(expected)); \
    } while (0)

typedef HRESULT (WINAPI *PFN_CREATE_HANDLE)(DWORD, SECURITY_ATTRIBUTES *, HANDLE *);
typedef HRESULT (WINAPI *PFN_SET_ATTRIBUTE)(HWND, DWORD, LPCVOID, DWORD);

static void
CheckHandle(Scene &S, HANDLE Handle, HRESULT Expected, int Line)
{
    IUnknown *Surface = (IUnknown *)1, *Other;
    HRESULT hr = S.Desktop->CreateSurfaceFromHandle(Handle, &Surface);

    ok_(__FILE__, Line)(hr == Expected, "got %#lx instead of %#lx\n", hr, Expected);
    ok_(__FILE__, Line)((Surface != NULL) == SUCCEEDED(Expected), "got %p\n", Surface);
    if (FAILED(hr) || !Surface)
        return;
    ok_(__FILE__, Line)(Surface->QueryInterface(IID_IDCompositionSurface, (void **)&Other) == E_NOINTERFACE, "a surface\n");
    ok_(__FILE__, Line)(Surface->QueryInterface(IID_IDXGIObject, (void **)&Other) == E_NOINTERFACE, "a DXGI object\n");
    Surface->Release();
}

static void
Present(Scene &S, IDXGISwapChain1 *Chain, float R, float G, float B)
{
    const float Color[4] = {R, G, B, 1.0f};
    ID3D11RenderTargetView *View = NULL;
    ID3D11Texture2D *Buffer = NULL;

    RETURNS(Chain->GetBuffer(0, IID_ID3D11Texture2D, (void **)&Buffer), S_OK);
    if (!Buffer)
        return;
    S.Device->CreateRenderTargetView(Buffer, NULL, &View);
    S.Context->ClearRenderTargetView(View, Color);
    View->Release();
    Buffer->Release();
    RETURNS(Chain->Present(0, 0), S_OK);
    S.Settle();
}

START_TEST(surface_from_handle)
{
    static const UINT RefusedFlags[] = {0x40, 0x200, 0x400};
    HANDLE Handle = NULL, ReadOnly = NULL, WriteOnly = NULL, Nothing = NULL, Event = CreateEventW(NULL, FALSE, FALSE, NULL);
    IDXGISwapChain1 *Chain = NULL, *Second = NULL;
    IUnknown *Surface = NULL, *Again = NULL;
    DXGI_SWAP_CHAIN_DESC1 Desc = {};
    IDXGIFactoryMedia *Media = NULL;
    IDXGIAdapter *Adapter = NULL;
    IDCompositionVisual2 *Other;
    PFN_CREATE_HANDLE CreateHandle;
    Scene S;

    if (S.Open())
    {
        CreateHandle = (PFN_CREATE_HANDLE)GetProcAddress(GetModuleHandleW(L"dcomp.dll"), "DCompositionCreateSurfaceHandle");
        RETURNS(CreateHandle(3, NULL, &Handle), S_OK);
        CreateHandle(1, NULL, &ReadOnly);
        CreateHandle(2, NULL, &WriteOnly);
        CreateHandle(0, NULL, &Nothing);
        CheckHandle(S, NULL, S_OK, __LINE__);
        CheckHandle(S, (HANDLE)0x12344, E_HANDLE, __LINE__);
        CheckHandle(S, Event, E_HANDLE, __LINE__);
        CheckHandle(S, ReadOnly, S_OK, __LINE__);
        CheckHandle(S, WriteOnly, E_ACCESSDENIED, __LINE__);
        CheckHandle(S, Nothing, E_ACCESSDENIED, __LINE__);
        CheckHandle(S, Handle, S_OK, __LINE__);

        S.DxgiDevice->GetAdapter(&Adapter);
        Adapter->GetParent(IID_IDXGIFactoryMedia, (void **)&Media);
        Desc.Width = 100;
        Desc.Height = 80;
        Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.SampleDesc.Count = 1;
        Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Desc.BufferCount = 2;
        Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        Desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        S.Desktop->CreateSurfaceFromHandle(Handle, &Surface);
    }
    if (Media && Surface)
    {
        Other = S.Visual(Surface, 32.0f, 32.0f);
        Other->Release();
        S.Commit();
        POINTS(S, "nothing presents", "40,40. 128,108.");
        RETURNS(Media->CreateSwapChainForCompositionSurfaceHandle(S.Device, Handle, &Desc, NULL, &Chain), S_OK);
    }
    if (Chain)
    {
        S.Settle();
        POINTS(S, "not yet presented", "40,40. 128,108.");
        Present(S, Chain, 1.0f, 0.0f, 0.0f);
        POINTS(S, "presented without a commit", "28,40. 34,34R 128,108R 136,40. 40,116.");
        Present(S, Chain, 0.0f, 1.0f, 0.0f);
        POINTS(S, "presented again", "34,34G 128,108G");
        RETURNS(Media->CreateSwapChainForCompositionSurfaceHandle(S.Device, Handle, &Desc, NULL, &Second), (HRESULT)0x887a0036);
        ok(Second == NULL, "got a second swap chain\n");

        RETURNS(S.Desktop->CreateSurfaceFromHandle(Handle, &Again), S_OK);
        Other = S.Visual(Again, 160.0f, 160.0f);
        Other->Release();
        S.Commit();
        POINTS(S, "two visuals", "34,34G 128,108G 162,162G 256,236G");
        CloseHandle(Handle);
        Handle = NULL;
        Present(S, Chain, 1.0f, 1.0f, 0.0f);
        POINTS(S, "the handle is closed", "34,34Y 256,236Y");

        S.Context->ClearState();
        S.Context->Flush();
        RETURNS(Chain->ResizeBuffers(0, 48, 48, DXGI_FORMAT_UNKNOWN, 0), S_OK);
        Present(S, Chain, 0.0f, 0.0f, 1.0f);
        POINTS(S, "resized", "34,34B 78,78B 84,40. 40,84. 162,162B");
        S.Context->ClearState();
        S.Context->Flush();
        for (UINT Index = 0; Index < ARRAYSIZE(RefusedFlags); ++Index)
        {
            HRESULT hr = Chain->ResizeBuffers(0, 48, 48, DXGI_FORMAT_B8G8R8A8_UNORM, RefusedFlags[Index]);
            ok(hr == E_INVALIDARG, "flags %#x: %#lx\n", RefusedFlags[Index], hr);
        }
        ok(Chain->Release() == 0, "the swap chain is still in use\n");
        S.Context->Flush();
        S.Settle();
        POINTS(S, "the last picture stays", "34,34B 78,78B 162,162B");
        Again->Release();
    }
    if (Media)
    {
        static const HRESULT Results[4] = {S_OK, E_HANDLE, E_ACCESSDENIED, S_OK};
        const HANDLE Handles[4] = {NULL, Event, ReadOnly, WriteOnly};

        for (UINT Index = 0; Index < ARRAYSIZE(Results); ++Index)
        {
            Second = NULL;
            HRESULT hr = Media->CreateSwapChainForCompositionSurfaceHandle(S.Device, Handles[Index], &Desc, NULL, &Second);
            ok(hr == Results[Index], "handle %u: %#lx instead of %#lx\n", Index, hr, Results[Index]);
            if (Second)
                Second->Release();
        }
        Media->Release();
        Adapter->Release();
    }
    if (Surface)
        Surface->Release();
    S.Close();
    if (Handle)
        CloseHandle(Handle);
    CloseHandle(ReadOnly);
    CloseHandle(WriteOnly);
    CloseHandle(Nothing);
    CloseHandle(Event);
}

static void
CheckWindow(Scene &S, HWND Window, HRESULT Expected, int Line)
{
    IUnknown *Surface = (IUnknown *)1;
    HRESULT hr = S.Desktop->CreateSurfaceFromHwnd(Window, &Surface);

    ok_(__FILE__, Line)(hr == Expected, "got %#lx instead of %#lx\n", hr, Expected);
    ok_(__FILE__, Line)((Surface != NULL) == SUCCEEDED(Expected), "got %p\n", Surface);
    if (SUCCEEDED(hr) && Surface)
        Surface->Release();
}

static void
CheckPicture(Scene &S, HWND Window, const char *What, const char *Expected)
{
    IDCompositionVisual2 *Visual;
    IUnknown *Surface = NULL;

    S.Desktop->CreateSurfaceFromHwnd(Window, &Surface);
    if (!Surface)
        return;
    S.Settle();
    Visual = S.Visual(Surface, 64.0f, 64.0f);
    S.Commit();
    POINTS(S, What, Expected);
    S.Root->RemoveVisual(Visual);
    Visual->Release();
    S.Commit();
    Surface->Release();
}

static void
Paint(Scene &S, HWND Window, LONG Left, LONG Right, COLORREF Color)
{
    RECT Area = {Left, 0, Right, 200};
    HBRUSH Brush = CreateSolidBrush(Color);
    HDC Context = GetDC(Window);

    FillRect(Context, &Area, Brush);
    ReleaseDC(Window, Context);
    DeleteObject(Brush);
    GdiFlush();
    S.Settle();
}

START_TEST(surface_from_hwnd)
{
    PFN_SET_ATTRIBUTE SetAttribute = (PFN_SET_ATTRIBUTE)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmSetWindowAttribute");
    WNDCLASSW Class = {};
    IUnknown *Surface = NULL;
    BOOL Cloak = TRUE;
    HWND Window, Child, Layered;
    Scene S;

    if (S.Open())
    {
        Class.lpfnWndProc = DefWindowProcW;
        Class.lpszClassName = L"DCompShown";
        Class.hInstance = GetModuleHandleW(NULL);
        Class.hbrBackground = CreateSolidBrush(RGB(255, 0, 0));
        RegisterClassW(&Class);
        Window = CreateWindowExW(0, Class.lpszClassName, L"", WS_POPUP | WS_VISIBLE, 500, 60, 100, 80, NULL, NULL,
                                 Class.hInstance, NULL);
        Child = CreateWindowExW(0, Class.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 40, 40, Window, NULL,
                                Class.hInstance, NULL);
        Layered = CreateWindowExW(WS_EX_LAYERED, Class.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 40, 0, 40, 40, Window,
                                  NULL, Class.hInstance, NULL);
        ok(Child != NULL && Layered != NULL, "got %p and %p\n", Child, Layered);
        SetLayeredWindowAttributes(Layered, 0, 255, LWA_ALPHA);
        CheckWindow(S, NULL, E_INVALIDARG, __LINE__);
        CheckWindow(S, (HWND)0x1234567, E_INVALIDARG, __LINE__);
        CheckWindow(S, GetDesktopWindow(), E_INVALIDARG, __LINE__);
        CheckWindow(S, FindWindowW(L"Shell_TrayWnd", NULL), E_INVALIDARG, __LINE__);
        CheckWindow(S, Child, S_OK, __LINE__);
        CheckWindow(S, Layered, S_OK, __LINE__);
        CheckWindow(S, Window, S_OK, __LINE__);
        CheckPicture(S, Child, "a plain child", "66,66. 98,98. 110,66.");
        CheckPicture(S, Layered, "a layered child", "66,66R 98,98R 110,66.");
        DestroyWindow(Child);
        DestroyWindow(Layered);
        SetWindowLongW(Window, GWL_EXSTYLE, WS_EX_LAYERED);
        CheckWindow(S, Window, S_OK, __LINE__);
        SetLayeredWindowAttributes(Window, 0, 255, LWA_ALPHA);
        S.Settle();

        RETURNS(S.Desktop->CreateSurfaceFromHwnd(Window, &Surface), S_OK);
        if (Surface)
        {
            S.Visual(Surface, 64.0f, 64.0f)->Release();
            S.Commit();
            POINTS(S, "the window", "60,100. 66,66R 162,142R 168,100. 100,148.");
            Paint(S, Window, 0, 50, RGB(0, 255, 0));
            POINTS(S, "painted without a commit", "66,66G 110,100G 118,100R");
            SetLayeredWindowAttributes(Window, 0, 128, LWA_ALPHA);
            S.Settle();
            POINTS(S, "its opacity does not count", "66,66G 118,100R");
            SetLayeredWindowAttributes(Window, RGB(0, 255, 0), 255, LWA_COLORKEY);
            S.Settle();
            POINTS(S, "its colour key does", "66,66. 110,100. 118,100R");
            SetLayeredWindowAttributes(Window, 0, 255, LWA_ALPHA);
            SetAttribute(Window, DWMWA_CLOAK, &Cloak, sizeof(Cloak));
            S.Settle();
            POINTS(S, "cloaked", "66,66G 118,100R");
            MoveWindow(Window, 500, 60, 40, 40, TRUE);
            Paint(S, Window, 0, 200, RGB(0, 0, 255));
            POINTS(S, "smaller", "66,66B 100,100B 108,80. 80,108.");
            ShowWindow(Window, SW_HIDE);
            S.Settle();
            POINTS(S, "hidden", "66,66B 100,100B");
            ShowWindow(Window, SW_SHOWNA);
            Paint(S, Window, 0, 200, RGB(255, 255, 0));
            POINTS(S, "shown again", "66,66Y 100,100Y");
            DestroyWindow(Window);
            Window = NULL;
            S.Settle();
            POINTS(S, "destroyed", "66,66. 100,100.");
            Surface->Release();
        }
        if (Window)
            DestroyWindow(Window);
    }
    S.Close();
    UnregisterClassW(L"DCompShown", GetModuleHandleW(NULL));
}
