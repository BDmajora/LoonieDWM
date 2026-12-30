/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     What a composition surface keeps when it is scrolled, resized and trimmed
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"

#define BEING_RENDERED     ((HRESULT)0x88980801)
#define NOT_BEING_RENDERED ((HRESULT)0x88980802)

#define RETURNS(call, expected) do \
    { \
        HRESULT Returned = (call); \
        ok(Returned == (expected), #call " returned %#lx instead of %#lx\n", Returned, (HRESULT)(expected)); \
    } while (0)

static const DWORD Red = 0xffff0000, Green = 0xff00ff00, Blue = 0xff0000ff, Yellow = 0xffffff00;

START_TEST(surface_scroll)
{
    RECT Part = {0, 0, 64, 64}, Wide = {0, 0, 96, 96}, Outside = {200, 200, 300, 300};
    RECT Beyond = {-50, -50, 300, 300}, Empty = {10, 10, 10, 20}, Right = {128, 0, 256, 128};
    IDCompositionSurface *Surface, *Undrawn = NULL;
    ID3D11Texture2D *Texture = NULL;
    POINT Offset;
    Scene S;

    if (S.Open())
    {
        Surface = S.Quad(256);
        S.Visual(Surface, 0.0f, 0.0f);
        S.Commit();
        POINTS(S, "drawn", "8,8R 248,8G 8,248B 248,248Y");

        RETURNS(Surface->Scroll(NULL, NULL, 32, 16), S_OK);
        S.Commit();
        POINTS(S, "whole", "8,8R 140,8G 140,24R 168,24G 8,136B 24,136B 40,136R 40,152B 140,152B 168,152Y 248,248Y");

        RETURNS(Surface->Scroll(&Outside, NULL, 1, 1), E_INVALIDARG);
        RETURNS(Surface->Scroll(&Empty, NULL, 1, 1), E_INVALIDARG);
        RETURNS(Surface->Scroll(NULL, &Beyond, 0, 0), S_OK);
        RETURNS(Surface->Scroll(NULL, NULL, 5000, 0), S_OK);
        S.Commit();
        POINTS(S, "nothing moved", "8,8R 168,24G 40,152B 168,152Y 248,248Y");

        S.Fill(Surface, 0, 0, 256, 256, Red);
        S.Fill(Surface, 0, 0, 32, 64, Green);
        RETURNS(Surface->Scroll(&Part, &Wide, 64, 64), S_OK);
        S.Commit();
        POINTS(S, "clipped", "8,8G 40,8R 68,68G 92,92G 100,68R 68,100R");

        S.Fill(Surface, 0, 0, 256, 256, Blue);
        S.Fill(Surface, 128, 0, 192, 128, Yellow);
        RETURNS(Surface->Scroll(&Right, NULL, -32, 0), S_OK);
        S.Commit();
        POINTS(S, "onto itself", "90,8B 100,8Y 156,8Y 164,8B 220,8B 228,8B 100,132B");

        RETURNS(Surface->BeginDraw(NULL, IID_ID3D11Texture2D, (void **)&Texture, &Offset), S_OK);
        RETURNS(Surface->Scroll(NULL, NULL, 1, 1), BEING_RENDERED);
        RETURNS(Surface->SuspendDraw(), S_OK);
        RETURNS(Surface->Scroll(NULL, NULL, 1, 1), BEING_RENDERED);
        RETURNS(Surface->SuspendDraw(), BEING_RENDERED);
        RETURNS(Surface->ResumeDraw(), S_OK);
        RETURNS(Surface->SuspendDraw(), S_OK);
        if (Texture)
            Texture->Release();
        RETURNS(Surface->EndDraw(), S_OK);
        RETURNS(Surface->EndDraw(), NOT_BEING_RENDERED);
        RETURNS(Surface->ResumeDraw(), NOT_BEING_RENDERED);
        RETURNS(Surface->SuspendDraw(), NOT_BEING_RENDERED);

        S.Comp->CreateSurface(32, 32, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &Undrawn);
        RETURNS(Undrawn->Scroll(NULL, NULL, 1, 1), E_INVALIDARG);
        Undrawn->Release();
        Surface->Release();
    }
    S.Close();
}

static void
CheckCreation(Scene &S)
{
    static const struct { UINT Width, Height; DXGI_FORMAT Format; DXGI_ALPHA_MODE Alpha; HRESULT Result; } Cases[] =
    {
        {0, 0, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, S_OK},
        {1, 0, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, S_OK},
        {16385, 1, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, S_OK},
        {1 << 24, 1 << 24, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, S_OK},
        {(1 << 24) + 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, E_INVALIDARG},
        {1, 0x7fffffff, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, E_INVALIDARG},
        {8, 8, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_ALPHA_MODE_PREMULTIPLIED, S_OK},
        {8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, S_OK},
        {8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_UNSPECIFIED, S_OK},
        {8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_STRAIGHT, E_INVALIDARG},
        {8, 8, DXGI_FORMAT_R8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, E_INVALIDARG},
    };
    IDCompositionVirtualSurface *Surface;
    IDCompositionSurfaceFactory *Factory = NULL;
    IUnknown *Same;

    for (UINT Index = 0; Index < ARRAYSIZE(Cases); ++Index)
    {
        Surface = (IDCompositionVirtualSurface *)1;
        HRESULT hr = S.Desktop->CreateVirtualSurface(Cases[Index].Width, Cases[Index].Height, Cases[Index].Format,
                                                     Cases[Index].Alpha, &Surface);
        ok(hr == Cases[Index].Result, "%u: %#lx instead of %#lx\n", Index, hr, Cases[Index].Result);
        ok((Surface != NULL) == SUCCEEDED(Cases[Index].Result), "%u: got %p\n", Index, Surface);
        if (FAILED(hr))
            continue;
        RETURNS(Surface->QueryInterface(IID_IDCompositionSurface, (void **)&Same), S_OK);
        Same->Release();
        RETURNS(Surface->QueryInterface(IID_IDCompositionVirtualSurface, (void **)&Same), S_OK);
        Same->Release();
        Surface->Release();
    }
    RETURNS(S.Desktop->CreateVirtualSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, NULL),
            E_INVALIDARG);
    S.Desktop->CreateSurfaceFactory(S.DxgiDevice, &Factory);
    RETURNS(Factory->CreateVirtualSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &Surface), S_OK);
    if (Surface)
        Surface->Release();
    Factory->Release();
}

