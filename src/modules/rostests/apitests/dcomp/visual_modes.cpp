/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the inherited modes of DirectComposition visuals
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"

#define INHERIT 0xffffffffu

static const UINT Modes[] = {0, 1, 2, 3, 4, INHERIT, 0xfffffffeu};

#define TEST_MODES(object, method, type, valid) \
    for (UINT Index = 0; Index < ARRAYSIZE(Modes); ++Index) \
    { \
        HRESULT Expected = Modes[Index] == INHERIT || Modes[Index] < (valid) ? S_OK : E_INVALIDARG; \
        HRESULT hr = (object)->method((enum type)Modes[Index]); \
        ok(hr == Expected, #method " %d: %#lx instead of %#lx\n", (int)Modes[Index], hr, Expected); \
    }

#define EXPECT(scene, x, y, color, tolerance, ...) \
    do \
    { \
        DWORD Seen = (scene).Pixel(x, y); \
        char Name[64]; \
        sprintf(Name, __VA_ARGS__); \
        ok(Scene::Near(Seen, color, tolerance), "%s: %d,%d is %06lx instead of %06lx\n", Name, (int)(x), (int)(y), \
           Seen, (DWORD)(color)); \
    } while (0)

static IDCompositionVisual3 *
Upgrade(IDCompositionVisual2 *Visual)
{
    IDCompositionVisual3 *Upgraded = NULL;
    HRESULT hr = Visual->QueryInterface(IID_IDCompositionVisual3, (void **)&Upgraded);

    ok(hr == S_OK, "no IDCompositionVisual3: %#lx\n", hr);
    return Upgraded;
}

static void
TestOpacity(Scene &S)
{
    IDCompositionVisual3 *Group, *Root = Upgrade(S.Root);

    Group = Upgrade(S.Visual(NULL, 0.0f, 0.0f));
    S.Visual(S.Solid(64, 64, 0xffff0000), 32.0f, 32.0f, Group);
    S.Visual(S.Solid(64, 64, 0xff00ff00), 64.0f, 64.0f, Group);
    Group->SetOpacity(0.5f);
    S.Commit();
    EXPECT(S, 80, 80, 0xbf4040, 3, "a layer by default");
    Group->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_MULTIPLY);
    S.Commit();
    EXPECT(S, 80, 80, 0xa06020, 3, "multiplied");
    Group->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_INHERIT);
    S.Commit();
    EXPECT(S, 80, 80, 0xbf4040, 3, "a layer by inheritance");
    Root->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_MULTIPLY);
    S.Commit();
    EXPECT(S, 80, 80, 0xa06020, 3, "multiplied by inheritance");
    Group->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_LAYER);
    S.Commit();
    EXPECT(S, 80, 80, 0xbf4040, 3, "a layer of its own");
    Root->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_INHERIT);
    S.Root->RemoveAllVisuals();
    Root->Release();
}

static void
TestComposite(Scene &S)
{
    static const struct
    {
        UINT Mode;
        DWORD Red, Both, Green;
    } Cases[] =
    {
        { DCOMPOSITION_COMPOSITE_MODE_SOURCE_OVER, 0xff0000, 0xff0000, 0x00ff00 },
        { DCOMPOSITION_COMPOSITE_MODE_DESTINATION_INVERT, 0x7f0000, 0xff0000, 0x007f00 },
        { DCOMPOSITION_COMPOSITE_MODE_MIN_BLEND, 0x800000, 0x000000, 0x008000 },
        { INHERIT, 0xff0000, 0xff0000, 0x00ff00 },
    };
    IDCompositionVisual2 *Group = S.Visual(NULL, 0.0f, 0.0f);

    S.Visual(S.Solid(64, 64, 0xffff0000), 32.0f, 32.0f, Group);
    S.Visual(S.Solid(64, 64, 0xff00ff00), 64.0f, 64.0f, Group);
    for (UINT Index = 0; Index < ARRAYSIZE(Cases); ++Index)
    {
        Group->SetCompositeMode((enum DCOMPOSITION_COMPOSITE_MODE)Cases[Index].Mode);
        S.Commit();
        EXPECT(S, 40, 40, Cases[Index].Red, 2, "composite %d, red", (int)Cases[Index].Mode);
        EXPECT(S, 80, 80, Cases[Index].Both, 2, "composite %d, both", (int)Cases[Index].Mode);
        EXPECT(S, 120, 120, Cases[Index].Green, 2, "composite %d, green", (int)Cases[Index].Mode);
    }
    S.Root->RemoveAllVisuals();
}

