/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A window with a DirectComposition tree for the pixel tests
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

#include <apitest.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <stdlib.h>
#include <string.h>

typedef HRESULT (WINAPI *PFN_D3D11_CREATE)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *,
                                           UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
typedef HRESULT (WINAPI *PFN_DCOMP_CREATE3)(IUnknown *, REFIID, void **);
typedef HRESULT (WINAPI *PFN_DWM_FLUSH)(void);

class Scene
{
public:
    HWND Window;
    ID3D11Device *Device;
    ID3D11DeviceContext *Context;
    IDXGIDevice *DxgiDevice;
    IDCompositionDesktopDevice *Desktop;
    IDCompositionDevice *Comp;
    IDCompositionTarget *Target;
    IDCompositionVisual2 *Root;
    PFN_DWM_FLUSH Flush;
    PFN_DCOMP_CREATE3 CreateDevice3;

    bool Open()
    {
        WNDCLASSW Class = {};
        PFN_D3D11_CREATE CreateDevice;
        HRESULT hr;

        memset(this, 0, sizeof(*this));
        CreateDevice = (PFN_D3D11_CREATE)GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice");
        CreateDevice3 = (PFN_DCOMP_CREATE3)GetProcAddress(LoadLibraryW(L"dcomp.dll"), "DCompositionCreateDevice3");
        Flush = (PFN_DWM_FLUSH)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush");
        if (!CreateDevice || !CreateDevice3 || !Flush)
        {
            skip("d3d11, dcomp or dwmapi is missing\n");
            return false;
        }
        Class.lpfnWndProc = DefWindowProcW;
        Class.lpszClassName = L"DCompScene";
        Class.hInstance = GetModuleHandleW(NULL);
        Class.hbrBackground = CreateSolidBrush(RGB(128, 128, 128));
        RegisterClassW(&Class);
        Window = CreateWindowExW(WS_EX_TOPMOST, Class.lpszClassName, L"", WS_POPUP | WS_VISIBLE, 60, 60, 320, 320,
                                 NULL, NULL, Class.hInstance, NULL);
        UpdateWindow(Window);
        hr = CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                          D3D11_SDK_VERSION, &Device, NULL, &Context);
        if (FAILED(hr))
            hr = CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                              D3D11_SDK_VERSION, &Device, NULL, &Context);
        ok(hr == S_OK, "D3D11CreateDevice returned %#lx\n", hr);
        if (FAILED(hr))
            return false;
        Device->QueryInterface(IID_IDXGIDevice, (void **)&DxgiDevice);
        hr = CreateDevice3(DxgiDevice, IID_IDCompositionDesktopDevice, (void **)&Desktop);
        ok(hr == S_OK, "DCompositionCreateDevice3 returned %#lx\n", hr);
        if (FAILED(hr))
            return false;
        Desktop->QueryInterface(IID_IDCompositionDevice, (void **)&Comp);
        hr = Desktop->CreateTargetForHwnd(Window, TRUE, &Target);
        ok(hr == S_OK, "CreateTargetForHwnd returned %#lx\n", hr);
        if (FAILED(hr) || !Comp)
            return false;
        Desktop->CreateVisual(&Root);
        Target->SetRoot(Root);
        return true;
    }

    void Close()
    {
        if (Target)
            Target->SetRoot(NULL);
        if (Desktop)
            Desktop->Commit();
        if (Root)
            Root->Release();
        if (Target)
            Target->Release();
        if (Comp)
            Comp->Release();
        if (Desktop)
            Desktop->Release();
        if (DxgiDevice)
            DxgiDevice->Release();
        if (Context)
            Context->Release();
        if (Device)
            Device->Release();
        if (Window)
            DestroyWindow(Window);
        UnregisterClassW(L"DCompScene", GetModuleHandleW(NULL));
    }

    void Settle()
    {
        MSG Message;

        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        for (int Frame = 0; Frame < 4; ++Frame)
            Flush();
    }

    HRESULT Commit()
    {
        HRESULT hr = Desktop->Commit();

        Desktop->WaitForCommitCompletion();
        Settle();
        return hr;
    }

    HRESULT Write(IDCompositionSurface *Surface, const RECT &Area, const DWORD *Pixels, UINT Pitch)
    {
        ID3D11Texture2D *Texture = NULL;
        POINT Offset = {0, 0};
        HRESULT hr = Surface->BeginDraw(&Area, IID_ID3D11Texture2D, (void **)&Texture, &Offset);

        if (FAILED(hr))
            return hr;
        D3D11_BOX Box = {(UINT)Offset.x, (UINT)Offset.y, 0, (UINT)(Offset.x + Area.right - Area.left),
                         (UINT)(Offset.y + Area.bottom - Area.top), 1};
        Context->UpdateSubresource(Texture, 0, &Box, Pixels, Pitch, 0);
        Texture->Release();
        return Surface->EndDraw();
    }

    HRESULT Fill(IDCompositionSurface *Surface, LONG Left, LONG Top, LONG Right, LONG Bottom, DWORD Color)
    {
        RECT Area = {Left, Top, Right, Bottom};
        UINT Count = (Right - Left) * (Bottom - Top);
        DWORD *Pixels = (DWORD *)malloc(Count * sizeof(*Pixels));

        for (UINT Index = 0; Index < Count; ++Index)
            Pixels[Index] = Color;
        HRESULT hr = Write(Surface, Area, Pixels, (Right - Left) * sizeof(*Pixels));
        free(Pixels);
        return hr;
    }

    IDCompositionSurface *Solid(UINT Width, UINT Height, DWORD Color)
    {
        IDCompositionSurface *Surface = NULL;

        Comp->CreateSurface(Width, Height, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &Surface);
        if (Surface)
            Fill(Surface, 0, 0, Width, Height, Color);
        return Surface;
    }

    /* Red and green above blue and yellow */
    IDCompositionSurface *Quad(UINT Size)
    {
        IDCompositionSurface *Surface = NULL;
        RECT Area = {0, 0, (LONG)Size, (LONG)Size};
        DWORD *Pixels = (DWORD *)malloc(Size * Size * sizeof(*Pixels));

        for (UINT Index = 0; Index < Size * Size; ++Index)
        {
            BOOL Right = Index % Size >= Size / 2, Below = Index / Size >= Size / 2;
            Pixels[Index] = Below ? (Right ? 0xffffff00 : 0xff0000ff) : (Right ? 0xff00ff00 : 0xffff0000);
        }
        Comp->CreateSurface(Size, Size, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &Surface);
        if (Surface)
            Write(Surface, Area, Pixels, Size * sizeof(*Pixels));
        free(Pixels);
        return Surface;
    }

    IDCompositionVisual2 *Visual(IUnknown *Content, float X, float Y, IDCompositionVisual *Parent = NULL)
    {
        IDCompositionVisual2 *Created = NULL;

        Desktop->CreateVisual(&Created);
        Created->SetContent(Content);
        Created->SetOffsetX(X);
        Created->SetOffsetY(Y);
        (Parent ? Parent : Root)->AddVisual(Created, TRUE, NULL);
        return Created;
    }

    DWORD Pixel(LONG X, LONG Y)
    {
        POINT Point = {X, Y};
        HDC Screen = GetDC(NULL);
        COLORREF Color;

        ClientToScreen(Window, &Point);
        Color = GetPixel(Screen, Point.x, Point.y);
        ReleaseDC(NULL, Screen);
        return GetRValue(Color) << 16 | GetGValue(Color) << 8 | GetBValue(Color);
    }

    static bool Near(DWORD A, DWORD B, int Tolerance)
    {
        for (int Shift = 0; Shift < 24; Shift += 8)
            if (abs((int)((A >> Shift) & 255) - (int)((B >> Shift) & 255)) > Tolerance)
                return false;
        return true;
    }

    /* "x,yC ...": R, G, B, Y and W are colours, k is black and . is the window itself */
    void Points(int Line, const char *Name, const char *List)
    {
        static const char Letters[] = "RGBYWk.";
        static const DWORD Colors[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffff00, 0xffffff, 0x000000, 0x808080};

        while (*List)
        {
            char *End;
            LONG X = strtol(List, &End, 10), Y = strtol(End + 1, &End, 10);
            const char *Letter = strchr(Letters, *End);
            DWORD Seen = Pixel(X, Y);

            ok_(__FILE__, Line)(Near(Seen, Colors[Letter - Letters], 24), "%s: %ld,%ld is %06lx instead of %c\n",
                                Name, X, Y, Seen, *End);
            for (List = End + 1; *List == ' ';)
                ++List;
        }
    }
};

#define POINTS(scene, name, list) (scene).Points(__LINE__, name, list)
