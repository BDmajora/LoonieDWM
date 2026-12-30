/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests the colors that windows show for the formats of Direct3D 11 swap chains
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_4.h>

#define SIZE 64

typedef HRESULT (WINAPI *DWM_FLUSH)(void);

static DWM_FLUSH WaitForCompositor;

static const struct
{
    const char *Name;
    DXGI_FORMAT Format;
    DXGI_SWAP_EFFECT Effect;
    BOOL Linear;
    float Color[4];
    COLORREF Shown;
} Kinds[] =
{
    { "BGRA", DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_SWAP_EFFECT_FLIP_DISCARD, FALSE, { 0.5f, 0.25f, 1.0f, 1.0f }, RGB(128, 64, 255) },
    { "RGBA", DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_SWAP_EFFECT_FLIP_DISCARD, FALSE, { 1.0f, 0.5f, 0.25f, 1.0f }, RGB(255, 128, 64) },
    { "10 bits", DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_SWAP_EFFECT_FLIP_DISCARD, FALSE, { 0.25f, 1.0f, 0.5f, 1.0f }, RGB(64, 255, 128) },
    { "FP16", DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_SWAP_EFFECT_FLIP_DISCARD, FALSE, { 0.5f, 0.25f, 1.0f, 1.0f }, RGB(188, 137, 255) },
    { "linear FP16", DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_SWAP_EFFECT_FLIP_DISCARD, TRUE, { 0.25f, 0.5f, 0.0f, 1.0f }, RGB(137, 188, 0) },
    { "FP16 out of range", DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, TRUE, { 3.0f, -1.0f, 0.5f, 1.0f }, RGB(255, 0, 188) },
    { "copied 10 bits", DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_SWAP_EFFECT_DISCARD, FALSE, { 0.5f, 0.25f, 1.0f, 1.0f }, RGB(128, 64, 255) },
    { "copied FP16", DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_SWAP_EFFECT_DISCARD, FALSE, { 0.25f, 1.0f, 0.5f, 1.0f }, RGB(137, 255, 188) },
};

static BOOL Near(COLORREF Seen, COLORREF Expected)
{
    return Seen != CLR_INVALID && abs(GetRValue(Seen) - GetRValue(Expected)) <= 2 && abs(GetGValue(Seen) - GetGValue(Expected)) <= 2 &&
           abs(GetBValue(Seen) - GetBValue(Expected)) <= 2;
}

static void TestKind(ID3D11Device *Device, ID3D11DeviceContext *Context, IDXGIFactory2 *Factory, ULONG Kind)
{
    const char *Name = Kinds[Kind].Name;
    DXGI_SWAP_CHAIN_DESC1 Desc = {};
    IDXGISwapChain1 *Chain = NULL;
    IDXGISwapChain3 *Chain3 = NULL;
    COLORREF Seen;
    HRESULT Hr;
    HWND Window;
    HDC Screen;
    MSG Message;

    Window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP | WS_VISIBLE, 320, 240, SIZE,
                             SIZE, NULL, NULL, NULL, NULL);
    ok(Window != NULL, "%s: no window\n", Name);
    Desc.Width = Desc.Height = SIZE;
    Desc.Format = Kinds[Kind].Format;
    Desc.SampleDesc.Count = 1;
    Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    Desc.BufferCount = 2;
    Desc.SwapEffect = Kinds[Kind].Effect;
    Hr = Factory->CreateSwapChainForHwnd(Device, Window, &Desc, NULL, NULL, &Chain);
    ok(Hr == S_OK, "%s: CreateSwapChainForHwnd returned %#lx\n", Name, Hr);
    if (Kinds[Kind].Linear && Chain)
    {
        Hr = Chain->QueryInterface(IID_PPV_ARGS(&Chain3));
        ok(Hr == S_OK, "%s: no IDXGISwapChain3: %#lx\n", Name, Hr);
        if (Chain3)
        {
            Hr = Chain3->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
            ok(Hr == S_OK, "%s: SetColorSpace1 returned %#lx\n", Name, Hr);
            Chain3->Release();
        }
    }
    for (ULONG Frame = 0; Chain && Frame < 3; Frame++)
    {
        ID3D11RenderTargetView *View = NULL;
        ID3D11Texture2D *Buffer = NULL;

        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        Hr = Chain->GetBuffer(0, IID_PPV_ARGS(&Buffer));
        ok(Hr == S_OK, "%s: GetBuffer returned %#lx\n", Name, Hr);
        if (!Buffer)
            break;
        Hr = Device->CreateRenderTargetView(Buffer, NULL, &View);
        ok(Hr == S_OK, "%s: CreateRenderTargetView returned %#lx\n", Name, Hr);
        if (View)
        {
            Context->ClearRenderTargetView(View, Kinds[Kind].Color);
            View->Release();
        }
        Buffer->Release();
        Hr = Chain->Present(1, 0);
        ok(Hr == S_OK, "%s: Present returned %#lx\n", Name, Hr);
        WaitForCompositor();
    }
    WaitForCompositor();
    Screen = GetDC(NULL);
    Seen = GetPixel(Screen, 320 + SIZE / 2, 240 + SIZE / 2);
    ReleaseDC(NULL, Screen);
    ok(Near(Seen, Kinds[Kind].Shown), "%s: the screen shows %06lx instead of %06lx\n", Name, Seen, Kinds[Kind].Shown);
    Context->ClearState();
    if (Chain)
        Chain->Release();
    Context->Flush();
    DestroyWindow(Window);
}

START_TEST(swapchain_colors)
{
    PFN_D3D11_CREATE_DEVICE Create = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice"));
    ID3D11DeviceContext *Context = NULL;
    IDXGIFactory2 *Factory = NULL;
    IDXGIAdapter *Adapter = NULL;
    ID3D11Device *Device = NULL;
    IDXGIDevice *Dxgi = NULL;
    HRESULT Hr;

    WaitForCompositor = reinterpret_cast<DWM_FLUSH>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush"));
    ok(Create != NULL && WaitForCompositor != NULL, "A function is missing\n");
    if (!Create || !WaitForCompositor)
        return;
    Hr = Create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Device, NULL, &Context);
    if (FAILED(Hr))
        Hr = Create(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Device, NULL, &Context);
    ok(Hr == S_OK, "D3D11CreateDevice returned %#lx\n", Hr);
    if (FAILED(Hr))
        return;
    if (SUCCEEDED(Device->QueryInterface(IID_PPV_ARGS(&Dxgi))) && SUCCEEDED(Dxgi->GetAdapter(&Adapter)))
        Adapter->GetParent(IID_PPV_ARGS(&Factory));
    ok(Factory != NULL, "The device has no factory\n");
    for (ULONG Kind = 0; Factory && Kind < ARRAYSIZE(Kinds); Kind++)
        TestKind(Device, Context, Factory, Kind);
    if (Factory)
        Factory->Release();
    if (Adapter)
        Adapter->Release();
    if (Dxgi)
        Dxgi->Release();
    Context->Release();
    Device->Release();
}
