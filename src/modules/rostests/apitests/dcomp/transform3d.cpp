/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the 3D transforms, transform groups and transform parents of DirectComposition
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"

static float
NotANumber(void)
{
    DWORD Bits = 0x7fc00000;
    float Value;

    memcpy(&Value, &Bits, sizeof(Value));
    return Value;
}

static void
TestInterfaces(IUnknown *Object, const char *Name, const IID *Own)
{
    static const struct
    {
        const IID *Iid;
        BOOL Always;
    } Ids[] =
    {
        { &IID_IDCompositionEffect, TRUE },
        { &IID_IDCompositionTransform3D, TRUE },
        { &IID_IDCompositionTransform, FALSE },
        { &IID_IDCompositionTranslateTransform3D, FALSE },
        { &IID_IDCompositionScaleTransform3D, FALSE },
        { &IID_IDCompositionRotateTransform3D, FALSE },
        { &IID_IDCompositionMatrixTransform3D, FALSE },
    };

    for (UINT Index = 0; Index < ARRAYSIZE(Ids); ++Index)
    {
        IUnknown *Found = NULL;
        HRESULT Expected = Ids[Index].Always || Ids[Index].Iid == Own ? S_OK : E_NOINTERFACE;
        HRESULT hr = Object->QueryInterface(*Ids[Index].Iid, (void **)&Found);

        ok(hr == Expected, "%s, interface %u: %#lx instead of %#lx\n", Name, Index, hr, Expected);
        if (Found)
            Found->Release();
    }
}