static void
TestBorder(Scene &S)
{
    static const UINT Values[] = {DCOMPOSITION_BORDER_MODE_SOFT, DCOMPOSITION_BORDER_MODE_HARD, INHERIT};
    static const D2D_MATRIX_3X2_F Shift = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.25f}}};
    IDCompositionVisual2 *Parent = S.Visual(NULL, 0.0f, 0.0f);
    IDCompositionVisual2 *Child = S.Visual(S.Solid(64, 64, 0xffff0000), 32.0f, 32.0f, Parent);

    Child->SetTransform(&Shift);
    for (UINT Outer = 0; Outer < ARRAYSIZE(Values); ++Outer)
    {
        for (UINT Inner = 0; Inner < ARRAYSIZE(Values); ++Inner)
        {
            UINT Mode = Values[Inner] == INHERIT ? Values[Outer] : Values[Inner];
            BOOL Soft = Mode == DCOMPOSITION_BORDER_MODE_SOFT;

            Parent->SetBorderMode((enum DCOMPOSITION_BORDER_MODE)Values[Outer]);
            Child->SetBorderMode((enum DCOMPOSITION_BORDER_MODE)Values[Inner]);
            S.Commit();
            EXPECT(S, 31, 64, 0x808080, 2, "border %u %u, before", Outer, Inner);
            EXPECT(S, 32, 64, Soft ? 0xc04040 : 0xff0000, 4, "border %u %u, left", Outer, Inner);
            EXPECT(S, 95, 64, 0xff0000, 2, "border %u %u, inside", Outer, Inner);
            EXPECT(S, 96, 64, Soft ? 0xc04040 : 0x808080, 4, "border %u %u, right", Outer, Inner);
            EXPECT(S, 64, 32, Soft ? 0xdf2020 : 0xff0000, 4, "border %u %u, top", Outer, Inner);
            EXPECT(S, 64, 96, Soft ? 0xa06060 : 0x808080, 4, "border %u %u, bottom", Outer, Inner);
        }
    }
    S.Root->RemoveAllVisuals();
}

static IDXGISwapChain1 *
Stripes(Scene &S)
{
    typedef HRESULT (WINAPI *PFN_FACTORY)(REFIID, void **);
    PFN_FACTORY CreateFactory = (PFN_FACTORY)GetProcAddress(LoadLibraryW(L"dxgi.dll"), "CreateDXGIFactory1");
    DXGI_SWAP_CHAIN_DESC1 Desc = {64, 64, DXGI_FORMAT_B8G8R8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT,
                                  2, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL,
                                  DXGI_ALPHA_MODE_PREMULTIPLIED, 0};
    static DWORD Pixels[64 * 64];
    IDXGIFactory2 *Factory = NULL;
    IDXGISwapChain1 *Chain = NULL;
    ID3D11Texture2D *Buffer;
    HRESULT hr;

    CreateFactory(IID_IDXGIFactory2, (void **)&Factory);
    hr = Factory->CreateSwapChainForComposition(S.Device, &Desc, NULL, &Chain);
    ok(hr == S_OK, "CreateSwapChainForComposition returned %#lx\n", hr);
    Factory->Release();
    if (FAILED(hr))
        return NULL;
    for (UINT Index = 0; Index < ARRAYSIZE(Pixels); ++Index)
        Pixels[Index] = Index & 1 ? 0xffffffff : 0xff000000;
    Chain->GetBuffer(0, IID_ID3D11Texture2D, (void **)&Buffer);
    S.Context->UpdateSubresource(Buffer, 0, NULL, Pixels, 64 * sizeof(DWORD), 0);
    Buffer->Release();
    Chain->Present(0, 0);
    return Chain;
}

