/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The frames, statistics and waits of the compositor clock
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "dcomp_util.h"

typedef struct { UINT64 Start, Target, Period; } FRAME_STATS;
typedef struct { UINT Presents, Refreshes, VirtualRefreshes; UINT64 Time; } SHOWN_STATS;
typedef struct { LUID Display, Render; UINT Source, Target, Unique; } TARGET_ID;
typedef struct { UINT Outstanding; UINT64 PresentTime, VBlankDuration; SHOWN_STATS Presented, Completed; } TARGET_STATS;

typedef HRESULT (WINAPI *GET_FRAME_ID)(int, UINT64 *);
typedef HRESULT (WINAPI *GET_STATISTICS)(UINT64, FRAME_STATS *, UINT, TARGET_ID *, UINT *);
typedef HRESULT (WINAPI *GET_TARGET_STATISTICS)(UINT64, const TARGET_ID *, TARGET_STATS *);
typedef DWORD (WINAPI *WAIT_FOR_CLOCK)(UINT, const HANDLE *, DWORD);
typedef HRESULT (WINAPI *BOOST_CLOCK)(BOOL);
typedef HRESULT (WINAPI *ATTACH_MOUSE)(IDCompositionVisual *, HWND, BOOL);

#define NOT_FOUND ((HRESULT)0xd0000225)
#define FAULTED   ((HRESULT)0xd0000005)

static GET_FRAME_ID GetFrameId;
static GET_STATISTICS GetStatistics;
static GET_TARGET_STATISTICS GetTargetStatistics;
static WAIT_FOR_CLOCK WaitForClock;
static BOOST_CLOCK BoostClock;
static ATTACH_MOUSE AttachMouse[2];
static UINT ApcCount;

static LONGLONG
Now(void)
{
    LARGE_INTEGER Counter;

    QueryPerformanceCounter(&Counter);
    return Counter.QuadPart;
}

static void CALLBACK
CountApc(ULONG_PTR)
{
    ++ApcCount;
}

static BOOL
FindFunctions(void)
{
    HMODULE Module = LoadLibraryW(L"dcomp.dll");

    GetFrameId = (GET_FRAME_ID)GetProcAddress(Module, "DCompositionGetFrameId");
    GetStatistics = (GET_STATISTICS)GetProcAddress(Module, "DCompositionGetStatistics");
    GetTargetStatistics = (GET_TARGET_STATISTICS)GetProcAddress(Module, "DCompositionGetTargetStatistics");
    WaitForClock = (WAIT_FOR_CLOCK)GetProcAddress(Module, "DCompositionWaitForCompositorClock");
    BoostClock = (BOOST_CLOCK)GetProcAddress(Module, "DCompositionBoostCompositorClock");
    AttachMouse[0] = (ATTACH_MOUSE)GetProcAddress(Module, "DCompositionAttachMouseWheelToHwnd");
    AttachMouse[1] = (ATTACH_MOUSE)GetProcAddress(Module, "DCompositionAttachMouseDragToHwnd");
    ok(GetFrameId != NULL, "No DCompositionGetFrameId\n");
    ok(GetStatistics != NULL, "No DCompositionGetStatistics\n");
    ok(GetTargetStatistics != NULL, "No DCompositionGetTargetStatistics\n");
    ok(WaitForClock != NULL, "No DCompositionWaitForCompositorClock\n");
    ok(BoostClock != NULL, "No DCompositionBoostCompositorClock\n");
    ok(AttachMouse[0] != NULL, "No DCompositionAttachMouseWheelToHwnd\n");
    ok(AttachMouse[1] != NULL, "No DCompositionAttachMouseDragToHwnd\n");
    return GetFrameId && GetStatistics && GetTargetStatistics && WaitForClock && BoostClock && AttachMouse[0] && AttachMouse[1];
}

