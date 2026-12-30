/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the filter effects of DirectComposition
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"

#define EFFECTS 13

static IDCompositionDevice3 *Device3;

static float
NotANumber(void)
{
    DWORD Bits = 0x7fc00000;
    float Value;

    memcpy(&Value, &Bits, sizeof(Value));
    return Value;
}

template<typename T> static T *
Make(HRESULT (STDMETHODCALLTYPE IDCompositionDevice3::*Create)(T **))
{
    T *Effect = NULL;
    HRESULT hr = (Device3->*Create)(&Effect);

    ok(hr == S_OK, "creating an effect returned %#lx\n", hr);
    return Effect;
}
#define MAKE(name) Make(&IDCompositionDevice3::Create##name##Effect)

struct Pixels
{
    DWORD Data[176 * 176];

    /* The window from 24,24 */
    void Read(Scene &S)
    {
        BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER), 176, -176, 1, 32, BI_RGB}};
        HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen);
        POINT Point = {24, 24};
        void *Bits = NULL;
        HBITMAP Bitmap = CreateDIBSection(Memory, &Info, DIB_RGB_COLORS, &Bits, NULL, 0);
        HGDIOBJ Old = SelectObject(Memory, Bitmap);

        ClientToScreen(S.Window, &Point);
        BitBlt(Memory, 0, 0, 176, 176, Screen, Point.x, Point.y, SRCCOPY);
        GdiFlush();
        memcpy(Data, Bits, sizeof(Data));
        SelectObject(Memory, Old);
        DeleteObject(Bitmap);
        DeleteDC(Memory);
        ReleaseDC(NULL, Screen);
    }

    DWORD At(LONG X, LONG Y) const
    {
        return Data[(Y - 24) * 176 + X - 24] & 0xffffff;
    }
};

static Pixels Seen;

static void
CheckAt(int Line, const char *Name, LONG X, LONG Y, DWORD Color, int Tolerance)
{
    ok_(__FILE__, Line)(Scene::Near(Seen.At(X, Y), Color, Tolerance), "%s: %ld,%ld is %06lx instead of %06lx\n",
                        Name, X, Y, Seen.At(X, Y), Color);
}

/* The opaque visual at 32,32, its half transparent child at 128,32 and the window beside them */
static void
Check(int Line, Scene &S, const char *Name, DWORD Inside, DWORD Child, DWORD Outside = 0x808080)
{
    S.Commit();
    Seen.Read(S);
    CheckAt(Line, Name, 64, 64, Inside, 2);
    CheckAt(Line, Name, 160, 64, Child, 2);
    CheckAt(Line, Name, 26, 64, Outside, 2);
}
#define CHECK(name, ...) Check(__LINE__, S, name, __VA_ARGS__)

static void
CheckEdge(int Line, const char *Name, const DWORD *Colors)
{
    for (LONG Index = 0; Index < 4; ++Index)
        CheckAt(Line, Name, 24 + 4 * Index, 64, Colors[Index], 3);
}