static void
TestSingle(Scene &S, IDCompositionVisual2 *Visual)
{
    IDCompositionTranslateTransform3D *Move;
    IDCompositionScaleTransform3D *Scale;
    IDCompositionRotateTransform3D *Turn;
    IDCompositionAnimation *Animation;
    HRESULT hr;

    hr = S.Comp->CreateTranslateTransform3D(&Move);
    ok(hr == S_OK, "CreateTranslateTransform3D returned %#lx\n", hr);
    if (FAILED(hr))
        return;
    hr = S.Comp->CreateScaleTransform3D(&Scale);
    ok(hr == S_OK, "CreateScaleTransform3D returned %#lx\n", hr);
    if (FAILED(hr))
        return;
    hr = S.Comp->CreateRotateTransform3D(&Turn);
    ok(hr == S_OK, "CreateRotateTransform3D returned %#lx\n", hr);
    if (FAILED(hr))
        return;
    TestInterfaces(Move, "translate", &IID_IDCompositionTranslateTransform3D);
    TestInterfaces(Scale, "scale", &IID_IDCompositionScaleTransform3D);
    TestInterfaces(Turn, "rotate", &IID_IDCompositionRotateTransform3D);
    ok(Move->SetOffsetX(NotANumber()) == E_INVALIDARG, "an offset that is no number\n");
    ok(Turn->SetAxisX(NotANumber()) == E_INVALIDARG, "an axis that is no number\n");
    ok(Move->SetOffsetX(1e30f) == S_OK, "a far offset\n");
    ok(Move->SetOffsetXAnimation(NULL) == E_INVALIDARG, "no animation\n");

    Move->SetOffsetX(32.0f);
    Move->SetOffsetY(-32.0f);
    Move->SetOffsetZ(500.0f);
    ok(Visual->SetEffect(Move) == S_OK, "a transform as the effect\n");
    S.Commit();
    POINTS(S, "translate", "136,72R 248,72G 136,184B 248,184Y 120,120. 200,200.");

    Scale->SetScaleX(0.5f);
    Scale->SetScaleY(2.0f);
    Scale->SetScaleZ(3.0f);
    Scale->SetCenterX(64.0f);
    Scale->SetCenterZ(10.0f);
    Visual->SetEffect(Scale);
    S.Commit();
    POINTS(S, "scale", "136,104R 184,104G 136,216R 136,232B 184,312Y 120,120. 200,120.");
    Scale->SetScaleX(-1.0f);
    Scale->SetScaleY(1.0f);
    S.Commit();
    POINTS(S, "mirror", "104,104G 216,104R 104,216Y 216,216B 88,120.");

    ok(Visual->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN) == S_OK, "hidden back face\n");
    S.Commit();
    POINTS(S, "mirror, hidden", "104,104. 216,104. 104,216. 216,216.");
    Scale->SetScaleY(-1.0f);
    Scale->SetCenterY(64.0f);
    S.Commit();
    POINTS(S, "mirror twice, hidden", "104,104Y 216,104B 104,216G 216,216R");
    Visual->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_INHERIT);

    Turn->SetAngle(90.0f);
    Visual->SetEffect(Turn);
    S.Commit();
    POINTS(S, "rotate", "8,104B 88,104R 8,216Y 88,216G 104,104.");
    Turn->SetCenterX(64.0f);
    Turn->SetCenterY(64.0f);
    S.Commit();
    POINTS(S, "rotate around the middle", "104,104B 216,104R 104,216Y 216,216G");
    Turn->SetAxisZ(0.0f);
    Turn->SetAngle(45.0f);
    S.Commit();
    POINTS(S, "no axis", "104,104. 160,160. 216,216.");
    Turn->SetAxisY(1.0f);
    Turn->SetAngle(60.0f);
    S.Commit();
    POINTS(S, "around y by 60", "120,104. 136,104R 184,104G 136,216B 184,216Y 200,104.");
    Turn->SetAngle(180.0f);
    S.Commit();
    POINTS(S, "around y by 180", "104,104G 216,104R 104,216Y 216,216B");
    Visual->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN);
    S.Commit();
    POINTS(S, "around y by 180, hidden", "104,104. 216,104. 104,216. 216,216.");
    Visual->SetBackFaceVisibility(DCOMPOSITION_BACKFACE_VISIBILITY_VISIBLE);
    Turn->SetAxisX(3.0f);
    Turn->SetAxisY(3.0f);
    S.Commit();
    POINTS(S, "a diagonal axis that is not normal", "104,104R 216,104B 104,216G 216,216Y");
    Turn->SetAxisX(1.0f);
    Turn->SetAxisY(2.0f);
    Turn->SetAxisZ(3.0f);
    Turn->SetAngle(70.0f);
    S.Commit();
    POINTS(S, "a free axis", "172,92R 100,148B 212,180G 148,228Y 100,100. 220,100. 100,220. 220,220.");

    S.Comp->CreateAnimation(&Animation);
    Animation->AddCubic(0.0, 0.0f, 640.0f, 0.0f, 0.0f);
    Animation->End(0.1, 64.0f);
    ok(Move->SetOffsetXAnimation(Animation) == S_OK, "an animated offset\n");
    Move->SetOffsetY(0.0f);
    Visual->SetEffect(Move);
    S.Commit();
    for (int Frame = 0; Frame < 20; ++Frame)
        S.Flush();
    POINTS(S, "an animated offset", "168,104R 280,104G 168,216B 280,216Y 152,104.");
    Animation->Reset();
    Animation->AddCubic(0.0, 0.0f, 900.0f, 0.0f, 0.0f);
    Animation->End(0.1, 90.0f);
    Turn->SetAxisX(0.0f);
    Turn->SetAxisY(0.0f);
    ok(Turn->SetAngleAnimation(Animation) == S_OK, "an animated angle\n");
    Visual->SetEffect(Turn);
    S.Commit();
    for (int Frame = 0; Frame < 20; ++Frame)
        S.Flush();
    POINTS(S, "an animated angle", "104,104B 216,104R 104,216Y 216,216G");

    Animation->Release();
    Visual->SetEffect(NULL);
    Move->Release();
    Scale->Release();
    Turn->Release();
}

