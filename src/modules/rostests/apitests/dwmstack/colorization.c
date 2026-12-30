/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for the colour of the window frames (DwmGetColorizationColor)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <winuser.h>
#include <wingdi.h>
#include <dwmapi.h>

#ifndef WM_DWMCOLORIZATIONCOLORCHANGED
#define WM_DWMCOLORIZATIONCOLORCHANGED 0x0320
#endif

typedef struct _PARAMETERS
{
    DWORD Color, Afterglow, ColorBalance, AfterglowBalance, BlurBalance;
    DWORD EnableWindowColorization, GlassAttribute;
} PARAMETERS;

typedef HRESULT (WINAPI *GET_PARAMETERS)(PARAMETERS *Parameters);
typedef HRESULT (WINAPI *SET_PARAMETERS)(const PARAMETERS *Parameters, BOOL DoNotPersist);

static ULONG Changes;
static WPARAM NewColor;
static LPARAM NewOpaque;

static LRESULT CALLBACK
ColorProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_DWMCOLORIZATIONCOLORCHANGED)
    {
        ++Changes;
        NewColor = wParam;
        NewOpaque = lParam;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static void
Compose(void)
{
    MSG Message;
    int Frame;

    for (Frame = 0; Frame < 20; ++Frame)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        DwmFlush();
    }
}

START_TEST(colorization)
{
    static const struct { PARAMETERS Set; DWORD Expected; } Tests[] =
    {
        {{0xc40078d4, 0xc40078d4, 100, 0, 0}, 0xff0078d4},
        {{0xc40078d4, 0xc40078d4, 89, 10, 1}, 0xe3006fc4},
        {{0xff0078d4, 0xff0078d4, 89, 10, 1}, 0xe3006fc4},
        {{0x000078d4, 0x000078d4, 89, 10, 1}, 0xe3006fc4},
        {{0xc40078d4, 0xc40078d4, 50, 10, 1}, 0xe3003e6e},
        {{0xc40078d4, 0xc40078d4, 0, 0, 100}, 0x00000000},
        {{0xc4ff0000, 0xc400ff00, 60, 30, 10}, 0x99990a00},
        {{0xc4ff0000, 0xc400ff00, 20, 70, 10}, 0x33330800},
        {{0x6b74b8fc, 0x6b74b8fc, 8, 43, 49}, 0x140c131a},
    };
    HMODULE Module = LoadLibraryW(L"dwmapi.dll");
    GET_PARAMETERS GetParameters = (GET_PARAMETERS)GetProcAddress(Module, MAKEINTRESOURCEA(127));
    SET_PARAMETERS SetParameters = (SET_PARAMETERS)GetProcAddress(Module, MAKEINTRESOURCEA(131));
    PARAMETERS Original = {0}, Now;
    WNDCLASSW Class = {0};
    BOOL Opaque, Enabled = FALSE;
    DWORD Color;
    HWND Window, Hidden;
    ULONG i;

    ok_long(DwmGetColorizationColor(NULL, &Opaque), E_INVALIDARG);
    ok_long(DwmGetColorizationColor(&Color, NULL), E_INVALIDARG);
    if (DwmIsCompositionEnabled(&Enabled) != S_OK || !Enabled || GetParameters == NULL || SetParameters == NULL)
    {
        skip("no composition\n");
        return;
    }
    Class.lpfnWndProc = ColorProc;
    Class.lpszClassName = L"Colorization";
    RegisterClassW(&Class);
    ok_long(GetParameters(NULL), E_INVALIDARG);
    ok_long(GetParameters(&Original), S_OK);
    Color = 0;
    ok_long(DwmGetColorizationColor(&Color, &Opaque), S_OK);
    ok(Color != 0, "no colour\n");
    Now = Original;
    Now.Color = Now.Afterglow = 0xff123456;
    Now.ColorBalance = 100;
    Now.AfterglowBalance = Now.BlurBalance = 0;
    ok_long(SetParameters(&Now, FALSE), S_OK);
    Compose();
    Window = CreateWindowW(L"Colorization", L"", WS_POPUP | WS_VISIBLE, 0, 0, 50, 50, NULL, NULL, NULL, NULL);
    Hidden = CreateWindowW(L"Colorization", L"", WS_POPUP, 0, 0, 50, 50, NULL, NULL, NULL, NULL);
    for (i = 0; i < ARRAYSIZE(Tests); ++i)
    {
        DWORD Before;

        DwmGetColorizationColor(&Before, &Opaque);
        Changes = 0;
        ok_long(SetParameters(&Tests[i].Set, FALSE), S_OK);
        Compose();
        Opaque = 2;
        ok_long(DwmGetColorizationColor(&Color, &Opaque), S_OK);
        ok(Color == Tests[i].Expected, "%lu: colour %08lx, expected %08lx\n", i, Color, Tests[i].Expected);
        ok(Opaque == TRUE, "%lu: opaque %d\n", i, Opaque);
        ok(Changes == (Before != Color ? 2 : 0), "%lu: %lu messages\n", i, Changes);
        if (Changes != 0)
        {
            ok((DWORD)NewColor == Color, "%lu: message with %08lx\n", i, (DWORD)NewColor);
            ok(NewOpaque == TRUE, "%lu: message with %ld\n", i, (LONG)NewOpaque);
        }
        memset(&Now, 0xcc, sizeof(Now));
        ok_long(GetParameters(&Now), S_OK);
        ok(memcmp(&Now, &Tests[i].Set, sizeof(Now)) == 0, "%lu: other parameters\n", i);
    }
    ok_long(SetParameters(&Original, FALSE), S_OK);
    DestroyWindow(Window);
    DestroyWindow(Hidden);
}