static void
TestObjects(Scene &S, IUnknown **Effects, IDCompositionVisual2 *Visual, IDCompositionSurface *Surface)
{
    static const IID *const Own[EFFECTS] =
    {
        &IID_IDCompositionGaussianBlurEffect, &IID_IDCompositionBrightnessEffect, &IID_IDCompositionColorMatrixEffect,
        &IID_IDCompositionShadowEffect, &IID_IDCompositionHueRotationEffect, &IID_IDCompositionSaturationEffect,
        &IID_IDCompositionTurbulenceEffect, &IID_IDCompositionLinearTransferEffect,
        &IID_IDCompositionTableTransferEffect, &IID_IDCompositionCompositeEffect, &IID_IDCompositionBlendEffect,
        &IID_IDCompositionArithmeticCompositeEffect, &IID_IDCompositionAffineTransform2DEffect,
    };
    static const BYTE Inputs[EFFECTS] = {1, 1, 1, 1, 1, 1, 0, 1, 1, 4, 4, 2, 1};
    /* What each effect shows before anything is set: the visual and its child */
    static const DWORD Defaults[EFFECTS][2] =
    {
        {0x4080c0, 0x6080a0}, {0x4080c0, 0x6080a0}, {0x4080c0, 0x6080a0}, {0x000000, 0x404040}, {0x4080c0, 0x6080a0},
        {0x5b7b9b, 0x6e7e8e}, {0x808080, 0x808080}, {0x4080c0, 0x6080a0}, {0x4080c0, 0x6080a0}, {0x000000, 0x000000},
        {0x000000, 0x000000}, {0x000000, 0x000000}, {0x4080c0, 0x6080a0},
    };
    HRESULT hr;

    for (UINT Index = 0; Index < EFFECTS; ++Index)
    {
        IDCompositionFilterEffect *Filter = NULL;
        IUnknown *Found;
        char Name[32];

        sprintf(Name, "effect %u", Index);
        hr = Effects[Index]->QueryInterface(IID_IDCompositionFilterEffect, (void **)&Filter);
        ok(hr == S_OK, "%s: IDCompositionFilterEffect %#lx\n", Name, hr);
        if (!Filter)
            continue;
        hr = Filter->QueryInterface(IID_IDCompositionEffect, (void **)&Found);
        ok(hr == S_OK, "%s: IDCompositionEffect %#lx\n", Name, hr);
        if (SUCCEEDED(hr))
            Found->Release();
        for (UINT Other = 0; Other < EFFECTS; ++Other)
        {
            hr = Filter->QueryInterface(*Own[Other], (void **)&Found);
            ok(hr == (Other == Index ? S_OK : E_NOINTERFACE), "%s: interface of effect %u %#lx\n", Name, Other, hr);
            if (SUCCEEDED(hr))
                Found->Release();
        }
        hr = Filter->QueryInterface(IID_IDCompositionTransform3D, (void **)&Found);
        ok(hr == E_NOINTERFACE, "%s: IDCompositionTransform3D %#lx\n", Name, hr);

        hr = Visual->SetEffect(Filter);
        ok(hr == S_OK, "%s: SetEffect %#lx\n", Name, hr);
        S.Commit();
        Seen.Read(S);
        CheckAt(__LINE__, Name, 64, 64, Defaults[Index][0], 2);
        CheckAt(__LINE__, Name, 160, 64, Defaults[Index][1], 2);
        Visual->SetEffect(NULL);

        for (UINT Input = 0; Input < 4; ++Input)
        {
            HRESULT Expected = Input < Inputs[Index] ? S_OK : E_INVALIDARG;

            hr = Filter->SetInput(Input, NULL, 0);
            ok(hr == Expected, "%s: SetInput(%u, NULL) %#lx\n", Name, Input, hr);
            hr = Filter->SetInput(Input, Surface, 0);
            ok(hr == Expected, "%s: SetInput(%u, surface) %#lx\n", Name, Input, hr);
            hr = Filter->SetInput(Input, Effects[(Index + 1) % EFFECTS], 0);
            ok(hr == Expected, "%s: SetInput(%u, effect) %#lx\n", Name, Input, hr);
            hr = Filter->SetInput(Input, Filter, 0);
            ok(hr == Expected, "%s: SetInput(%u, itself) %#lx\n", Name, Input, hr);
            hr = Filter->SetInput(Input, Visual, 0);
            ok(hr == E_INVALIDARG, "%s: SetInput(%u, visual) %#lx\n", Name, Input, hr);
            Filter->SetInput(Input, NULL, 0);
        }
        Filter->Release();
    }
    CHECK("no effect", 0x4080c0, 0x6080a0);
}