static void
TestGroups(Scene &S, IDCompositionVisual2 *Visual)
{
    IDCompositionTranslateTransform3D *Move, *Foreign;
    IDCompositionScaleTransform3D *Scale;
    IDCompositionTranslateTransform *Move2D;
    IDCompositionTransform3D *Members[20], *Group, *Nested, *Outer;
    IDCompositionTransform *Flat[20], *FlatGroup;
    IDCompositionDevice *Other;
    IUnknown *Found;
    HRESULT hr;

    if (FAILED(S.Comp->CreateTranslateTransform3D(&Move)) || FAILED(S.Comp->CreateScaleTransform3D(&Scale)))
        return;
    Move->SetOffsetX(64.0f);
    Scale->SetScaleX(0.5f);
    Scale->SetScaleY(0.5f);
    Members[0] = Move;
    Members[1] = Scale;
    hr = S.Comp->CreateTransform3DGroup(Members, 2, &Group);
    ok(hr == S_OK, "CreateTransform3DGroup returned %#lx\n", hr);
    if (FAILED(hr))
        return;
    TestInterfaces(Group, "group", NULL);
    Visual->SetEffect(Group);
    S.Commit();
    POINTS(S, "move, then scale", "136,104R 184,104G 136,152B 184,152Y 120,104. 200,104.");
    Move->SetOffsetX(128.0f);
    S.Commit();
    POINTS(S, "a member that changes", "168,104R 216,104G 168,152B 216,152Y 152,104. 232,104.");
    Move->SetOffsetX(64.0f);
    Members[0] = Scale;
    Members[1] = Move;
    S.Comp->CreateTransform3DGroup(Members, 2, &Nested);
    Visual->SetEffect(Nested);
    S.Commit();
    POINTS(S, "scale, then move", "168,104R 216,104G 168,152B 216,152Y 152,104. 232,104.");

    hr = S.Comp->CreateTransform3DGroup(Members, 0, &Outer);
    ok(hr == S_OK, "an empty group: %#lx\n", hr);
    Visual->SetEffect(Outer);
    S.Commit();
    POINTS(S, "an empty group", "104,104R 216,104G 104,216B 216,216Y");
    Outer->Release();
    Outer = (IDCompositionTransform3D *)1;
    hr = S.Comp->CreateTransform3DGroup(NULL, 0, &Outer);
    ok(hr == E_INVALIDARG && Outer == NULL, "no array: %#lx, %p\n", hr, Outer);
    Members[1] = NULL;
    Outer = (IDCompositionTransform3D *)1;
    hr = S.Comp->CreateTransform3DGroup(Members, 2, &Outer);
    ok(hr == E_INVALIDARG && Outer == NULL, "a member that is missing: %#lx, %p\n", hr, Outer);

    Move->SetOffsetX(4.0f);
    for (UINT Index = 0; Index < ARRAYSIZE(Members); ++Index)
        Members[Index] = Move;
    hr = S.Comp->CreateTransform3DGroup(Members, ARRAYSIZE(Members), &Outer);
    ok(hr == S_OK, "20 members: %#lx\n", hr);
    if (SUCCEEDED(hr))
    {
        Visual->SetEffect(Outer);
        S.Commit();
        POINTS(S, "20 members", "184,104R 296,104G 184,216B 296,216Y 168,104.");
        Members[0] = Nested;
        Members[1] = Outer;
        hr = S.Comp->CreateTransform3DGroup(Members, 2, &Group);
        ok(hr == S_OK, "groups in a group: %#lx\n", hr);
        Outer->Release();
        Nested->Release();
        Visual->SetEffect(Group);
        S.Commit();
        POINTS(S, "groups in a group", "188,104R 232,104G 188,152B 232,152Y 168,104. 248,104.");
    }

    S.Comp->CreateTranslateTransform(&Move2D);
    Move2D->SetOffsetX(-36.0f);
    Members[0] = Move2D;
    Members[1] = Move;
    hr = S.Comp->CreateTransform3DGroup(Members, 2, &Outer);
    ok(hr == S_OK, "a flat member: %#lx\n", hr);
    Visual->SetEffect(Outer);
    S.Commit();
    POINTS(S, "a flat member", "72,104R 184,104G 72,216B 184,216Y 56,104. 200,104.");
    Visual->SetEffect(NULL);

    Flat[0] = Flat[1] = Move2D;
    Move2D->SetOffsetX(-32.0f);
    hr = S.Comp->CreateTransformGroup(Flat, 2, &FlatGroup);
    ok(hr == S_OK, "CreateTransformGroup returned %#lx\n", hr);
    ok(FlatGroup->QueryInterface(IID_IDCompositionMatrixTransform, (void **)&Found) == E_NOINTERFACE, "a group is no matrix\n");
    Visual->SetTransformObject(FlatGroup);
    S.Commit();
    POINTS(S, "a flat group", "40,104R 152,104G 40,216B 152,216Y 24,104. 168,104.");
    Move2D->SetOffsetX(16.0f);
    S.Commit();
    POINTS(S, "a member of a flat group that changes", "136,104R 248,104G 136,216B 248,216Y 120,104.");
    Move2D->SetOffsetX(3.2f);
    for (UINT Index = 0; Index < ARRAYSIZE(Flat); ++Index)
        Flat[Index] = Move2D;
    hr = S.Comp->CreateTransformGroup(Flat, ARRAYSIZE(Flat), &FlatGroup);
    ok(hr == S_OK, "20 flat members: %#lx\n", hr);
    if (SUCCEEDED(hr))
    {
        Visual->SetTransformObject(FlatGroup);
        S.Commit();
        POINTS(S, "20 flat members", "168,104R 280,104G 168,216B 280,216Y 152,104.");
    }
    hr = S.Comp->CreateTransformGroup(Flat, 0, &FlatGroup);
    ok(hr == S_OK, "an empty flat group: %#lx\n", hr);
    Visual->SetTransformObject(NULL);

    S.CreateDevice3(S.DxgiDevice, IID_IDCompositionDevice, (void **)&Other);
    Other->CreateTranslateTransform3D(&Foreign);
    Members[0] = Foreign;
    ok(Visual->SetEffect(Foreign) == E_INVALIDARG, "the transform of another device\n");
    ok(S.Comp->CreateTransform3DGroup(Members, 2, &Outer) == E_INVALIDARG, "a member of another device\n");
    Foreign->Release();
    Other->Release();
}