static void
TestWaits(void)
{
    HANDLE Events[33], Bad = (HANDLE)0x12344;
    UINT i;

    for (i = 0; i < _countof(Events); ++i)
        Events[i] = CreateEventW(NULL, TRUE, FALSE, NULL);
    ok_hex(WaitForClock(0, NULL, INFINITE), 0);
    ok_hex(WaitForClock(1, Events, INFINITE), 1);
    ok_hex(WaitForClock(32, Events, INFINITE), 32);
    SetEvent(Events[1]);
    ok_hex(WaitForClock(3, Events, INFINITE), 1);
    SetEvent(Events[0]);
    ok_hex(WaitForClock(3, Events, INFINITE), 0);
    ok_hex(WaitForClock(3, Events, 0), 0);
    ok_hex(WaitForClock(0, NULL, 0), WAIT_TIMEOUT);
    SetLastError(0xdead);
    ok_hex(WaitForClock(33, Events, 100), 0xc000000d);
    ok_hex(WaitForClock(1, NULL, 100), 0xc000000d);
    ok_hex(WaitForClock(1, &Bad, 100), 0xc0000008);
    ok_dec(GetLastError(), 0xdead);
    QueueUserAPC(CountApc, GetCurrentThread(), 0);
    ok_hex(WaitForClock(0, NULL, INFINITE), WAIT_IO_COMPLETION);
    ok_dec(ApcCount, 1);
    for (i = 0; i < _countof(Events); ++i)
        CloseHandle(Events[i]);

    ok_hex(BoostClock(FALSE), E_FAIL);
    ok_hex(BoostClock(TRUE), S_OK);
    ok_hex(BoostClock(5), S_OK);
    ok_hex(WaitForClock(0, NULL, INFINITE), 0);
    ok_hex(BoostClock(FALSE), S_OK);
    ok_hex(BoostClock(FALSE), S_OK);
    ok_hex(BoostClock(FALSE), E_FAIL);
}

static void
TestArguments(void)
{
    UINT64 Id = 77;
    FRAME_STATS Stats;
    TARGET_STATS TargetStats;
    TARGET_ID Targets[16], Other;
    UINT Count = 99;

    ok_hex(GetFrameId(-1, &Id), E_INVALIDARG);
    ok_hex(GetFrameId(3, &Id), E_INVALIDARG);
    ok(Id == 77, "A refused call wrote %I64u\n", Id);
    ok_hex(GetFrameId(0, NULL), E_INVALIDARG);

    ok_hex(GetFrameId(2, &Id), S_OK);
    ok(Id != 0, "No frame was completed\n");
    ok_hex(GetStatistics(Id, NULL, 0, NULL, &Count), E_INVALIDARG);
    ok_hex(GetStatistics(Id, &Stats, 0, NULL, NULL), S_OK);
    Count = 99;
    ok_hex(GetStatistics(Id, &Stats, 0, NULL, &Count), S_OK);
    ok(Count >= 1 && Count <= 16, "%u targets\n", Count);
    memset(Targets, 0xcc, sizeof(Targets));
    ok_hex(GetStatistics(Id, &Stats, 16, Targets, &Count), S_OK);
    if (Count < 1 || Count > 16)
        return;
    ok_dec(Targets[0].Unique, 1);
    ok(Targets[0].Display.LowPart != 0 && Targets[0].Display.LowPart != 0xcccccccc, "The display adapter is %#lx\n",
       Targets[0].Display.LowPart);
    ok(Targets[0].Render.LowPart != 0 && Targets[0].Render.LowPart != 0xcccccccc, "The render adapter is %#lx\n",
       Targets[0].Render.LowPart);

    ok_hex(GetStatistics(0, &Stats, 0, NULL, &Count), NOT_FOUND);
    ok_hex(GetStatistics(Id + 100000, &Stats, 0, NULL, &Count), NOT_FOUND);
    ok_hex(GetTargetStatistics(Id, NULL, &TargetStats), E_INVALIDARG);
    ok_hex(GetTargetStatistics(Id, &Targets[0], NULL), FAULTED);
    ok_hex(GetTargetStatistics(Id + 100000, &Targets[0], &TargetStats), NOT_FOUND);
    Other = Targets[0];
    Other.Unique += 77;
    ok_hex(GetTargetStatistics(Id, &Other, &TargetStats), NOT_FOUND);
    ok_hex(GetTargetStatistics(Id, &Targets[0], &TargetStats), S_OK);
}

/* Commits a change and waits until the compositor drew a frame after it */
static UINT64
DrawFrame(Scene &S, IDCompositionVisual2 *Visual, UINT Step)
{
    UINT64 Before = 0, After = 0;

    GetFrameId(0, &Before);
    Visual->SetOffsetX(32.0f + Step % 8);
    ok_hex(S.Desktop->Commit(), S_OK);
    do
    {
        WaitForClock(0, NULL, INFINITE);
        GetFrameId(2, &After);
    } while (After <= Before);
    return After;
}