static void
TestBlur(Scene &S, IDCompositionVisual2 *Visual)
{
    static const DWORD Four[4] = {0x7e8081, 0x74808c, 0x5d80a4, 0x4981b8};
    static const DWORD Sixteen[4] = {0x6c8093, 0x678099, 0x61809f, 0x5a7fa6};
    static const DWORD Clipped[4] = {0x808080, 0x808080, 0x5d80a4, 0x4981b8};
    static const DWORD RedShadow[4] = {0x817e7e, 0x8c7373, 0xa35d5d, 0xb74949};
    IDCompositionGaussianBlurEffect *Blur = MAKE(GaussianBlur);
    IDCompositionShadowEffect *Shadow = MAKE(Shadow);
    D2D_RECT_F Half = {0, 0, 32, 64};
    D2D_VECTOR_4F Red = {1, 0, 0, 1};
    D2D_MATRIX_3X2_F Turn = {{{0, 1, -1, 0, 64, 0}}};
    HRESULT hr;

    if (!Blur || !Shadow)
        return;
    hr = Blur->SetStandardDeviation(NotANumber());
    ok(hr == E_INVALIDARG, "SetStandardDeviation(NaN) returned %#lx\n", hr);
    hr = Blur->SetStandardDeviation(251.0f);
    ok(hr == S_OK, "SetStandardDeviation(251) returned %#lx\n", hr);
    hr = Blur->SetStandardDeviation(-4.0f);
    ok(hr == S_OK, "SetStandardDeviation(-4) returned %#lx\n", hr);
    Visual->SetEffect(Blur);
    CHECK("blur -4", 0x808080, 0x808080);
    Blur->SetStandardDeviation(0.0f);
    CHECK("blur 0", 0x4080c0, 0x6080a0);
    CheckAt(__LINE__, "blur 0", 31, 64, 0x808080, 1);
    CheckAt(__LINE__, "blur 0", 32, 64, 0x4080c0, 1);
    Blur->SetStandardDeviation(4.0f);
    CHECK("blur 4", 0x4080c0, 0x6080a0, 0x7b8085);
    CheckEdge(__LINE__, "blur 4", Four);
    Blur->SetStandardDeviation(16.0f);
    CHECK("blur 16", 0x4680bb, 0x63809d, 0x698097);
    CheckEdge(__LINE__, "blur 16", Sixteen);
    hr = Blur->SetBorderMode(1);
    ok(hr == S_OK, "SetBorderMode(1) returned %#lx\n", hr);
    Blur->SetStandardDeviation(4.0f);
    CHECK("hard blur", 0x4080c0, 0x6080a0);
    CheckAt(__LINE__, "hard blur", 31, 64, 0x808080, 1);
    CheckAt(__LINE__, "hard blur", 32, 64, 0x4080c0, 2);
    hr = Blur->SetBorderMode(2);
    ok(hr == S_OK, "SetBorderMode(2) returned %#lx\n", hr);
    CHECK("bad border", 0x808080, 0x808080);
    Blur->SetBorderMode(0);

    /* The clip cuts the result, not what is blurred */
    Visual->SetClip(&Half);
    S.Commit();
    Seen.Read(S);
    CheckEdge(__LINE__, "clipped blur", Clipped);
    CheckAt(__LINE__, "clipped blur", 63, 64, 0x4080c0, 2);
    CheckAt(__LINE__, "clipped blur", 64, 64, 0x808080, 2);
    Visual->SetClipObject(NULL);

    Visual->SetTransform(&Turn);
    S.Commit();
    Seen.Read(S);
    CheckEdge(__LINE__, "turned blur", Four);
    Turn = {{{2, 0, 0, 2, 0, 0}}};
    Visual->SetTransform(&Turn);
    S.Commit();
    Seen.Read(S);
    CheckEdge(__LINE__, "enlarged blur", Four);
    Turn = {{{1, 0, 0, 1, 0, 0}}};
    Visual->SetTransform(&Turn);

    hr = Shadow->SetStandardDeviation(0.0f);
    ok(hr == S_OK, "SetStandardDeviation returned %#lx\n", hr);
    hr = Shadow->SetColor(&Red);
    ok(hr == S_OK, "SetColor returned %#lx\n", hr);
    Visual->SetEffect(Shadow);
    CHECK("shadow", 0xff0000, 0xc04040);
    Shadow->SetStandardDeviation(4.0f);
    Shadow->SetAlpha(0.5f);
    CHECK("soft shadow", 0xc04040, 0xa06060, 0x857a7a);
    CheckEdge(__LINE__, "soft shadow", RedShadow);
    Visual->SetEffect(NULL);
    Blur->Release();
    Shadow->Release();
}