START_TEST(transform3d)
{
    Scene S;

    if (S.Open())
    {
        IDCompositionVisual2 *Visual = S.Visual(S.Quad(128), 96.0f, 96.0f);

        S.Commit();
        POINTS(S, "at rest", "104,104R 216,104G 104,216B 216,216Y 88,104. 232,104.");
        TestSingle(S, Visual);
        TestGroups(S, Visual);
    }
    S.Close();
}

START_TEST(transform_parent)
{
    IDCompositionVisual2 *Red, *Green, *Yellow;
    Scene S;

    if (S.Open())
    {
        Red = S.Visual(S.Solid(64, 64, 0xffff0000), 160.0f, 0.0f);
        Green = S.Visual(S.Solid(32, 32, 0xff00ff00), 16.0f, 16.0f);
        Yellow = S.Visual(S.Solid(16, 16, 0xffffff00), 0.0f, 64.0f, Green);
        S.Commit();
        POINTS(S, "no parent", "168,8R 216,56R 24,24G 24,88Y");
        ok(Green->SetTransformParent(Red) == S_OK, "a sibling\n");
        S.Commit();
        POINTS(S, "a sibling", "168,8R 184,24R 24,24G 24,88Y");
        ok(Green->SetTransformParent(Green) == S_OK, "itself\n");
        ok(Green->SetTransformParent(Yellow) == S_OK, "a child\n");
        S.Commit();
        POINTS(S, "a child", "24,24G 24,88Y");
        ok(Green->SetTransformParent(NULL) == S_OK, "none\n");

        S.Root->RemoveVisual(Green);
        Red->AddVisual(Green, TRUE, NULL);
        ok(Green->SetTransformParent(S.Root) == S_OK, "the root\n");
        S.Commit();
        POINTS(S, "the root", "168,8R 184,24R 24,24G 24,88Y");
        ok(Green->SetTransformParent(NULL) == S_OK, "none again\n");
        S.Commit();
        POINTS(S, "none again", "168,8R 184,24G 184,88Y 24,24. 24,88.");
        ok(Green->SetTransformParent(S.Root) == S_OK, "the root again\n");
        S.Commit();
        POINTS(S, "the root again", "168,8R 184,24R 24,24G 24,88Y");
    }
    S.Close();
}