static void
TestFrames(Scene &S)
{
    IDCompositionSurface *Surface = S.Solid(64, 64, 0xff4080c0);
    IDCompositionVisual2 *Visual = S.Visual(Surface, 32.0f, 32.0f);
    UINT64 First, Last, Created, Confirmed, Completed;
    FRAME_STATS One, Two;
    TARGET_STATS TargetOne, TargetTwo;
    TARGET_ID Target;
    LARGE_INTEGER Frequency;
    LONGLONG Begin, End;
    UINT Count = 0, i;

    QueryPerformanceFrequency(&Frequency);
    S.Commit();
    Begin = Now();
    First = DrawFrame(S, Visual, 1);
    Last = DrawFrame(S, Visual, 2);
    End = Now();
    ok(Last > First, "The frame went from %I64u to %I64u\n", First, Last);

    ok_hex(GetStatistics(First, &One, 1, &Target, &Count), S_OK);
    ok_hex(GetStatistics(Last, &Two, 1, &Target, &Count), S_OK);
    ok((LONGLONG)One.Start >= Begin - Frequency.QuadPart && Two.Start > One.Start && (LONGLONG)Two.Start <= End,
       "The frames began at %I64u and %I64u, the test ran from %I64d to %I64d\n", One.Start, Two.Start, Begin, End);
    ok(One.Period >= (UINT64)Frequency.QuadPart / 1000 && One.Period <= (UINT64)Frequency.QuadPart / 20,
       "A period of %I64u at a frequency of %I64d\n", One.Period, Frequency.QuadPart);
    ok(One.Period == Two.Period, "The period went from %I64u to %I64u\n", One.Period, Two.Period);
    ok(Two.Target > One.Target, "The targets were %I64u and %I64u\n", One.Target, Two.Target);

    ok_hex(GetTargetStatistics(First, &Target, &TargetOne), S_OK);
    ok_hex(GetTargetStatistics(Last, &Target, &TargetTwo), S_OK);
    ok(TargetTwo.VBlankDuration >= (UINT64)Frequency.QuadPart / 1000 && TargetTwo.VBlankDuration <= (UINT64)Frequency.QuadPart / 20,
       "The blanks are %I64u apart\n", TargetTwo.VBlankDuration);
    ok(TargetTwo.Presented.Presents > TargetOne.Presented.Presents, "The presents went from %u to %u\n",
       TargetOne.Presented.Presents, TargetTwo.Presented.Presents);
    ok(TargetTwo.Presented.Refreshes > TargetOne.Presented.Refreshes, "The refreshes went from %u to %u\n",
       TargetOne.Presented.Refreshes, TargetTwo.Presented.Refreshes);
    ok(TargetTwo.Presented.Time > TargetOne.Presented.Time, "The presented times were %I64u and %I64u\n",
       TargetOne.Presented.Time, TargetTwo.Presented.Time);
    ok_dec(TargetTwo.Presented.VirtualRefreshes, TargetTwo.Presented.Refreshes);

    ok_hex(GetFrameId(2, &Completed), S_OK);
    ok_hex(GetFrameId(1, &Confirmed), S_OK);
    ok_hex(GetFrameId(0, &Created), S_OK);
    ok(Completed <= Confirmed && Confirmed <= Created, "Created %I64u, confirmed %I64u, completed %I64u\n", Created, Confirmed,
       Completed);

    /* 300 frames are remembered */
    for (i = 0; Last < First + 300; ++i)
        Last = DrawFrame(S, Visual, i);
    ok_hex(GetStatistics(First, &One, 0, NULL, NULL), NOT_FOUND);
    ok_hex(GetTargetStatistics(First, &Target, &TargetOne), NOT_FOUND);
    ok_hex(GetFrameId(0, &Created), S_OK);
    ok_hex(GetStatistics(Created - 290, &One, 0, NULL, NULL), S_OK);

    S.Root->RemoveVisual(Visual);
    Visual->Release();
    Surface->Release();
}

