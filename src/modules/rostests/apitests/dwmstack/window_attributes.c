/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Which window attributes can be read and written, with what sizes, values and windows
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

#define TOO_SMALL HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)

typedef enum
{
    NoRead,
    ReadAny,
    ReadExact,
    ReadRect
} READING;

typedef enum
{
    NoWrite,
    NoWriteWindow,
    NoWriteRect,
    WriteAny,
    WriteExact,
    WriteEight
} WRITING;

static const struct
{
    DWORD Attribute;
    READING Read;
    BOOL ReadWindowFirst;
    WRITING Write;
} Attributes[] =
{
    {0, NoRead, FALSE, NoWrite},
    {1, ReadAny, TRUE, NoWriteWindow},
    {2, NoRead, TRUE, WriteAny},
    {3, NoRead, TRUE, WriteAny},
    {4, NoRead, TRUE, WriteAny},
    {5, ReadRect, TRUE, NoWriteRect},
    {6, NoRead, TRUE, WriteAny},
    {7, NoRead, TRUE, WriteAny},
    {8, NoRead, FALSE, NoWrite},
    {9, ReadRect, TRUE, NoWriteRect},
    {10, NoRead, TRUE, WriteAny},
    {11, NoRead, TRUE, WriteAny},
    {12, NoRead, TRUE, WriteAny},
    {13, NoRead, TRUE, WriteAny},
    {14, ReadAny, TRUE, NoWriteWindow},
    {15, ReadAny, TRUE, NoWrite},
    {16, ReadAny, TRUE, WriteAny},
    {17, NoRead, FALSE, WriteExact},
    {18, NoRead, FALSE, NoWrite},
    {19, ReadAny, TRUE, WriteAny},
    {20, ReadAny, TRUE, WriteAny},
    {21, NoRead, FALSE, NoWrite},
    {32, NoRead, FALSE, NoWrite},
    {33, ReadAny, TRUE, WriteAny},
    {34, NoRead, FALSE, WriteExact},
    {35, NoRead, FALSE, WriteExact},
    {36, NoRead, FALSE, WriteExact},
    {37, ReadExact, TRUE, NoWrite},
    {38, ReadAny, TRUE, WriteAny},
    {39, NoRead, TRUE, WriteAny},
    {40, NoRead, TRUE, WriteEight},
    {41, NoRead, FALSE, NoWrite},
};

static HRESULT
ExpectedRead(ULONG i, DWORD Size)
{
    switch (Attributes[i].Read)
    {
        case ReadAny:
            return S_OK;
        case ReadExact:
            return Size == sizeof(DWORD) ? S_OK : E_INVALIDARG;
        case ReadRect:
            return Size >= sizeof(RECT) ? S_OK : TOO_SMALL;
        default:
            return E_INVALIDARG;
    }
}

static HRESULT
ExpectedWrite(ULONG i, DWORD Size)
{
    switch (Attributes[i].Write)
    {
        case WriteAny:
            return S_OK;
        case WriteExact:
            return Size == sizeof(DWORD) ? S_OK : E_INVALIDARG;
        case WriteEight:
            return Size >= 8 ? S_OK : TOO_SMALL;
        case NoWriteRect:
            return Size >= sizeof(RECT) ? E_INVALIDARG : TOO_SMALL;
        default:
            return E_INVALIDARG;
    }
}

static void
TestSizes(HWND Window)
{
    static const DWORD Sizes[] = {4, 8, 12, 16, 20, 64};
    BYTE Data[64];
    HRESULT Result;
    ULONG i, s;

    for (i = 0; i < _countof(Attributes); ++i)
    {
        const DWORD Attribute = Attributes[i].Attribute;

        for (s = 0; s < _countof(Sizes); ++s)
        {
            if (Attribute == 40 && Sizes[s] == 4)
                continue;
            Result = DwmGetWindowAttribute(Window, Attribute, Data, Sizes[s]);
            ok(Result == ExpectedRead(i, Sizes[s]), "read %lu size %lu: %#lx\n", Attribute, Sizes[s], Result);
        }
        for (s = 0; s < _countof(Sizes); ++s)
        {
            ZeroMemory(Data, sizeof(Data));
            Result = DwmSetWindowAttribute(Window, Attribute, Data, Sizes[s]);
            ok(Result == ExpectedWrite(i, Sizes[s]), "write %lu size %lu: %#lx\n", Attribute, Sizes[s], Result);
        }
    }
}

static void
TestWindows(HWND Window)
{
    HWND Child = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 50, 50, Window, NULL, NULL, NULL);
    BYTE Data[64];
    HRESULT Result, Expected;
    ULONG i;

    ok(Child != NULL, "No child window\n");
    for (i = 0; i < _countof(Attributes); ++i)
    {
        const DWORD Attribute = Attributes[i].Attribute;
        const DWORD Size = Attributes[i].Read == ReadRect || Attribute == 40 ? 16 : 4;

        Expected = Attributes[i].ReadWindowFirst ? E_HANDLE : E_INVALIDARG;
        Result = DwmGetWindowAttribute(NULL, Attribute, Data, Size);
        ok(Result == Expected, "read %lu without a window: %#lx\n", Attribute, Result);
        if (Attribute != 5 && Attribute != 40)
        {
            Expected = Attribute == 14 || Attribute == 37 ? S_OK : Attributes[i].Read == NoRead ? E_INVALIDARG : E_HANDLE;
            if (Attribute == 39)
                Expected = E_HANDLE;
            Result = DwmGetWindowAttribute(Child, Attribute, Data, Size);
            ok(Result == Expected, "read %lu of a child: %#lx\n", Attribute, Result);
        }
        ZeroMemory(Data, sizeof(Data));
        Expected = Attributes[i].Write == NoWrite || Attributes[i].Write == NoWriteRect ? E_INVALIDARG : E_HANDLE;
        if (Attributes[i].Write == NoWriteRect)
            continue;
        Result = DwmSetWindowAttribute(NULL, Attribute, Data, Size);
        ok(Result == Expected, "write %lu without a window: %#lx\n", Attribute, Result);
        Result = DwmSetWindowAttribute(Child, Attribute, Data, Size);
        ok(Result == Expected, "write %lu of a child: %#lx\n", Attribute, Result);
    }
    DestroyWindow(Child);
}