static void
Wait(Scene &S)
{
    for (int Frame = 0; Frame < 20; ++Frame)
        S.Flush();
}

START_TEST(animated_neighbours)
{
    static const D2D_MATRIX_3X2_F Unit = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}}};
    IDCompositionAnimation *Animation = NULL;
    IDCompositionTranslateTransform *Move = NULL;
    IDCompositionMatrixTransform *Matrix = NULL;
    IDCompositionRectangleClip *Clip = NULL;
    IDCompositionVisual2 *Visual;
    Scene S;

    if (S.Open())
    {
        Visual = S.Visual(S.Quad(128), 0.0f, 0.0f);
        S.Desktop->CreateAnimation(&Animation);
        Animation->AddCubic(0.0, 0.0f, 640.0f, 0.0f, 0.0f);
        Animation->End(0.1, 64.0f);

        Visual->SetOffsetXAnimation(Animation);
        S.Commit();
        Wait(S);
        POINTS(S, "offset x", "56,8. 72,8R 184,8G 200,8.");
        Visual->SetOffsetY(64.0f);
        S.Commit();
        POINTS(S, "offset y after x", "56,72. 72,72R 184,72G 72,184B 72,56.");
        Visual->SetOffsetX(0.0f);
        S.Commit();
        POINTS(S, "offset x again", "8,72R 120,72G 136,72.");
        Visual->SetOffsetXAnimation(Animation);
        Visual->SetOffsetY(32.0f);
        S.Commit();
        Wait(S);
        POINTS(S, "both at once", "56,40. 72,40R 184,40G 72,152B 72,24.");
        Visual->SetOffsetX(0.0f);
        Visual->SetOffsetY(0.0f);

        S.Desktop->CreateTranslateTransform(&Move);
        Move->SetOffsetXAnimation(Animation);
        Visual->SetTransformObject(Move);
        S.Commit();
        Wait(S);
        Move->SetOffsetY(64.0f);
        S.Commit();
        POINTS(S, "a transform", "56,72. 72,72R 184,72G 72,184B 72,56.");

        S.Desktop->CreateMatrixTransform(&Matrix);
        Matrix->SetMatrix(&Unit);
        Matrix->SetMatrixElementAnimation(2, 0, Animation);
        Visual->SetTransformObject(Matrix);
        S.Commit();
        Wait(S);
        POINTS(S, "a matrix element", "56,8. 72,8R 184,8G 200,8.");
        Matrix->SetMatrixElement(2, 1, 64.0f);
        S.Commit();
        POINTS(S, "another matrix element", "56,72. 72,72R 184,72G 72,184B 72,56.");
        Visual->SetTransform(&Unit);

        S.Desktop->CreateRectangleClip(&Clip);
        Clip->SetLeftAnimation(Animation);
        Clip->SetTop(0.0f);
        Clip->SetRight(128.0f);
        Clip->SetBottom(128.0f);
        Visual->SetClipObject(Clip);
        S.Commit();
        Wait(S);
        POINTS(S, "a clip", "8,8. 56,8. 72,8G 120,120Y");
        Clip->SetTop(64.0f);
        S.Commit();
        POINTS(S, "another side of the clip", "8,72. 56,72. 72,8. 72,72Y 120,120Y");
        Clip->Release();
        Matrix->Release();
        Move->Release();
        Animation->Release();
    }
    S.Close();
}