static void
TestColors(Scene &S, IDCompositionVisual2 *Visual)
{
    static const struct
    {
        float WhiteX, WhiteY, BlackX, BlackY;
        BYTE Shades[5]; /* of 0, 64, 128, 192 and 255 */
    } Curves[] =
    {
        {1.0f, 1.0f, 0.0f, 0.0f, {0x00, 0x40, 0x80, 0xc0, 0xff}},
        {0.5f, 1.0f, 0.0f, 0.25f, {0x40, 0xb8, 0xff, 0xff, 0xff}},
        {0.5f, 1.0f, 0.0f, 0.0f, {0x00, 0xa1, 0xff, 0xff, 0xff}},
        {1.0f, 0.5f, 0.0f, 0.0f, {0x00, 0x19, 0x32, 0x54, 0x80}},
        {1.0f, 1.0f, 0.5f, 0.0f, {0x00, 0x00, 0x01, 0x81, 0xff}},
        {1.0f, 1.0f, 0.0f, 0.5f, {0x80, 0xa0, 0xc0, 0xe0, 0xff}},
        {1.0f, 2.0f, 0.0f, -1.0f, {0x00, 0x40, 0x80, 0xc0, 0xff}},
    };
    static const BYTE Shades[] = {0, 64, 128, 192, 255};
    static DWORD RampPixels[80 * 64];
    const RECT RampArea = {0, 0, 80, 64};
    IDCompositionBrightnessEffect *Bright = MAKE(Brightness);
    IDCompositionColorMatrixEffect *Matrix = MAKE(ColorMatrix);
    IDCompositionHueRotationEffect *Hue = MAKE(HueRotation);
    IDCompositionSaturationEffect *Saturation = MAKE(Saturation);
    IDCompositionLinearTransferEffect *Linear = MAKE(LinearTransfer);
    IDCompositionTableTransferEffect *Table = MAKE(TableTransfer);
    IDCompositionSurface *Ramp = NULL, *Kept = S.Solid(64, 64, 0xff4080c0);
    D2D_MATRIX_5X4_F Swap = {};
    const float Two[] = {1.0f, 0.0f}, Three[] = {1.0f, 0.0f, 0.5f}, FourValues[] = {0.0f, 1.0f, 0.0f, 1.0f};
    HRESULT hr;

    if (!Bright || !Matrix || !Hue || !Saturation || !Linear || !Table)
        return;

    Visual->SetEffect(Matrix);
    Swap.m[0][1] = Swap.m[1][2] = Swap.m[2][0] = Swap.m[3][3] = 1.0f;
    Swap.m[4][0] = 0.25f;
    hr = Matrix->SetMatrix(&Swap);
    ok(hr == S_OK, "SetMatrix returned %#lx\n", hr);
    CHECK("matrix", 0xff4080, 0xc06080);
    Matrix->SetAlphaMode(2);
    CHECK("matrix without unpremultiply", 0xff4080, 0xe06080);
    hr = Matrix->SetMatrixElement(5, 0, 0.5f);
    ok(hr == E_INVALIDARG, "SetMatrixElement(5, 0) returned %#lx\n", hr);
    hr = Matrix->SetMatrixElement(3, 3, 0.5f);
    ok(hr == S_OK, "SetMatrixElement(3, 3) returned %#lx\n", hr);
    Matrix->SetClampOutput(TRUE);
    CHECK("matrix element", 0xff80c0, 0xff80a0);

    Visual->SetEffect(Hue);
    hr = Hue->SetAngle(NotANumber());
    ok(hr == E_INVALIDARG, "SetAngle(NaN) returned %#lx\n", hr);
    Hue->SetAngle(90.0f);
    CHECK("hue 90", 0xc05cae, 0xa06e97);
    Hue->SetAngle(120.0f);
    CHECK("hue 120", 0xd25b82, 0xa96d81);
    hr = Hue->SetAngle(720.0f);
    ok(hr == S_OK, "SetAngle(720) returned %#lx\n", hr);
    CHECK("hue 720", 0x4080c0, 0x6080a0);

    Visual->SetEffect(Saturation);
    Saturation->SetSaturation(0.0f);
    CHECK("saturation 0", 0x777777, 0x7b7b7b);
    hr = Saturation->SetSaturation(2.0f);
    ok(hr == S_OK, "SetSaturation(2) returned %#lx\n", hr);
    CHECK("saturation 2", 0x0989ff, 0x4585c5);

    Visual->SetEffect(Linear);
    Linear->SetRedSlope(0.5f);
    Linear->SetGreenYIntercept(0.25f);
    Linear->SetBlueDisable(TRUE);
    Linear->SetBlueSlope(0.0f);
    CHECK("linear", 0x20c0c0, 0x50a0a0);
    Linear->SetAlphaSlope(0.5f);
    CHECK("linear alpha", 0x50a0a0, 0x689090);
    Linear->SetRedSlope(4.0f);
    Linear->SetClampOutput(TRUE);
    CHECK("linear clamp", 0xc0a0a0, 0xa09090);

    Linear->SetAlphaSlope(1.0f);
    Linear->SetBlueDisable(FALSE);
    Linear->SetBlueSlope(1.0f);
    Linear->SetGreenYIntercept(0.0f);
    Linear->SetRedSlope(0.0f);
    Saturation->SetSaturation(0.0f);
    hr = Linear->SetInput(0, Saturation, 0);
    ok(hr == S_OK, "SetInput returned %#lx\n", hr);
    CHECK("chain", 0x007777, 0x407b7b);
    Saturation->SetSaturation(1.0f);
    CHECK("changed chain", 0x0080c0, 0x4080a0);
    Linear->SetInput(0, NULL, 0);

    IDCompositionAnimation *Animation = NULL;
    S.Comp->CreateAnimation(&Animation);
    Animation->AddCubic(0.0, 1.0f, -10.0f, 0.0f, 0.0f);
    Animation->End(0.1, 0.0f);
    hr = Linear->SetGreenSlopeAnimation(Animation);
    ok(hr == S_OK, "SetGreenSlope returned %#lx\n", hr);
    S.Commit();
    for (int Frame = 0; Frame < 20; ++Frame)
        S.Flush();
    CHECK("animated", 0x0000c0, 0x4040a0);
    Animation->Release();

    S.Comp->CreateSurface(80, 64, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &Ramp);
    for (LONG Index = 0; Index < 80 * 64; ++Index)
        RampPixels[Index] = 0xff000000 | Shades[Index % 80 / 16] * 0x10101;
    S.Write(Ramp, RampArea, RampPixels, 80 * sizeof(DWORD));
    Visual->SetContent(Ramp);
    hr = Bright->SetWhitePointX(NotANumber());
    ok(hr == E_INVALIDARG, "SetWhitePointX(NaN) returned %#lx\n", hr);
    Visual->SetEffect(Bright);
    for (UINT Index = 0; Index < ARRAYSIZE(Curves); ++Index)
    {
        D2D_VECTOR_2F White = {Curves[Index].WhiteX, Curves[Index].WhiteY};
        D2D_VECTOR_2F Black = {Curves[Index].BlackX, Curves[Index].BlackY};

        hr = Bright->SetWhitePoint(&White);
        ok(hr == S_OK, "curve %u: SetWhitePoint returned %#lx\n", Index, hr);
        hr = Bright->SetBlackPoint(&Black);
        ok(hr == S_OK, "curve %u: SetBlackPoint returned %#lx\n", Index, hr);
        S.Commit();
        Seen.Read(S);
        for (LONG Shade = 0; Shade < 5; ++Shade)
            CheckAt(__LINE__, "brightness", 40 + 16 * Shade, 64, Curves[Index].Shades[Shade] * 0x10101, 2);
    }

    Visual->SetEffect(Table);
    hr = Table->SetRedTable(Three, 3);
    ok(hr == S_OK, "SetRedTable returned %#lx\n", hr);
    hr = Table->SetGreenTable(FourValues, 4);
    ok(hr == S_OK, "SetGreenTable returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "table", 40, 64, 0xff0000, 2);
    CheckAt(__LINE__, "table", 56, 64, 0x7fbf40, 2);
    CheckAt(__LINE__, "table", 72, 64, 0x007f80, 2);
    CheckAt(__LINE__, "table", 88, 64, 0x4142bf, 2);
    CheckAt(__LINE__, "table", 104, 64, 0x80ffff, 2);
    for (UINT Index = 0; Index < 4; ++Index)
    {
        hr = Table->SetRedTableValue(Index, 0.5f);
        ok(hr == (Index < 3 ? S_OK : E_INVALIDARG), "SetRedTableValue(%u) returned %#lx\n", Index, hr);
        hr = Table->SetAlphaTableValue(Index, 0.5f);
        ok(hr == E_INVALIDARG, "SetAlphaTableValue(%u) without a table returned %#lx\n", Index, hr);
    }
    hr = Table->SetRedTable(Two, 1);
    ok(hr == S_OK, "SetRedTable of one value returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "table of one", 72, 64, 0x808080, 2);

    Visual->SetEffect(NULL);
    Visual->SetContent(Kept);
    Ramp->Release();
    Kept->Release();
    Bright->Release();
    Matrix->Release();
    Hue->Release();
    Saturation->Release();
    Linear->Release();
    Table->Release();
}

static void
TestPairs(Scene &S, IDCompositionVisual2 *Visual)
{
    /* 80008000 over the opaque 4080c0 */
    static const DWORD Composites[] =
    {
        0x20c060, 0x4080c0, 0x40c040, 0x6080a0, 0x808080, 0x6080a0, 0x20c060, 0x6080a0, 0x6080a0, 0x40ffc0, 0x40c040,
        0x40c040, 0x207f60,
    };
    /* ff80c020 with ff4080c0 */
    static const DWORD Blends[] =
    {
        0x206018, 0xa0e0c8, 0x408020, 0x80c0c0, 0x80c020, 0x005600, 0x004100, 0x4080c0, 0x80c020, 0x81ffdc, 0xc0ffe0,
        0x40c091, 0x409b9c, 0x41c030, 0x40ff04, 0x41ff01, 0x408140, 0x00ff00, 0x4040a0, 0x807fb0, 0x5e9111, 0x3383d3,
        0x5a9600, 0x67a7e7, 0x0000a0, 0x80aaff, 0x808080,
    };
    IDCompositionCompositeEffect *Composite = MAKE(Composite);
    IDCompositionBlendEffect *Blend = MAKE(Blend);
    IDCompositionArithmeticCompositeEffect *Arithmetic = MAKE(ArithmeticComposite);
    IDCompositionSurface *Sheer = S.Solid(64, 64, 0x80008000), *Leaf = S.Solid(64, 64, 0xff80c020);
    IDCompositionSurface *Tall = S.Solid(32, 96, 0xff80c020), *Own = S.Solid(64, 64, 0xff4080c0);
    IDCompositionSurface *Dim = S.Solid(64, 64, 0x80204060);
    D2D_VECTOR_4F Factors = {0.0f, 0.5f, 0.5f, 0.0f};
    HRESULT hr;

    if (!Composite || !Blend || !Arithmetic)
        return;

    Visual->SetEffect(Composite);
    hr = Composite->SetInput(1, Sheer, 0);
    ok(hr == S_OK, "SetInput returned %#lx\n", hr);
    for (UINT Mode = 0; Mode < ARRAYSIZE(Composites); ++Mode)
    {
        hr = Composite->SetMode(Mode);
        ok(hr == S_OK, "composite mode %u returned %#lx\n", Mode, hr);
        S.Commit();
        Seen.Read(S);
        ok(Scene::Near(Seen.At(64, 64), Composites[Mode], 2), "composite mode %u: %06lx instead of %06lx\n", Mode,
           Seen.At(64, 64), Composites[Mode]);
    }
    Visual->SetEffect(Blend);
    Blend->SetInput(1, Leaf, 0);
    for (UINT Mode = 0; Mode < ARRAYSIZE(Blends); ++Mode)
    {
        hr = Blend->SetMode(Mode);
        ok(hr == S_OK, "blend mode %u returned %#lx\n", Mode, hr);
        S.Commit();
        Seen.Read(S);
        ok(Scene::Near(Seen.At(64, 64), Blends[Mode], 2), "blend mode %u: %06lx instead of %06lx\n", Mode,
           Seen.At(64, 64), Blends[Mode]);
    }

    /* An input is transparent outside its own rectangle */
    Visual->SetContent(Dim);
    Blend->SetMode(1);
    Blend->SetInput(1, Tall, 0);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "tall screen", 63, 64, 0x90d074, 2);
    CheckAt(__LINE__, "tall screen", 65, 64, 0x6080a0, 2);
    CheckAt(__LINE__, "tall screen", 40, 120, 0x80c020, 2);
    CheckAt(__LINE__, "tall screen", 70, 120, 0x808080, 2);
    CheckAt(__LINE__, "tall screen", 40, 130, 0x808080, 2);

    Visual->SetEffect(Arithmetic);
    Arithmetic->SetInput(1, Tall, 0);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "product", 40, 64, 0x50704c, 2);
    CheckAt(__LINE__, "product", 65, 64, 0x808080, 2);
    CheckAt(__LINE__, "product", 40, 120, 0x808080, 2);
    Arithmetic->SetCoefficient2(0.5f);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "product and first", 40, 64, 0x40705c, 2);
    CheckAt(__LINE__, "product and first", 65, 64, 0x708090, 2);
    CheckAt(__LINE__, "product and first", 40, 120, 0x808080, 2);
    Arithmetic->SetCoefficient1(0.0f);
    Arithmetic->SetCoefficient2(0.0f);
    Arithmetic->SetCoefficient3(0.5f);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "second", 40, 64, 0x80a050, 2);
    CheckAt(__LINE__, "second", 65, 64, 0x808080, 2);
    CheckAt(__LINE__, "second", 40, 120, 0x80a050, 2);

    Visual->SetContent(Own);
    Arithmetic->SetInput(1, Leaf, 0);
    hr = Arithmetic->SetCoefficients(&Factors);
    ok(hr == S_OK, "SetCoefficients returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "mean", 64, 64, 0x60a070, 2);
    Arithmetic->SetCoefficient1(1.0f);
    Arithmetic->SetCoefficient4(0.25f);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "all factors", 64, 64, 0xc0ffc8, 2);
    CheckAt(__LINE__, "all factors", 26, 64, 0x808080, 2);

    Visual->SetEffect(NULL);
    Sheer->Release();
    Leaf->Release();
    Tall->Release();
    Own->Release();
    Dim->Release();
    Composite->Release();
    Blend->Release();
    Arithmetic->Release();
}