static void
TestInterpolation(Scene &S)
{
    static const UINT Values[] = {DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                                  DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR, INHERIT};
    static const BYTE Sharp[] = {0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff};
    static const BYTE Smooth[] = {0x60, 0x20, 0x20, 0x60, 0x9f, 0xdf, 0xdf, 0x9f};
    static const D2D_MATRIX_3X2_F Four = {{{4.0f, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f}}};
    IDXGISwapChain1 *Chain = Stripes(S);
    IDCompositionVisual2 *Parent, *Child;

    if (Chain == NULL)
        return;
    Parent = S.Visual(NULL, 0.0f, 0.0f);
    Child = S.Visual(Chain, 32.0f, 32.0f, Parent);
    Child->SetTransform(&Four);
    for (UINT Outer = 0; Outer < ARRAYSIZE(Values); ++Outer)
    {
        for (UINT Inner = 0; Inner < ARRAYSIZE(Values); ++Inner)
        {
            UINT Mode = Values[Inner] == INHERIT ? Values[Outer] : Values[Inner];
            const BYTE *Expected = Mode == DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR ? Sharp : Smooth;

            Parent->SetBitmapInterpolationMode((enum DCOMPOSITION_BITMAP_INTERPOLATION_MODE)Values[Outer]);
            Child->SetBitmapInterpolationMode((enum DCOMPOSITION_BITMAP_INTERPOLATION_MODE)Values[Inner]);
            S.Commit();
            for (UINT X = 0; X < ARRAYSIZE(Sharp); ++X)
                EXPECT(S, 40 + X, 40, Expected[X] * 0x010101u, 4, "interpolation %u %u", Outer, Inner);
        }
    }
    S.Root->RemoveAllVisuals();
    Chain->Release();
}

static void
TestBackFace(Scene &S)
{
    IDCompositionVisual2 *Parent = S.Visual(S.Solid(64, 64, 0xffff0000), 32.0f, 32.0f);
    IDCompositionVisual2 *Child = S.Visual(S.Solid(16, 16, 0xffffff00), 0.0f, 0.0f, Parent);
    IDCompositionScaleTransform3D *Mirror = NULL, *Small = NULL;
    static const D2D_MATRIX_3X2_F Flat = {{{-1.0f, 0.0f, 0.0f, 1.0f, 64.0f, 0.0f}}};
    static const D2D_MATRIX_3X2_F Identity = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}}};
    IDCompositionEffectGroup *Group = NULL;

    S.Comp->CreateScaleTransform3D(&Mirror);
    S.Comp->CreateScaleTransform3D(&Small);
    if (Mirror == NULL || Small == NULL)
    {
        S.Root->RemoveAllVisuals();
        return;
    }
    Mirror->SetScaleX(-1.0f);
    Mirror->SetCenterX(32.0f);
    Small->SetScaleX(-1.0f);
    Small->SetCenterX(8.0f);

    Parent->SetEffect(Mirror);
    Child->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN);
    S.Commit();
    POINTS(S, "a mirrored parent does not hide the child", "64,80R 40,40R 88,40Y");
    Parent->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN);
    Child->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_INHERIT);
    S.Commit();
    POINTS(S, "a hidden parent does not hide the child", "64,80. 40,40. 88,40Y");
    Child->SetEffect(Small);
    S.Commit();
    POINTS(S, "both mirrored", "64,80. 40,40. 88,40.");
    Parent->SetEffect(NULL);
    S.Commit();
    POINTS(S, "a mirrored child", "64,80R 40,40R 88,40R");
    Child->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_VISIBLE);
    S.Commit();
    POINTS(S, "a mirrored child that may show", "64,80R 40,40Y 88,40R");
    Child->SetEffect(NULL);
    Parent->SetTransform(&Flat);
    S.Commit();
    POINTS(S, "a flat mirror", "64,80R 40,40R 88,40Y");
    Parent->SetTransform(&Identity);
    S.Desktop->CreateEffectGroup(&Group);
    Group->SetTransform3D(Mirror);
    Parent->SetEffect(Group);
    S.Commit();
    POINTS(S, "an effect group", "64,80. 40,40. 88,40Y");
    Group->Release();
    Mirror->Release();
    Small->Release();
    S.Root->RemoveAllVisuals();
}