START_TEST(virtual_surface)
{
    RECT Near = {32, 32, 96, 96}, Outside = {3990, 0, 4001, 10}, Empty = {10, 10, 10, 20}, All = {0, 0, 9000, 9000};
    RECT Inverted[2] = {{0, 0, 10, 10}, {9, 9, 5, 5}}, Two[2] = {{48, 48, 96, 96}, {2000, 1000, 2050, 1100}};
    IDCompositionVirtualSurface *Surface = NULL;
    IDCompositionVisual2 *Visual;
    ID3D11Texture2D *Texture = NULL;
    D2D_MATRIX_3X2_F Double = {{{2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f}}};
    D2D_MATRIX_3X2_F Unit = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}}};
    POINT Offset;
    Scene S;

    if (S.Open())
    {
        CheckCreation(S);
        S.Desktop->CreateVirtualSurface(4000, 3000, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &Surface);
    }
    if (Surface)
    {
        Visual = S.Visual(Surface, 0.0f, 0.0f);
        S.Commit();
        POINTS(S, "undrawn", "8,8. 160,160.");

        RETURNS(Surface->BeginDraw(&Outside, IID_ID3D11Texture2D, (void **)&Texture, &Offset), E_INVALIDARG);
        RETURNS(Surface->BeginDraw(&Empty, IID_ID3D11Texture2D, (void **)&Texture, &Offset), E_INVALIDARG);
        RETURNS(S.Fill(Surface, 32, 32, 96, 96, Red), S_OK);
        S.Commit();
        POINTS(S, "red", "28,64. 36,64R 92,92R 100,64. 64,100.");

        RETURNS(S.Fill(Surface, 2000, 1000, 2100, 1100, Green), S_OK);
        Visual->SetOffsetX(-1900.0f);
        Visual->SetOffsetY(-900.0f);
        S.Commit();
        POINTS(S, "far green", "96,150. 104,104G 196,196G 204,150. 36,64.");
        Visual->SetTransform(&Double);
        Visual->SetOffsetX(-4000.0f + 20.0f);
        Visual->SetOffsetY(-2000.0f + 20.0f);
        S.Commit();
        POINTS(S, "twice the size", "16,100. 24,24G 90,90G 116,68G 118,116G 216,216G 224,100.");
        Visual->SetTransform(&Unit);

        RETURNS(S.Fill(Surface, 1990, 900, 2310, 1220, Blue), S_OK);
        RETURNS(S.Fill(Surface, 2040, 1020, 2056, 1030, Yellow), S_OK);
        Visual->SetOffsetX(-1990.0f);
        Visual->SetOffsetY(-900.0f);
        S.Commit();
        POINTS(S, "drawn over", "4,4B 316,316B 48,125B 52,122Y 57,122Y 59,122Y 64,128Y 68,125B 60,118B 60,132B");

        RETURNS(Surface->Resize(2050, 1050), S_OK);
        S.Commit();
        POINTS(S, "smaller", "4,4B 52,125Y 58,125Y 62,125. 40,148B 40,152.");
        RETURNS(Surface->Resize(5000, 5000), S_OK);
        S.Commit();
        POINTS(S, "larger again", "4,4B 52,125Y 58,125Y 62,125. 40,148B 40,152.");

        RETURNS(Surface->Trim(Two, 2), S_OK);
        S.Commit();
        POINTS(S, "trimmed", "4,4. 8,104. 12,104B 52,125Y 40,98. 40,102B");
        Visual->SetOffsetX(0.0f);
        Visual->SetOffsetY(0.0f);
        S.Commit();
        POINTS(S, "a corner of red", "36,64. 44,44. 52,52R 92,92R");
        RETURNS(Surface->Trim(NULL, 1), E_INVALIDARG);
        RETURNS(Surface->Trim(Inverted, 2), E_INVALIDARG);
        RETURNS(Surface->Trim(&All, 1), S_OK);
        S.Commit();
        POINTS(S, "all kept", "52,52R 92,92R");
        RETURNS(Surface->Trim(NULL, 0), S_OK);
        S.Commit();
        POINTS(S, "nothing kept", "52,52. 92,92.");

        S.Fill(Surface, 32, 32, 96, 96, Red);
        RETURNS(Surface->Scroll(&Near, NULL, 16, 0), S_OK);
        S.Commit();
        POINTS(S, "scrolled", "36,64R 92,64R 108,64R 116,64.");

        S.Fill(Surface, 0, 0, 320, 320, Blue);
        S.Fill(Surface, 16, 16, 32, 32, Yellow);
        S.Commit();
        POINTS(S, "part", "8,8B 20,20Y 28,28Y 36,36B 316,316B");

        RETURNS(Surface->BeginDraw(&Near, IID_ID3D11Texture2D, (void **)&Texture, &Offset), S_OK);
        RETURNS(Surface->Resize(100, 100), BEING_RENDERED);
        RETURNS(Surface->Trim(NULL, 0), BEING_RENDERED);
        if (Texture)
            Texture->Release();
        RETURNS(Surface->EndDraw(), S_OK);

        RETURNS(Surface->Resize((1 << 24) + 1, 1), E_INVALIDARG);
        RETURNS(Surface->Resize(0, 0), S_OK);
        RETURNS(Surface->BeginDraw(NULL, IID_ID3D11Texture2D, (void **)&Texture, &Offset), E_INVALIDARG);
        RETURNS(Surface->Resize(4000, 3000), S_OK);
        S.Commit();
        POINTS(S, "empty after no size", "8,8. 20,20. 316,316.");
        S.Fill(Surface, 0, 0, 64, 64, Green);
        S.Commit();
        POINTS(S, "usable after no size", "8,8G 60,60G 68,68.");
        Visual->SetContent(NULL);
        S.Commit();
        POINTS(S, "taken away", "8,8.");
        Surface->Release();
    }
    S.Close();
}