static void
CheckNoise(int Line, const char *Name, LONG X, LONG Y, const DWORD (*Colors)[5])
{
    for (LONG Row = 0; Row < 3; ++Row)
        for (LONG Column = 0; Column < 5; ++Column)
            CheckAt(Line, Name, X + 4 * Column, Y + 8 * Row, Colors[Row][Column], 3);
}

static void
TestNoise(Scene &S, IDCompositionVisual2 *Visual)
{
    static const DWORD Plain[3][5] =
    {
        {0x808080, 0x845b92, 0x7f6992, 0x7a876c, 0x697669},
        {0x88728b, 0x725d82, 0x7b5a89, 0x767996, 0x929f93},
        {0x7f8182, 0x986263, 0x8d744a, 0x769556, 0x7c8399},
    };
    static const DWORD Stitched[3][5] =
    {
        {0x808080, 0x845d91, 0x806495, 0x7d8772, 0x6a7b64},
        {0x8b728b, 0x765b84, 0x7b528a, 0x756994, 0x8c9795},
        {0x7f877c, 0x8f6d5f, 0x917746, 0x7b984a, 0x7d908b},
    };
    static const DWORD Direct[3][5] =
    {
        {0x808080, 0x826c8a, 0x807589, 0x7c8376, 0x757b75},
        {0x837985, 0x7c7681, 0x7e7382, 0x7b7d8b, 0x8d968d},
        {0x7f8182, 0x8c7171, 0x867b68, 0x7a8c67, 0x7e828e},
    };
    IDCompositionTurbulenceEffect *Noise = MAKE(Turbulence);
    IDCompositionLinearTransferEffect *Opaque = MAKE(LinearTransfer);
    D2D_VECTOR_2F Frequency = {0.1f, 0.1f}, Size = {64.0f, 64.0f}, Offset = {8.0f, 4.0f};
    HRESULT hr;

    if (!Noise || !Opaque)
        return;
    Opaque->SetAlphaSlope(0.0f);
    Opaque->SetAlphaYIntercept(1.0f);
    Opaque->SetInput(0, Noise, 0);
    Visual->SetEffect(Opaque);
    hr = Noise->SetSize(&Size);
    ok(hr == S_OK, "SetSize returned %#lx\n", hr);
    hr = Noise->SetBaseFrequency(&Frequency);
    ok(hr == S_OK, "SetBaseFrequency returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "noise", 32, 32, Plain);
    hr = Noise->SetSeed(1);
    ok(hr == S_OK, "SetSeed returned %#lx\n", hr);
    hr = Noise->SetNumOctaves(0);
    ok(hr == S_OK, "SetNumOctaves returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "noise with seed 1", 32, 32, Plain);

    /* The offset moves the rectangle, not the noise */
    hr = Noise->SetOffset(&Offset);
    ok(hr == S_OK, "SetOffset returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckAt(__LINE__, "moved noise", 36, 40, 0x808080, 2);
    CheckAt(__LINE__, "moved noise", 40, 40, 0x7b5a89, 3);
    Offset.x = Offset.y = 0.0f;
    Noise->SetOffset(&Offset);
    Size.x = Size.y = 24.0f;
    Noise->SetSize(&Size);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "small noise", 32, 32, Plain);
    CheckAt(__LINE__, "small noise", 56, 40, 0x808080, 2);
    CheckAt(__LINE__, "small noise", 36, 56, 0x808080, 2);

    Visual->SetOffsetX(48.0f);
    Visual->SetOffsetY(40.0f);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "noise elsewhere", 48, 40, Plain);
    Visual->SetOffsetX(32.0f);
    Visual->SetOffsetY(32.0f);

    Size.x = Size.y = 64.0f;
    Noise->SetSize(&Size);
    hr = Noise->SetStitchable(TRUE);
    ok(hr == S_OK, "SetStitchable returned %#lx\n", hr);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "stitched noise", 32, 32, Stitched);
    Noise->SetStitchable(FALSE);

    Visual->SetEffect(Noise);
    S.Commit();
    Seen.Read(S);
    CheckNoise(__LINE__, "sheer noise", 32, 32, Direct);
    Visual->SetEffect(NULL);
    Noise->Release();
    Opaque->Release();
}