static void
TestDepth(Scene &S)
{
    IDCompositionVisual3 *Green = Upgrade(S.Visual(NULL, 0.0f, 0.0f)), *Leaf, *Red, *Root = Upgrade(S.Root);
    IDCompositionRotateTransform3D *Turn = NULL;
    IDCompositionTranslateTransform3D *Move = NULL;

    Leaf = Upgrade(S.Visual(S.Solid(64, 64, 0xff00ff00), 64.0f, 64.0f, Green));
    S.Root->RemoveVisual(Green);
    Red = Upgrade(S.Visual(S.Solid(64, 64, 0xffff0000), 32.0f, 32.0f));
    S.Root->AddVisual(Green, FALSE, Red);

    Red->SetOffsetZ(-10.0f);
    S.Commit();
    POINTS(S, "order of the tree", "40,40R 80,80R 120,120G");
    Root->SetDepthMode(DCOMPOSITION_DEPTH_MODE_SPATIAL);
    S.Commit();
    POINTS(S, "the far one is below", "40,40R 80,80G 120,120G");
    Red->SetOffsetZ(0.0f);
    S.Commit();
    POINTS(S, "equal depth", "40,40R 80,80R 120,120G");
    Leaf->SetOffsetZ(10.0f);
    S.Commit();
    POINTS(S, "a deeper visual", "40,40R 80,80G 120,120G");
    Green->SetDepthMode(DCOMPOSITION_DEPTH_MODE_TREE);
    S.Commit();
    POINTS(S, "a flat branch", "40,40R 80,80R 120,120G");
    Green->SetDepthMode(DCOMPOSITION_DEPTH_MODE_INHERIT);
    Leaf->SetOffsetZ(0.0f);
    Green->SetOffsetZ(10.0f);
    S.Commit();
    POINTS(S, "a branch that is nearer", "40,40R 80,80G 120,120G");
    Green->SetOffsetZ(0.0f);

    S.Comp->CreateTranslateTransform3D(&Move);
    S.Comp->CreateRotateTransform3D(&Turn);
    if (Move == NULL || Turn == NULL)
        return;
    Move->SetOffsetZ(10.0f);
    Green->SetEffect(Move);
    S.Commit();
    POINTS(S, "an effect that comes nearer", "40,40R 80,80R 120,120G");
    Green->SetEffect(NULL);
    Leaf->SetOffsetX(40.0f);
    Turn->SetAxisZ(0.0f);
    Turn->SetAxisY(1.0f);
    Turn->SetAngle(45.0f);
    Turn->SetCenterX(32.0f);
    Red->SetTransform3DObject(Turn);
    S.Commit();
    POINTS(S, "crossing", "36,40. 48,40R 80,40R 92,40. 48,80R 58,80R 70,80G 80,80G 48,110G");
    Root->SetDepthMode(DCOMPOSITION_DEPTH_MODE_TREE);
    S.Commit();
    POINTS(S, "crossing without depth", "36,40. 48,40R 80,40R 92,40. 48,80R 58,80R 70,80R 80,80R 48,110G");
    Red->SetTransform3DObject(NULL);
    Red->SetEffect(Turn);
    S.Commit();
    POINTS(S, "a turning effect", "36,40. 48,40R 80,40R 92,40. 80,80R");
    Root->SetDepthMode(DCOMPOSITION_DEPTH_MODE_SPATIAL);
    S.Commit();
    POINTS(S, "a turning effect in space", "36,40R 48,40R 80,40R 92,40R 80,80R");
    Root->SetDepthMode(DCOMPOSITION_DEPTH_MODE_INHERIT);
    Move->Release();
    Turn->Release();
    S.Root->RemoveAllVisuals();
}

START_TEST(visual_modes)
{
    Scene S;

    if (S.Open())
    {
        IDCompositionVisual3 *Visual = Upgrade(S.Visual(NULL, 0.0f, 0.0f));

        if (Visual != NULL)
        {
            TEST_MODES(Visual, SetOpacityMode, DCOMPOSITION_OPACITY_MODE, 2);
            TEST_MODES(Visual, SetBitmapInterpolationMode, DCOMPOSITION_BITMAP_INTERPOLATION_MODE, 2);
            TEST_MODES(Visual, SetBorderMode, DCOMPOSITION_BORDER_MODE, 2);
            TEST_MODES(Visual, SetCompositeMode, DCOMPOSITION_COMPOSITE_MODE, 3);
            TEST_MODES(Visual, SetBackFaceVisibility, DCOMPOSITION_BACKFACE_VISIBILITY, 2);
            TEST_MODES(Visual, SetDepthMode, DCOMPOSITION_DEPTH_MODE, 2);
            Visual->Release();
            S.Root->RemoveAllVisuals();
            TestOpacity(S);
            TestComposite(S);
            TestBorder(S);
            TestInterpolation(S);
            TestBackFace(S);
            TestDepth(S);
        }
    }
    S.Close();
}