static void
TestValues(HWND Window)
{
    static const DWORD Values[] = {1, 2, 3, 4, 5, 6, 0xff, 0x02000000, 0xfffffffe, 0xffffffff, 0};
    static const DWORD Booleans[] = {16, 19, 20};
    DWORD Value, Read;
    HRESULT Result;
    ULONG i, v;

    for (v = 0; v < _countof(Values); ++v)
    {
        Value = Values[v];
        for (i = 0; i < _countof(Booleans); ++i)
        {
            Read = 0x33;
            Result = DwmSetWindowAttribute(Window, Booleans[i], &Value, sizeof(Value));
            ok(Result == S_OK, "write %lu value %#lx: %#lx\n", Booleans[i], Value, Result);
            Result = DwmGetWindowAttribute(Window, Booleans[i], &Read, sizeof(Read));
            ok(Result == S_OK && Read == (Value != 0), "read %lu after %#lx: %#lx, %#lx\n", Booleans[i], Value, Result,
               Read);
        }
        Read = 0x33;
        Result = DwmSetWindowAttribute(Window, DWMWA_WINDOW_CORNER_PREFERENCE, &Value, sizeof(Value));
        ok(Result == (Value <= 4 ? S_OK : E_INVALIDARG), "corner %#lx: %#lx\n", Value, Result);
        ok_long(DwmGetWindowAttribute(Window, DWMWA_WINDOW_CORNER_PREFERENCE, &Read, sizeof(Read)), S_OK);
        ok(Read == (Value <= 4 ? Value : 4), "corner %#lx reads as %#lx\n", Value, Read);
        ok_long(DwmSetWindowAttribute(Window, DWMWA_SYSTEMBACKDROP_TYPE, &Value, sizeof(Value)), S_OK);
        ok_long(DwmGetWindowAttribute(Window, DWMWA_SYSTEMBACKDROP_TYPE, &Read, sizeof(Read)), S_OK);
        ok(Read == Value, "backdrop %#lx reads as %#lx\n", Value, Read);
        for (i = DWMWA_BORDER_COLOR; i <= DWMWA_TEXT_COLOR; ++i)
        {
            const BOOL Refused = Value == 0x02000000 || (Value == DWMWA_COLOR_NONE && i == DWMWA_TEXT_COLOR);

            Result = DwmSetWindowAttribute(Window, i, &Value, sizeof(Value));
            ok(Result == (Refused ? E_INVALIDARG : S_OK), "colour %lu value %#lx: %#lx\n", i, Value, Result);
        }
    }
}

static void
TestThickness(void)
{
    static const DWORD Styles[] =
    {
        WS_OVERLAPPEDWINDOW, WS_CAPTION, WS_POPUP, WS_POPUP | WS_BORDER, WS_POPUP | WS_DLGFRAME, WS_POPUP | WS_THICKFRAME
    };
    const DWORD Expected = GetDpiForSystem() / 96;
    DWORD Thickness;
    HWND Window;
    ULONG i;

    for (i = 0; i < _countof(Styles); ++i)
    {
        Window = CreateWindowW(L"STATIC", L"", Styles[i] | WS_VISIBLE, 50, 50, 300, 200, NULL, NULL, NULL, NULL);
        Thickness = 99;
        ok_long(DwmGetWindowAttribute(Window, DWMWA_VISIBLE_FRAME_BORDER_THICKNESS, &Thickness, sizeof(Thickness)), S_OK);
        ok(Thickness == Expected, "style %#lx: border of %lu, expected %lu\n", Styles[i], Thickness, Expected);
        DestroyWindow(Window);
    }
}

START_TEST(window_attributes)
{
    HWND Window = CreateWindowW(L"STATIC", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, NULL, NULL, NULL,
                                NULL);
    DWORD Value;

    ok(Window != NULL, "No window\n");
    ok_long(DwmGetWindowAttribute(Window, DWMWA_CLOAKED, NULL, sizeof(Value)), E_INVALIDARG);
    ok_long(DwmGetWindowAttribute(Window, DWMWA_CLOAKED, &Value, sizeof(Value) - 1), E_INVALIDARG);
    ok_long(DwmSetWindowAttribute(Window, DWMWA_TRANSITIONS_FORCEDISABLED, NULL, sizeof(Value)), E_INVALIDARG);
    ok_long(DwmSetWindowAttribute(Window, DWMWA_TRANSITIONS_FORCEDISABLED, &Value, sizeof(Value) - 1), E_INVALIDARG);
    TestSizes(Window);
    TestWindows(Window);
    TestValues(Window);
    TestThickness();
    DestroyWindow(Window);
}