static void
TestAffine(Scene &S, IDCompositionVisual2 *Visual)
{
    IDCompositionAffineTransform2DEffect *Affine = MAKE(AffineTransform2D);
    IDCompositionSurface *Quad = S.Quad(64);
    D2D_MATRIX_3X2_F Matrix = {{{0.5f, 0.0f, 0.0f, 0.5f, 20.0f, 10.0f}}}, Twice = {{{2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f}}};
    HRESULT hr;

    if (!Affine)
        return;
    Visual->SetContent(Quad);
    Visual->SetEffect(Affine);
    hr = Affine->SetTransformMatrix(&Matrix);
    ok(hr == S_OK, "SetTransformMatrix returned %#lx\n", hr);
    S.Commit();
    POINTS(S, "affine", "56,46R 78,46G 56,68B 78,68Y 48,46. 88,46. 56,38. 56,78.");
    hr = Affine->SetTransformMatrixElement(2, 0, 0.0f);
    ok(hr == S_OK, "SetTransformMatrixElement returned %#lx\n", hr);
    S.Commit();
    POINTS(S, "affine element", "36,46R 58,46G 36,68B 58,68Y 68,46.");
    hr = Affine->SetTransformMatrixElement(3, 0, 0.0f);
    ok(hr == E_INVALIDARG, "SetTransformMatrixElement(3, 0) returned %#lx\n", hr);
    Matrix = {{{1.0f, 0.0f, 0.0f, 1.0f, 24.0f, 8.0f}}};
    Affine->SetTransformMatrix(&Matrix);
    Visual->SetTransform(&Twice);
    S.Commit();
    POINTS(S, "affine in a scaled visual", "84,52R 150,52G 84,120B 150,120Y 76,52. 84,44.");
    Twice.m11 = Twice.m22 = 1.0f;
    Visual->SetTransform(&Twice);
    Visual->SetEffect(NULL);
    Quad->Release();
    Affine->Release();
}

