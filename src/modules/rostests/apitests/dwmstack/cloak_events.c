/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests for the events that tell accessibility programs about cloaked windows
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

#ifndef DWM_CLOAKED_APP
#define DWM_CLOAKED_APP 1
#endif

static struct { DWORD Event; HWND Window; LONG Object, Child; DWORD Thread; } Seen[16];
static ULONG SeenCount;
static HWND Window, Owned, Other;
static BOOL Marked;

#define MARK_OBJECT 0x1234

static void CALLBACK
OnEvent(HWINEVENTHOOK Hook, DWORD Event, HWND Source, LONG Object, LONG Child, DWORD Thread, DWORD Time)
{
    if (Object == MARK_OBJECT)
        Marked = TRUE;
    if (Object == MARK_OBJECT || (Source != Window && Source != Owned && Source != Other) || SeenCount == ARRAYSIZE(Seen))
        return;
    Seen[SeenCount].Event = Event;
    Seen[SeenCount].Window = Source;
    Seen[SeenCount].Object = Object;
    Seen[SeenCount].Child = Child;
    Seen[SeenCount].Thread = Thread;
    ++SeenCount;
}

static void
CheckEvents(const char *Case, DWORD Event, HWND First, HWND Second)
{
    HWND Expected[2] = {First, Second};
    ULONG Count = (First != NULL) + (Second != NULL), i;
    MSG Message;

    /* Events arrive in order, so this one is the last */
    Marked = FALSE;
    NotifyWinEvent(EVENT_OBJECT_UNCLOAKED, Other, MARK_OBJECT, 0);
    while (!Marked && MsgWaitForMultipleObjects(0, NULL, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
    }
    ok(SeenCount == Count, "%s: %lu events, expected %lu\n", Case, SeenCount, Count);
    for (i = 0; i < min(SeenCount, Count); ++i)
    {
        ok(Seen[i].Event == Event, "%s: event %lu is %lx, expected %lx\n", Case, i, Seen[i].Event, Event);
        ok(Seen[i].Window == Expected[i], "%s: event %lu is for %p, expected %p\n", Case, i, Seen[i].Window, Expected[i]);
        ok(Seen[i].Object == OBJID_WINDOW && Seen[i].Child == CHILDID_SELF, "%s: event %lu names %ld, %ld\n", Case, i,
           Seen[i].Object, Seen[i].Child);
        ok(Seen[i].Thread == GetCurrentThreadId(), "%s: event %lu is of thread %lx\n", Case, i, Seen[i].Thread);
    }
    SeenCount = 0;
}

static void
Cloak(const char *Case, HWND Target, BOOL Value, HWND First, HWND Second)
{
    HRESULT hr = DwmSetWindowAttribute(Target, DWMWA_CLOAK, &Value, sizeof(Value));
    DWORD Cloaked = 0xdead;

    ok(hr == S_OK, "%s: gave %08lx\n", Case, hr);
    hr = DwmGetWindowAttribute(Target, DWMWA_CLOAKED, &Cloaked, sizeof(Cloaked));
    ok(hr == S_OK && Cloaked == (Value ? DWM_CLOAKED_APP : 0), "%s: %08lx, cloaked is %lx\n", Case, hr, Cloaked);
    CheckEvents(Case, Value ? EVENT_OBJECT_CLOAKED : EVENT_OBJECT_UNCLOAKED, First, Second);
}

static void
CheckWindows(const char *State)
{
    trace("%s windows\n", State);
    Cloak("cloak", Window, TRUE, Window, Owned);
    Cloak("cloak again", Window, TRUE, NULL, NULL);
    Cloak("uncloak", Window, FALSE, Window, Owned);
    Cloak("uncloak again", Window, FALSE, NULL, NULL);
    Cloak("cloak the owned window", Owned, TRUE, Owned, NULL);
    Cloak("cloak its owner", Window, TRUE, Window, NULL);
    Cloak("uncloak both", Window, FALSE, Window, Owned);
    Cloak("uncloak the owned window", Owned, FALSE, NULL, NULL);
}

START_TEST(cloak_events)
{
    HWINEVENTHOOK Hook;
    BOOL Value = TRUE;
    HWND Child;
    HRESULT hr;

    Window = CreateWindowW(L"static", L"", WS_OVERLAPPEDWINDOW, 50, 50, 300, 200, NULL, NULL, NULL, NULL);
    Owned = CreateWindowW(L"static", L"", WS_POPUP, 80, 80, 50, 50, Window, NULL, NULL, NULL);
    Other = CreateWindowW(L"static", L"", WS_OVERLAPPEDWINDOW, 350, 50, 300, 200, NULL, NULL, NULL, NULL);
    Child = CreateWindowW(L"static", L"", WS_CHILD | WS_VISIBLE, 0, 0, 20, 20, Window, NULL, NULL, NULL);
    Hook = SetWinEventHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, NULL, OnEvent, GetCurrentProcessId(), 0,
                           WINEVENT_OUTOFCONTEXT);
    ok(Hook != NULL, "no hook: %lu\n", GetLastError());

    CheckWindows("hidden");
    ShowWindow(Other, SW_SHOWNA);
    ShowWindow(Window, SW_SHOWNA);
    ShowWindow(Owned, SW_SHOWNA);
    CheckWindows("shown");

    hr = DwmSetWindowAttribute(Child, DWMWA_CLOAK, &Value, sizeof(Value));
    ok(hr == HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE), "a child window: %08lx\n", hr);
    CheckEvents("a child window", 0, NULL, NULL);

    Cloak("cloak before hiding", Window, TRUE, Window, Owned);
    ShowWindow(Window, SW_HIDE);
    ShowWindow(Window, SW_SHOWNA);
    CheckEvents("hide and show a cloaked window", 0, NULL, NULL);
    DestroyWindow(Window);
    CheckEvents("destroy a cloaked window", 0, NULL, NULL);
    DestroyWindow(Other);
    UnhookWinEvent(Hook);
}
