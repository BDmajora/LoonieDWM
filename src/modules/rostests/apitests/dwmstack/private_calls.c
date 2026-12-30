/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     What the private calls of dwmapi answer to arguments that name nothing, and DwmpGetTitlebarInfo
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

static HMODULE DwmApi;
#define Call(Ordinal, Types) ((HRESULT (WINAPI *) Types)GetProcAddress(DwmApi, (LPCSTR)Ordinal))

static void
TestTitleBar(void)
{
    static const struct { DWORD ExStyle, Style; BOOL Frame; } Tests[] =
    {
        {0, WS_OVERLAPPEDWINDOW, TRUE},
        {0, WS_CAPTION | WS_SYSMENU, TRUE},
        {0, WS_CAPTION, TRUE},
        {0, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, TRUE},
        {WS_EX_CONTEXTHELP, WS_CAPTION | WS_SYSMENU, TRUE},
        {WS_EX_TOOLWINDOW, WS_CAPTION | WS_SYSMENU, TRUE},
        {0, WS_POPUP, FALSE},
    };
    TITLEBARINFOEX Dwm, Message;
    HWND Window;
    ULONG i, Byte;

    ok_long(Call(179, (HWND, void *))(NULL, &Dwm), E_INVALIDARG);
    for (i = 0; i < _countof(Tests); ++i)
    {
        Window = CreateWindowExW(Tests[i].ExStyle, L"STATIC", L"", Tests[i].Style | WS_VISIBLE, 50, 50, 300, 200, NULL,
                                 NULL, NULL, NULL);
        ok(Window != NULL, "%lu: no window\n", i);
        FillMemory(&Dwm, sizeof(Dwm), 0x11);
        ok_long(Call(179, (HWND, void *))(Window, &Dwm), S_OK);
        ok(Dwm.cbSize == 0x11111111, "%lu: the size changed to %#lx\n", i, Dwm.cbSize);
        if (Tests[i].Frame)
        {
            ZeroMemory(&Message, sizeof(Message));
            Message.cbSize = sizeof(Message);
            SendMessageW(Window, WM_GETTITLEBARINFOEX, 0, (LPARAM)&Message);
            ok(EqualRect(&Dwm.rcTitleBar, &Message.rcTitleBar), "%lu: title bar %s, expected %s\n", i,
               wine_dbgstr_rect(&Dwm.rcTitleBar), wine_dbgstr_rect(&Message.rcTitleBar));
            ok(!memcmp(Dwm.rgstate, Message.rgstate, sizeof(Dwm.rgstate)), "%lu: other states\n", i);
            ok(!memcmp(Dwm.rgrect, Message.rgrect, sizeof(Dwm.rgrect)), "%lu: other places\n", i);
        }
        else
        {
            for (Byte = 0; Byte < sizeof(Dwm) && ((BYTE *)&Dwm)[Byte] == 0x11; ++Byte);
            ok(Byte == sizeof(Dwm), "%lu: byte %lu changed\n", i, Byte);
        }
        DestroyWindow(Window);
    }
}

static void
TestTransitionRequests(void)
{
    static const BYTE Known[] = {3, 4, 5, 14, 15, 16, 17, 18, 19, 34, 50, 56, 57, 64, 66, 70, 71, 72, 81, 82, 83, 93, 103, 110, 111};
    static const BYTE Refused[] = {67, 68, 69, 75, 77, 78, 90, 91, 92, 105, 106, 107};
    static const GUID Activity = {0x5f8a2c11, 0x3d42, 0x4b0e, {0x91, 0x7c, 0x20, 0x64, 0xd3, 0x55, 0x8e, 0x0a}};
    HRESULT Expected, Hr;
    ULONG Request;

    for (Request = 0; Request < 160; ++Request)
    {
        Expected = memchr(Known, Request, sizeof(Known)) ? S_OK : memchr(Refused, Request, sizeof(Refused)) ? E_FAIL : E_INVALIDARG;
        Hr = Call(138, (DWORD))(Request);
        ok(Hr == Expected, "Request %lu: %#lx\n", Request, Hr);
        ok_long(Call(140, (DWORD))(Request), S_OK);
        Hr = Call(145, (DWORD, const GUID *))(Request, &Activity);
        ok(Hr == Expected, "Request %lu with an activity: %#lx\n", Request, Hr);
        ok_long(Call(140, (DWORD))(Request), S_OK);
    }
    ok_long(Call(138, (DWORD))(0x80000003), E_INVALIDARG);
}

START_TEST(private_calls)
{
    const RECT Rect = {0, 0, 100, 100};
    DWORD Value = 0;
    BOOL Wow64 = FALSE;
    HWND Window;

    /* Windows 11 gives other answers to 32-bit programs in WoW64 */
    IsWow64Process(GetCurrentProcess(), &Wow64);
    DwmApi = LoadLibraryW(L"dwmapi.dll");
    Window = CreateWindowW(L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, NULL, NULL, NULL, NULL);
    ok_long(Call(139, (HWND, DWORD))(NULL, 1), HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
    ok_long(Call(142, (ULONGLONG, const RECT *, ULONGLONG, ULONGLONG, ULONGLONG, BOOL, DWORD))(1, &Rect, 0, 0, 0, 0, 0),
            HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
    if (!Wow64)
    {
        TestTitleBar();
        ok_long(Call(157, (HANDLE, ULONGLONG, ULONGLONG, DWORD))(NULL, 1, 1, 0), S_OK);
        ok_long(Call(158, (ULONGLONG, DWORD *))(1, &Value), HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE));
    }
    TestTransitionRequests();
    ok_long(Call(175, (ULONGLONG, ULONGLONG))(1, 1), E_NOTIMPL);
    ok_long(Call(176, (ULONGLONG))(1), E_ACCESSDENIED);
    ok_long(Call(177, (ULONGLONG))(1), E_ACCESSDENIED);
    ok_long(Call(182, (ULONGLONG))(1), E_ACCESSDENIED);
    ok_long(Call(183, (ULONGLONG, HWND))(1, Window), E_ACCESSDENIED);
    ok_long(Call(184, (ULONGLONG, DWORD))(1, 1), E_ACCESSDENIED);
    ok_long(Call(185, (ULONGLONG, DWORD))(1, 1), E_ACCESSDENIED);
    ok_long(Call(191, (ULONGLONG))(1), E_ACCESSDENIED);
    ok_long(Call(193, (ULONGLONG, DWORD))(1, 1), E_ACCESSDENIED);
    ok_long(Call(188, (BOOL))(TRUE), E_UNEXPECTED);
    ok_long(Call(188, (BOOL))(FALSE), S_OK);
    DestroyWindow(Window);
}