START_TEST(effects)
{
    Scene S;
    IUnknown *Effects[EFFECTS] = {};
    HRESULT hr;

    if (S.Open())
    {
        hr = S.Desktop->QueryInterface(IID_IDCompositionDevice3, (void **)&Device3);
        ok(hr == S_OK, "IDCompositionDevice3 returned %#lx\n", hr);
    }
    if (Device3)
    {
        IDCompositionSurface *Surface = S.Solid(64, 64, 0xff4080c0), *Sheer = S.Solid(64, 64, 0x80204060);
        IDCompositionVisual2 *Visual = S.Visual(Surface, 32.0f, 32.0f), *Child = S.Visual(Sheer, 96.0f, 0.0f, Visual);
        BOOL Made = TRUE;

        Effects[0] = MAKE(GaussianBlur);
        Effects[1] = MAKE(Brightness);
        Effects[2] = MAKE(ColorMatrix);
        Effects[3] = MAKE(Shadow);
        Effects[4] = MAKE(HueRotation);
        Effects[5] = MAKE(Saturation);
        Effects[6] = MAKE(Turbulence);
        Effects[7] = MAKE(LinearTransfer);
        Effects[8] = MAKE(TableTransfer);
        Effects[9] = MAKE(Composite);
        Effects[10] = MAKE(Blend);
        Effects[11] = MAKE(ArithmeticComposite);
        Effects[12] = MAKE(AffineTransform2D);
        for (UINT Index = 0; Index < EFFECTS; ++Index)
            Made = Made && Effects[Index] != NULL;
        if (Made)
        {
            TestObjects(S, Effects, Visual, Surface);
            TestBlur(S, Visual);
            TestColors(S, Visual);
            Visual->RemoveAllVisuals();
            TestPairs(S, Visual);
            TestNoise(S, Visual);
            TestAffine(S, Visual);
        }
        for (UINT Index = 0; Index < EFFECTS; ++Index)
            if (Effects[Index])
                Effects[Index]->Release();
        Child->Release();
        Visual->Release();
        Sheer->Release();
        Surface->Release();
        Device3->Release();
    }
    S.Close();
}
