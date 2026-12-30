/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for the borders of windows with WS_EX_STATICEDGE
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

typedef struct { LONG Left, Top, Right, Bottom; DWORD ExStyle; } BORDERS;

static BORDERS
Measure(HWND Window)
{
    BORDERS Borders;
    RECT Frame, Client;

    GetWindowRect(Window, &Frame);
    GetClientRect(Window, &Client);
    MapWindowPoints(Window, NULL, (POINT *)&Client, 2);
    Borders.Left = Client.left - Frame.left;
    Borders.Top = Client.top - Frame.top;
    Borders.Right = Frame.right - Client.right;
    Borders.Bottom = Frame.bottom - Client.bottom;
    Borders.ExStyle = GetWindowLongW(Window, GWL_EXSTYLE) & (WS_EX_WINDOWEDGE | WS_EX_STATICEDGE);
    return Borders;
}

static BORDERS
MeasureNew(HWND Parent, DWORD Style, DWORD ExStyle)
{
    HWND Window = CreateWindowExW(ExStyle, L"static", L"", Style, 40, 40, 300, 200, Style & WS_CHILD ? Parent : NULL, NULL,
                                  NULL, NULL);
    BORDERS Borders = Measure(Window);

    DestroyWindow(Window);
    return Borders;
}

static BORDERS
MeasureAdjusted(DWORD Style, DWORD ExStyle)
{
    RECT Rect = {0, 0, 100, 100};
    BORDERS Borders;

    ok(AdjustWindowRectEx(&Rect, Style, FALSE, ExStyle), "AdjustWindowRectEx failed: %lu\n", GetLastError());
    Borders.Left = -Rect.left;
    Borders.Top = -Rect.top;
    Borders.Right = Rect.right - 100;
    Borders.Bottom = Rect.bottom - 100;
    Borders.ExStyle = 0;
    return Borders;
}

static void
CheckBorders(const char *Case, DWORD Style, DWORD ExStyle, BORDERS Plain, BORDERS Seen, LONG Change)
{
    ok(Seen.Left == Plain.Left + Change && Seen.Top == Plain.Top + Change && Seen.Right == Plain.Right + Change &&
       Seen.Bottom == Plain.Bottom + Change, "%s %08lx, %08lx: %ld, %ld, %ld, %ld, expected %ld, %ld, %ld, %ld\n", Case,
       Style, ExStyle, Seen.Left, Seen.Top, Seen.Right, Seen.Bottom, Plain.Left + Change, Plain.Top + Change,
       Plain.Right + Change, Plain.Bottom + Change);
}

START_TEST(StaticEdge)
{
    static const DWORD Styles[] =
    {
        WS_POPUP, WS_POPUP | WS_BORDER, WS_POPUP | WS_DLGFRAME, WS_POPUP | WS_THICKFRAME, WS_POPUP | WS_CAPTION,
        WS_POPUP | WS_CAPTION | WS_THICKFRAME, WS_OVERLAPPED, WS_OVERLAPPEDWINDOW, WS_CHILD, WS_CHILD | WS_BORDER,
        WS_CHILD | WS_VSCROLL, WS_CHILD | WS_THICKFRAME
    };
    static const DWORD Others[] = {0, WS_EX_CLIENTEDGE, WS_EX_DLGMODALFRAME, WS_EX_TOOLWINDOW};
    HWND Parent = CreateWindowW(L"static", L"", WS_OVERLAPPEDWINDOW, 0, 0, 600, 400, NULL, NULL, NULL, NULL), Window;
    UINT i, j;

    for (i = 0; i < ARRAYSIZE(Styles); ++i)
    {
        for (j = 0; j < ARRAYSIZE(Others); ++j)
        {
            const DWORD Style = Styles[i], ExStyle = Others[j] | WS_EX_STATICEDGE;
            const BOOL Overlapped = !(Style & (WS_POPUP | WS_CHILD)), Modal = Others[j] == WS_EX_DLGMODALFRAME;
            const BOOL Edge = Modal || Overlapped || (Style & (WS_DLGFRAME | WS_THICKFRAME));
            BORDERS Plain = MeasureNew(Parent, Style, Others[j]), Seen = MeasureNew(Parent, Style, ExStyle);

            ok(Plain.ExStyle == (Edge ? WS_EX_WINDOWEDGE : 0), "%08lx, %08lx: got %08lx\n", Style, Others[j], Plain.ExStyle);
            /* The static edge takes the place of the outer one, but a window that is neither a popup nor a child keeps both */
            ok(Seen.ExStyle == (WS_EX_STATICEDGE | (Modal || Overlapped ? WS_EX_WINDOWEDGE : 0)), "%08lx, %08lx: got %08lx\n",
               Style, ExStyle, Seen.ExStyle);
            CheckBorders("new window", Style, ExStyle, Plain, Seen, Modal || Overlapped ? 0 : Edge ? -1 : 1);

            Plain = MeasureAdjusted(Style, Others[j]);
            Seen = MeasureAdjusted(Style, ExStyle);
            CheckBorders("AdjustWindowRectEx", Style, ExStyle, Plain, Seen,
                         Modal ? 0 : (Style & (WS_DLGFRAME | WS_THICKFRAME)) ? -1 : 1);
            Seen = MeasureAdjusted(Style, ExStyle | WS_EX_WINDOWEDGE);
            CheckBorders("AdjustWindowRectEx, window edge", Style, ExStyle | WS_EX_WINDOWEDGE, Plain, Seen,
                         Modal ? 0 : (Style & (WS_DLGFRAME | WS_THICKFRAME)) ? -1 : 1);

            Window = CreateWindowExW(Others[j], L"static", L"", Style, 40, 40, 300, 200, Style & WS_CHILD ? Parent : NULL,
                                     NULL, NULL, NULL);
            Plain = Measure(Window);
            SetWindowLongW(Window, GWL_EXSTYLE, GetWindowLongW(Window, GWL_EXSTYLE) | WS_EX_STATICEDGE);
            SetWindowPos(Window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            Seen = Measure(Window);
            CheckBorders("added later", Style, ExStyle, Plain, Seen, Modal ? 0 : Edge ? -1 : 1);
            DestroyWindow(Window);
        }
    }
    DestroyWindow(Parent);
}
