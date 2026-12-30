/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests for what desktop duplication shows and reports of windows that are protected from capture
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwmapi.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif

#define UNDER 0xff0000u
#define ABOVE 0x00ff00u
#define BLACK 0x000000u

typedef HRESULT (WINAPI *PFN_FLUSH)(void);
typedef HRESULT (WINAPI *PFN_SET_ATTRIBUTE)(HWND, DWORD, LPCVOID, DWORD);

static PFN_FLUSH Flush;

static LRESULT CALLBACK
WindowProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_ERASEBKGND)
    {
        DWORD Color = (DWORD)GetWindowLongW(Window, GWL_USERDATA);
        HBRUSH Brush = CreateSolidBrush(RGB(Color >> 16, Color >> 8, Color));
        RECT Rect;

        GetClientRect(Window, &Rect);
        FillRect((HDC)wParam, &Rect, Brush);
        DeleteObject(Brush);
        return 1;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static HWND
Create(int x, int y, int Size, DWORD Color)
{
    HWND Window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"DuplicationProtection", L"", WS_POPUP, x, y, Size, Size,
                                  NULL, NULL, NULL, NULL);

    SetWindowLongW(Window, GWL_USERDATA, (LONG)Color);
    ShowWindow(Window, SW_SHOWNA);
    RedrawWindow(Window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    return Window;
}

static void
Settle(void)
{
    MSG Message;

    for (int i = 0; i < 4; ++i)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        Flush();
    }
}

static void
Check(ID3D11Device *Device, IDXGIOutput1 *Output, const char *Case, DWORD Expected, BOOL Masked)
{
    D3D11_TEXTURE2D_DESC Desc = {};
    ID3D11Texture2D *Frame = NULL, *Staging = NULL;
    IDXGIOutputDuplication *Duplication = NULL;
    D3D11_MAPPED_SUBRESOURCE Map;
    DXGI_OUTDUPL_FRAME_INFO Info;
    ID3D11DeviceContext *Context;
    IDXGIResource *Resource = NULL;
    DWORD Color = 0xdeadbeef;
    HRESULT hr;

    Settle();
    hr = Output->DuplicateOutput(Device, &Duplication);
    ok(hr == S_OK, "%s: DuplicateOutput gave %08lx\n", Case, hr);
    if (FAILED(hr))
        return;
    memset(&Info, 0xcc, sizeof(Info));
    hr = Duplication->AcquireNextFrame(INFINITE, &Info, &Resource);
    ok(hr == S_OK, "%s: AcquireNextFrame gave %08lx\n", Case, hr);
    if (SUCCEEDED(hr))
    {
        ok(Info.ProtectedContentMaskedOut == Masked, "%s: masked out is %d\n", Case, Info.ProtectedContentMaskedOut);
        Resource->QueryInterface(IID_ID3D11Texture2D, (void **)&Frame);
        Frame->GetDesc(&Desc);
        Desc.Usage = D3D11_USAGE_STAGING;
        Desc.BindFlags = Desc.MiscFlags = 0;
        Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Device->GetImmediateContext(&Context);
        if (SUCCEEDED(Device->CreateTexture2D(&Desc, NULL, &Staging)))
        {
            Context->CopyResource(Staging, Frame);
            if (SUCCEEDED(Context->Map(Staging, 0, D3D11_MAP_READ, 0, &Map)))
            {
                Color = ((const DWORD *)((const BYTE *)Map.pData + 110 * Map.RowPitch))[110] & 0xffffff;
                Context->Unmap(Staging, 0);
            }
            Staging->Release();
        }
        Context->Release();
        ok(Color == Expected || Color == Expected + 0x010000, "%s: the frame has %06lx, expected %06lx\n", Case, Color, Expected);
        Frame->Release();
        Resource->Release();
        Duplication->ReleaseFrame();
    }
    Duplication->Release();
}

enum PLACE { Shown, Covered, PartlyCovered, BehindGlass, Outside, Hidden, Cloaked };