static void
TestMouse(Scene &S)
{
    IDCompositionVisual2 *Visual = S.Visual(NULL, 0.0f, 0.0f);
    HWND Child = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 50, 50, S.Window, NULL, NULL, NULL);
    UINT i;

    for (i = 0; i < 2; ++i)
    {
        ok_hex(AttachMouse[i](Visual, S.Window, TRUE), S_OK);
        ok_hex(AttachMouse[i](Visual, S.Window, TRUE), S_OK);
        ok_hex(AttachMouse[i](Visual, S.Window, FALSE), S_OK);
        ok_hex(AttachMouse[i](Visual, S.Window, FALSE), S_OK);
        ok_hex(AttachMouse[i](Visual, Child, TRUE), S_OK);
        /* A visual that had a window refuses none, once */
        ok_hex(AttachMouse[i](Visual, NULL, TRUE), E_INVALIDARG);
        ok_hex(AttachMouse[i](Visual, NULL, FALSE), S_OK);
        ok_hex(AttachMouse[i](Visual, NULL, TRUE), S_OK);
        ok_hex(AttachMouse[i](Visual, GetDesktopWindow(), TRUE), E_INVALIDARG);
        ok_hex(AttachMouse[i](Visual, FindWindowW(L"Shell_TrayWnd", NULL), TRUE), E_ACCESSDENIED);
        ok_hex(AttachMouse[i](Visual, FindWindowW(L"Shell_TrayWnd", NULL), FALSE), E_ACCESSDENIED);
        ok_hex(AttachMouse[i](Visual, (HWND)0x7777, TRUE), E_INVALIDARG);
        ok_hex(AttachMouse[i](Visual, (HWND)0x7777, FALSE), E_INVALIDARG);
        ok_hex(AttachMouse[i](NULL, S.Window, TRUE), E_INVALIDARG);
        ok_hex(AttachMouse[i](NULL, S.Window, FALSE), E_INVALIDARG);
    }
    S.Root->RemoveVisual(Visual);
    Visual->Release();
}

static void
TestDeviceStatistics(Scene &S)
{
    DCOMPOSITION_FRAME_STATISTICS Stats;
    LARGE_INTEGER Frequency;
    LONGLONG Begin, End, Period;

    QueryPerformanceFrequency(&Frequency);
    WaitForClock(0, NULL, INFINITE);
    Begin = Now();
    ok_hex(S.Comp->GetFrameStatistics(&Stats), S_OK);
    End = Now();
    ok(Stats.timeFrequency.QuadPart == Frequency.QuadPart, "The frequency is %I64d\n", Stats.timeFrequency.QuadPart);
    ok(Stats.currentTime.QuadPart >= Begin && Stats.currentTime.QuadPart <= End, "The time is %I64d, not from %I64d to %I64d\n",
       Stats.currentTime.QuadPart, Begin, End);
    ok(Stats.currentCompositionRate.Numerator == Frequency.QuadPart, "The rate is %u / %u\n",
       Stats.currentCompositionRate.Numerator, Stats.currentCompositionRate.Denominator);
    Period = Stats.currentCompositionRate.Denominator;
    ok(Period >= Frequency.QuadPart / 1000 && Period <= Frequency.QuadPart / 20, "The period is %I64d\n", Period);
    ok(Stats.lastFrameTime.QuadPart <= Stats.currentTime.QuadPart + Period &&
           Stats.lastFrameTime.QuadPart >= Stats.currentTime.QuadPart - 2 * Period,
       "The last frame was at %I64d, now is %I64d\n", Stats.lastFrameTime.QuadPart, Stats.currentTime.QuadPart);
    ok(Stats.nextEstimatedFrameTime.QuadPart > Stats.currentTime.QuadPart &&
           Stats.nextEstimatedFrameTime.QuadPart <= Stats.currentTime.QuadPart + 2 * Period + Period / 10,
       "The next frame is at %I64d, now is %I64d\n", Stats.nextEstimatedFrameTime.QuadPart, Stats.currentTime.QuadPart);
}

START_TEST(compositor_clock)
{
    Scene S;

    if (!FindFunctions())
    {
        skip("The compositor clock is missing\n");
        return;
    }
    if (sizeof(void *) == 8)
        TestWaits();
    else
        skip("The 32-bit wait of Windows 11 takes its handles for 64-bit ones\n");
    TestArguments();
    if (!S.Open())
        return;
    TestFrames(S);
    TestMouse(S);
    TestDeviceStatistics(S);
    S.Close();
}
