/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The frame counters of DwmGetCompositionTimingInfo and the checks of the gesture and transition calls
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

typedef HRESULT (WINAPI *PFN_RENDER_GESTURE)(INT, UINT, const DWORD *, const POINT *);
typedef HRESULT (WINAPI *PFN_TRANSITION_OWNED_WINDOW)(HWND, INT);

/* Each query stands for one frame of the process */
static void
TestFrameCounters(void)
{
    DWM_TIMING_INFO Info[4];
    ULONG i;

    for (i = 0; i < _countof(Info); ++i)
    {
        ZeroMemory(&Info[i], sizeof(Info[i]));
        Info[i].cbSize = sizeof(Info[i]);
        ok_long(DwmGetCompositionTimingInfo(NULL, &Info[i]), S_OK);
        ok(Info[i].cFrame != 0, "%lu: no frame\n", i);
        ok(Info[i].qpcCompose == Info[i].qpcVBlank, "%lu: composed at %I64u, blank at %I64u\n", i, Info[i].qpcCompose,
           Info[i].qpcVBlank);
        ok(Info[i].cDXRefresh == (UINT)Info[i].cRefresh, "%lu: refresh %u of %I64u\n", i, Info[i].cDXRefresh,
           Info[i].cRefresh);
        ok(Info[i].cRefreshFrame + 1 == Info[i].cRefresh, "%lu: frame at refresh %I64u of %I64u\n", i,
           Info[i].cRefreshFrame, Info[i].cRefresh);
        ok(Info[i].cDXPresent == (UINT)Info[i].cFrame, "%lu: present %u, frame %I64u\n", i, Info[i].cDXPresent,
           Info[i].cFrame);
        ok(Info[i].cFrameSubmitted == Info[i].cFrame, "%lu: submitted %I64u, frame %I64u\n", i,
           Info[i].cFrameSubmitted, Info[i].cFrame);
        ok(Info[i].cDXPresentSubmitted == (UINT)Info[i].cFrame, "%lu: present submitted %u, frame %I64u\n", i,
           Info[i].cDXPresentSubmitted, Info[i].cFrame);
        ok(Info[i].cFrameConfirmed + 1 == Info[i].cFrame, "%lu: confirmed %I64u, frame %I64u\n", i,
           Info[i].cFrameConfirmed, Info[i].cFrame);
        ok(Info[i].cDXPresentConfirmed + 1 == Info[i].cFrame, "%lu: present confirmed %u, frame %I64u\n", i,
           Info[i].cDXPresentConfirmed, Info[i].cFrame);
        ok(Info[i].cFramesOutstanding == 1, "%lu: %u outstanding\n", i, Info[i].cFramesOutstanding);
        ok(Info[i].cFramesLate == 0, "%lu: %I64u late\n", i, Info[i].cFramesLate);
        if (i == 0)
            continue;
        ok(Info[i].cFrame == Info[i - 1].cFrame + 1, "%lu: frame %I64u after %I64u\n", i, Info[i].cFrame,
           Info[i - 1].cFrame);
        ok(Info[i].cRefreshConfirmed == Info[i - 1].cRefreshFrame, "%lu: confirmed refresh %I64u, expected %I64u\n", i,
           Info[i].cRefreshConfirmed, Info[i - 1].cRefreshFrame);
    }
}

static void
TestGestures(PFN_RENDER_GESTURE RenderGesture)
{
    static const UINT Contacts[] = {1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 2, 0};
    const DWORD Ids[3] = {1, 2, 3};
    const POINT Points[3] = {{1, 1}, {2, 2}, {3, 3}};
    HRESULT Hr;
    INT Gesture;
    UINT Count;

    for (Gesture = 0; Gesture < (INT)_countof(Contacts); ++Gesture)
    {
        for (Count = 0; Count <= 3; ++Count)
        {
            Hr = RenderGesture(Gesture, Count, Ids, Points);
            ok(Hr == (Count != 0 && Count == Contacts[Gesture] ? S_OK : E_INVALIDARG), "Gesture %d of %u: %#lx\n",
               Gesture, Count, Hr);
        }
    }
    ok_long(RenderGesture(0, 1, NULL, Points), E_INVALIDARG);
    ok_long(RenderGesture(0, 1, Ids, NULL), E_INVALIDARG);
}

/* Only a window that another one owns has a transition */
static void
TestTransition(PFN_TRANSITION_OWNED_WINDOW TransitionOwnedWindow)
{
    HWND Owner, Owned, Child;
    INT Target;

    Owner = CreateWindowW(L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 10, 10, 200, 100, NULL, NULL, NULL, NULL);
    Owned = CreateWindowW(L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 200, 100, Owner, NULL, NULL, NULL);
    Child = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 50, 50, Owner, NULL, NULL, NULL);
    ok(Owner != NULL && Owned != NULL && Child != NULL, "No windows\n");
    for (Target = -1; Target <= 3; ++Target)
    {
        ok_long(TransitionOwnedWindow(Owned, Target), S_OK);
        ok_long(TransitionOwnedWindow(Owner, Target), E_INVALIDARG);
        ok_long(TransitionOwnedWindow(Child, Target), E_INVALIDARG);
        ok_long(TransitionOwnedWindow(GetDesktopWindow(), Target), E_INVALIDARG);
        ok_long(TransitionOwnedWindow(NULL, Target), E_INVALIDARG);
    }
    DestroyWindow(Owned);
    ok_long(TransitionOwnedWindow(Owned, 0), E_INVALIDARG);
    DestroyWindow(Owner);
}

START_TEST(client_calls)
{
    HMODULE Module = LoadLibraryW(L"dwmapi.dll");
    PFN_RENDER_GESTURE RenderGesture = (PFN_RENDER_GESTURE)GetProcAddress(Module, "DwmRenderGesture");
    PFN_TRANSITION_OWNED_WINDOW TransitionOwnedWindow =
        (PFN_TRANSITION_OWNED_WINDOW)GetProcAddress(Module, "DwmTransitionOwnedWindow");

    ok(RenderGesture != NULL && TransitionOwnedWindow != NULL, "Missing exports\n");
    TestFrameCounters();
    if (RenderGesture != NULL)
        TestGestures(RenderGesture);
    if (TransitionOwnedWindow != NULL)
        TestTransition(TransitionOwnedWindow);
}