START_TEST(duplication_protection)
{
    static const struct { const char *Name; DWORD Affinity; PLACE Place; DWORD Color; BOOL Masked; } Cases[] =
    {
        {"no affinity", WDA_NONE, Shown, ABOVE, FALSE},
        {"protected", WDA_MONITOR, Shown, BLACK, TRUE},
        {"excluded", WDA_EXCLUDEFROMCAPTURE, Shown, UNDER, TRUE},
        {"protected and covered", WDA_MONITOR, Covered, UNDER, FALSE},
        {"excluded and covered", WDA_EXCLUDEFROMCAPTURE, Covered, UNDER, FALSE},
        {"protected and partly covered", WDA_MONITOR, PartlyCovered, UNDER, TRUE},
        {"excluded and partly covered", WDA_EXCLUDEFROMCAPTURE, PartlyCovered, UNDER, TRUE},
        {"protected under a half transparent window", WDA_MONITOR, BehindGlass, 0x7f0000, TRUE},
        {"excluded under a half transparent window", WDA_EXCLUDEFROMCAPTURE, BehindGlass, UNDER, TRUE},
        {"protected outside the output", WDA_MONITOR, Outside, UNDER, FALSE},
        {"protected and hidden", WDA_MONITOR, Hidden, UNDER, FALSE},
        {"protected and cloaked", WDA_MONITOR, Cloaked, UNDER, FALSE},
    };
    HWND Under, Window, Cover;
    IDXGIAdapter *Adapter = NULL;
    IDXGIDevice *DxgiDevice = NULL;
    IDXGIOutput *Output = NULL;
    IDXGIOutput1 *Output1 = NULL;
    ID3D11Device *Device = NULL;
    WNDCLASSW WndClass = {};
    BOOL Cloak = TRUE;
    PFN_SET_ATTRIBUTE SetAttribute;
    PFN_D3D11_CREATE_DEVICE CreateDevice;

    SetProcessDPIAware();
    Flush = (PFN_FLUSH)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush");
    SetAttribute = (PFN_SET_ATTRIBUTE)GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), "DwmSetWindowAttribute");
    CreateDevice = (PFN_D3D11_CREATE_DEVICE)GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice");
    if (FAILED(CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &Device, NULL, NULL)))
    {
        skip("no device\n");
        return;
    }
    Device->QueryInterface(IID_IDXGIDevice, (void **)&DxgiDevice);
    DxgiDevice->GetAdapter(&Adapter);
    if (FAILED(Adapter->EnumOutputs(0, &Output)) || FAILED(Output->QueryInterface(IID_IDXGIOutput1, (void **)&Output1)))
    {
        skip("the adapter has no output\n");
    }
    else
    {
        WndClass.lpfnWndProc = WindowProc;
        WndClass.lpszClassName = L"DuplicationProtection";
        RegisterClassW(&WndClass);
        Under = Create(0, 0, 400, UNDER);
        for (const auto &Case : Cases)
        {
            Window = Create(Case.Place == Outside ? -5000 : 50, 50, 200, ABOVE);
            Cover = NULL;
            SetWindowDisplayAffinity(Window, Case.Affinity);
            if (Case.Place == Covered)
                Cover = Create(0, 0, 400, UNDER);
            if (Case.Place == BehindGlass)
            {
                Cover = Create(0, 0, 400, UNDER);
                SetWindowLongW(Cover, GWL_EXSTYLE, GetWindowLongW(Cover, GWL_EXSTYLE) | WS_EX_LAYERED);
                SetLayeredWindowAttributes(Cover, 0, 128, LWA_ALPHA);
                RedrawWindow(Cover, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
            }
            if (Case.Place == PartlyCovered)
                Cover = Create(0, 0, 200, UNDER);
            if (Case.Place == Hidden)
                ShowWindow(Window, SW_HIDE);
            if (Case.Place == Cloaked)
                SetAttribute(Window, DWMWA_CLOAK, &Cloak, sizeof(Cloak));
            Check(Device, Output1, Case.Name, Case.Color, Case.Masked);
            if (Cover)
                DestroyWindow(Cover);
            DestroyWindow(Window);
        }
        DestroyWindow(Under);
    }
    if (Output1)
        Output1->Release();
    if (Output)
        Output->Release();
    Adapter->Release();
    DxgiDevice->Release();
    Device->Release();
}
