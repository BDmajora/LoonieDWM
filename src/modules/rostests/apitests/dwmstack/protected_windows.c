/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests for what programs read from the screen and from windows that are protected from capture
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <dwmapi.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 2
#endif

#define UNDER  RGB(255, 0, 0)
#define ABOVE  RGB(0, 255, 0)
#define OTHER  RGB(0, 0, 255)
#define BLACK  RGB(0, 0, 0)
#define NOTHING RGB(255, 255, 255)
#define HALF   RGB(127, 128, 0)

#define READ 100
#define SIZE 32

typedef enum { Plain, Opaque, Half, Keyed, NoPicture, Cloaked, Shaped, WithChild, WithPopup, BehindGlass, BehindCloaked } KIND;

static LRESULT CALLBACK
ColorProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_ERASEBKGND)
    {
        HBRUSH Brush = CreateSolidBrush((COLORREF)GetWindowLongPtrW(Window, GWLP_USERDATA));
        RECT Rect;

        GetClientRect(Window, &Rect);
        FillRect((HDC)wParam, &Rect, Brush);
        DeleteObject(Brush);
        return 1;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static HWND
CreateColored(DWORD ExStyle, DWORD Style, HWND Parent, int x, int y, int Size, COLORREF Color)
{
    HWND Window = CreateWindowExW(ExStyle | ((Style & WS_CHILD) ? 0 : WS_EX_TOPMOST | WS_EX_NOACTIVATE), L"ProtectedColor", L"",
                                  Style, x, y, Size, Size, Parent, NULL, NULL, NULL);

    SetWindowLongPtrW(Window, GWLP_USERDATA, (LONG)Color);
    return Window;
}

static void
Settle(void)
{
    MSG Message;
    int i;

    for (i = 0; i < 4; ++i)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
        DwmFlush();
    }
}

static BOOL
Near(COLORREF a, COLORREF b)
{
    return abs(GetRValue(a) - GetRValue(b)) <= 1 && abs(GetGValue(a) - GetGValue(b)) <= 1 &&
           abs(GetBValue(a) - GetBValue(b)) <= 1;
}

static void
CheckRead(const char *Case, const char *Name, HDC Memory, BOOL Ret, BOOL ExpectedRet, COLORREF Expected)
{
    COLORREF Color = GetPixel(Memory, 8, 8);

    ok(Ret == ExpectedRet, "%s, %s: gave %d\n", Case, Name, Ret);
    ok(Near(Color, Expected), "%s, %s: read %06lx, expected %06lx\n", Case, Name, Color, Expected);
    PatBlt(Memory, 0, 0, SIZE, SIZE, WHITENESS);
}

static void
CheckScreen(const char *Case, int x, int y, COLORREF Expected)
{
    static const BLENDFUNCTION Blend = {AC_SRC_OVER, 0, 255, 0};
    static const POINT Corners[3] = {{0, 0}, {SIZE, 0}, {0, SIZE}};
    HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen), Display, Desktop;
    HBITMAP Bitmap = CreateBitmap(SIZE, SIZE, 1, 32, NULL), Mask;
    HGDIOBJ Old = SelectObject(Memory, Bitmap);
    BYTE MaskBits[SIZE * 4];
    COLORREF Color;

    memset(MaskBits, 0xff, sizeof(MaskBits));
    Mask = CreateBitmap(SIZE, SIZE, 1, 1, MaskBits);
    PatBlt(Memory, 0, 0, SIZE, SIZE, WHITENESS);
#define SCREEN_READ(Name, Call) CheckRead(Case, Name, Memory, Call, TRUE, Expected)
    SCREEN_READ("BitBlt", BitBlt(Memory, 0, 0, SIZE, SIZE, Screen, x, y, SRCCOPY));
    SCREEN_READ("BitBlt with CAPTUREBLT", BitBlt(Memory, 0, 0, SIZE, SIZE, Screen, x, y, SRCCOPY | CAPTUREBLT));
    SCREEN_READ("StretchBlt", StretchBlt(Memory, 0, 0, SIZE, SIZE, Screen, x, y, SIZE / 2, SIZE / 2, SRCCOPY));
    SCREEN_READ("AlphaBlend", GdiAlphaBlend(Memory, 0, 0, SIZE, SIZE, Screen, x, y, SIZE, SIZE, Blend));
    SCREEN_READ("TransparentBlt", GdiTransparentBlt(Memory, 0, 0, SIZE, SIZE, Screen, x, y, SIZE, SIZE, 0x123456));
    SCREEN_READ("PlgBlt", PlgBlt(Memory, Corners, Screen, x, y, SIZE, SIZE, NULL, 0, 0));
    SCREEN_READ("MaskBlt", MaskBlt(Memory, 0, 0, SIZE, SIZE, Screen, x, y, Mask, 0, 0, MAKEROP4(SRCCOPY, SRCCOPY)));
    Color = GetPixel(Screen, x + 8, y + 8);
    ok(Near(Color, Expected), "%s, GetPixel: read %06lx, expected %06lx\n", Case, Color, Expected);

    SetViewportOrgEx(Screen, x, y, NULL);
    SCREEN_READ("BitBlt from a moved origin", BitBlt(Memory, 0, 0, SIZE, SIZE, Screen, 0, 0, SRCCOPY));
    Color = GetPixel(Screen, 8, 8);
    ok(Near(Color, Expected), "%s, GetPixel from a moved origin: read %06lx, expected %06lx\n", Case, Color, Expected);
    SetViewportOrgEx(Screen, 0, 0, NULL);

    Display = CreateDCW(L"DISPLAY", NULL, NULL, NULL);
    SCREEN_READ("a display DC", BitBlt(Memory, 0, 0, SIZE, SIZE, Display, x, y, SRCCOPY));
    DeleteDC(Display);
    Desktop = GetWindowDC(GetDesktopWindow());
    SCREEN_READ("the desktop's DC", BitBlt(Memory, 0, 0, SIZE, SIZE, Desktop, x, y, SRCCOPY));
    ReleaseDC(GetDesktopWindow(), Desktop);
#undef SCREEN_READ
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteObject(Mask);
    DeleteDC(Memory);
    ReleaseDC(NULL, Screen);
}

/* The window's own picture, which only its process gets once it is protected */
static void
CheckWindow(const char *Case, HWND Window, BOOL Protected, BOOL Foreign, COLORREF Content)
{
    HDC Screen = GetDC(NULL), Memory = CreateCompatibleDC(Screen), Dc = GetDC(Window);
    HBITMAP Bitmap = CreateBitmap(SIZE, SIZE, 1, 32, NULL);
    HGDIOBJ Old = SelectObject(Memory, Bitmap);
    BOOL Refused = Protected && Foreign;

    PatBlt(Memory, 0, 0, SIZE, SIZE, WHITENESS);
    CheckRead(Case, "BitBlt from the window", Memory, BitBlt(Memory, 0, 0, SIZE, SIZE, Dc, 50, 50, SRCCOPY), !Refused,
              Refused ? NOTHING : Content);
    CheckRead(Case, "PrintWindow", Memory, PrintWindow(Window, Memory, 0), TRUE, Refused ? NOTHING : Content);
    CheckRead(Case, "PrintWindow with full content", Memory, PrintWindow(Window, Memory, PW_RENDERFULLCONTENT), TRUE,
              Protected ? BLACK : Content);
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteDC(Memory);
    ReleaseDC(Window, Dc);
    ReleaseDC(NULL, Screen);
}

static void
RunChild(HWND Window, const char *Case, COLORREF Expected, COLORREF Content, BOOL Protected)
{
    WCHAR Path[MAX_PATH], Command[2 * MAX_PATH];
    STARTUPINFOW Startup = {sizeof(Startup)};
    PROCESS_INFORMATION Info;
    MSG Message;

    GetModuleFileNameW(NULL, Path, ARRAYSIZE(Path));
    wsprintfW(Command, L"\"%s\" protected_windows %08lx %06lx %06lx %d \"%S\"", Path, HandleToUlong(Window), Expected, Content,
              Protected, Case);
    if (!CreateProcessW(Path, Command, NULL, NULL, TRUE, 0, NULL, NULL, &Startup, &Info))
    {
        ok(FALSE, "%s: no other process: %lu\n", Case, GetLastError());
        return;
    }
    while (MsgWaitForMultipleObjects(1, &Info.hProcess, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0)
    {
        while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Message);
    }
    winetest_wait_child_process(Info.hProcess);
    CloseHandle(Info.hThread);
    CloseHandle(Info.hProcess);
}

static const struct
{
    const char *Name;
    KIND Kind;
    DWORD Affinity;
    COLORREF Shown;
    COLORREF Content;
} Cases[] =
{
    {"no affinity", Plain, WDA_NONE, ABOVE, ABOVE},
    {"protected", Plain, WDA_MONITOR, BLACK, ABOVE},
    {"excluded", Plain, WDA_EXCLUDEFROMCAPTURE, UNDER, ABOVE},
    {"layered", Opaque, WDA_NONE, ABOVE, ABOVE},
    {"layered, protected", Opaque, WDA_MONITOR, BLACK, ABOVE},
    {"layered, excluded", Opaque, WDA_EXCLUDEFROMCAPTURE, UNDER, ABOVE},
    {"half transparent", Half, WDA_NONE, HALF, ABOVE},
    {"half transparent, protected", Half, WDA_MONITOR, BLACK, ABOVE},
    {"half transparent, excluded", Half, WDA_EXCLUDEFROMCAPTURE, UNDER, ABOVE},
    {"color key, protected", Keyed, WDA_MONITOR, BLACK, ABOVE},
    {"no picture, protected", NoPicture, WDA_MONITOR, UNDER, CLR_INVALID},
    {"no picture, excluded", NoPicture, WDA_EXCLUDEFROMCAPTURE, UNDER, CLR_INVALID},
    {"cloaked, protected", Cloaked, WDA_MONITOR, UNDER, ABOVE},
    {"window region, protected", Shaped, WDA_MONITOR, UNDER, CLR_INVALID},
    {"child, protected", WithChild, WDA_MONITOR, BLACK, OTHER},
    {"owned popup, protected", WithPopup, WDA_MONITOR, OTHER, ABOVE},
    {"owned popup, excluded", WithPopup, WDA_EXCLUDEFROMCAPTURE, OTHER, ABOVE},
    {"under a half transparent window, protected", BehindGlass, WDA_MONITOR, RGB(0, 0, 128), ABOVE},
    {"under a half transparent window, excluded", BehindGlass, WDA_EXCLUDEFROMCAPTURE, RGB(127, 0, 128), ABOVE},
    {"under a cloaked window, protected", BehindCloaked, WDA_MONITOR, BLACK, ABOVE},
};

START_TEST(protected_windows)
{
    WNDCLASSW WndClass = {0};
    HWND Under, Window, Second;
    DWORD Affinity;
    char **Arguments;
    BOOL Cloak = TRUE;
    ULONG i;

    SetProcessDPIAware();
    if (winetest_get_mainargs(&Arguments) >= 7)
    {
        COLORREF Content = strtoul(Arguments[4], NULL, 16);

        Window = (HWND)LongToHandle((LONG)strtoul(Arguments[2], NULL, 16));
        CheckScreen(Arguments[6], READ, READ, strtoul(Arguments[3], NULL, 16));
        CheckWindow(Arguments[6], Window, atoi(Arguments[5]), TRUE, Content);
        return;
    }

    WndClass.lpfnWndProc = ColorProc;
    WndClass.lpszClassName = L"ProtectedColor";
    RegisterClassW(&WndClass);
    Under = CreateColored(0, WS_POPUP, NULL, 0, 0, 400, UNDER);
    ShowWindow(Under, SW_SHOWNA);
    for (i = 0; i < ARRAYSIZE(Cases); ++i)
    {
        KIND Kind = Cases[i].Kind;

        Second = NULL;
        Window = CreateColored(Kind >= Opaque && Kind <= NoPicture ? WS_EX_LAYERED : 0, WS_POPUP, NULL, 50, 50, 200, ABOVE);
        if (Kind == Opaque || Kind == Half)
            SetLayeredWindowAttributes(Window, 0, Kind == Half ? 128 : 255, LWA_ALPHA);
        if (Kind == Keyed)
            SetLayeredWindowAttributes(Window, ABOVE, 0, LWA_COLORKEY);
        if (Kind == Shaped)
            SetWindowRgn(Window, CreateRectRgn(0, 0, 40, 200), TRUE);
        if (Kind == WithChild)
            Second = CreateColored(0, WS_CHILD | WS_VISIBLE, Window, 0, 0, 200, OTHER);
        ShowWindow(Window, SW_SHOWNA);
        ok(SetWindowDisplayAffinity(Window, Cases[i].Affinity), "%s: affinity: %lu\n", Cases[i].Name, GetLastError());
        if (Kind == Cloaked)
            ok(DwmSetWindowAttribute(Window, DWMWA_CLOAK, &Cloak, sizeof(Cloak)) == S_OK, "cannot cloak\n");
        if (Kind == WithPopup)
        {
            Second = CreateColored(0, WS_POPUP | WS_VISIBLE, Window, 100, 100, 40, OTHER);
            Affinity = 9;
            ok(GetWindowDisplayAffinity(Second, &Affinity) && Affinity == WDA_NONE, "%s: the popup has %lu\n", Cases[i].Name,
               Affinity);
        }
        if (Kind == BehindGlass || Kind == BehindCloaked)
        {
            Second = CreateColored(Kind == BehindGlass ? WS_EX_LAYERED : 0, WS_POPUP, NULL, 0, 0, 400, OTHER);
            if (Kind == BehindGlass)
                SetLayeredWindowAttributes(Second, 0, 128, LWA_ALPHA);
            else
                DwmSetWindowAttribute(Second, DWMWA_CLOAK, &Cloak, sizeof(Cloak));
            ShowWindow(Second, SW_SHOWNA);
        }
        RedrawWindow(Window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        if (Second != NULL)
            RedrawWindow(Second, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        Settle();
        CheckScreen(Cases[i].Name, READ, READ, Cases[i].Shown);
        if (Kind == Shaped)
            CheckScreen("window region, protected, inside", 55, READ, BLACK);
        if (Cases[i].Content != CLR_INVALID)
        {
            CheckWindow(Cases[i].Name, Window, Cases[i].Affinity != WDA_NONE, FALSE, Cases[i].Content);
            RunChild(Window, Cases[i].Name, Cases[i].Shown, Cases[i].Content, Cases[i].Affinity != WDA_NONE);
        }
        if (Second != NULL)
            DestroyWindow(Second);
        DestroyWindow(Window);
        Settle();
    }
    DestroyWindow(Under);
}

/* The picture that the Print Screen key leaves in the clipboard */
static void
CheckSnapshot(const char *Case, COLORREF Expected)
{
    HWND Listener = CreateWindowW(L"static", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, NULL, NULL);
    HBITMAP Bitmap;
    HGDIOBJ Old;
    MSG Message;
    HDC Memory;

    ok(AddClipboardFormatListener(Listener), "%s: no clipboard listener: %lu\n", Case, GetLastError());
    keybd_event(VK_SNAPSHOT, 0, 0, 0);
    keybd_event(VK_SNAPSHOT, 0, KEYEVENTF_KEYUP, 0);
    while (GetMessageW(&Message, NULL, 0, 0) > 0 && Message.message != WM_CLIPBOARDUPDATE)
        DispatchMessageW(&Message);
    ok(OpenClipboard(Listener), "%s: OpenClipboard: %lu\n", Case, GetLastError());
    Bitmap = (HBITMAP)GetClipboardData(CF_BITMAP);
    ok(Bitmap != NULL, "%s: no picture in the clipboard\n", Case);
    Memory = CreateCompatibleDC(NULL);
    Old = SelectObject(Memory, Bitmap);
    ok(Near(GetPixel(Memory, READ + 8, READ + 8), Expected), "%s: Print Screen gave %06lx, expected %06lx\n", Case,
       GetPixel(Memory, READ + 8, READ + 8), Expected);
    SelectObject(Memory, Old);
    DeleteDC(Memory);
    EmptyClipboard();
    CloseClipboard();
    RemoveClipboardFormatListener(Listener);
    DestroyWindow(Listener);
}

START_TEST(protected_snapshot)
{
    static const WCHAR ValueName[] = L"PrintScreenKeyForSnippingEnabled";
    WNDCLASSW WndClass = {0};
    DWORD Old = 0, Off = 0, Size = sizeof(Old);
    HWND Under, Window;
    LSTATUS Had;
    HKEY Key;
    ULONG i;

    SetProcessDPIAware();
    /* Windows 11 gives the key to its Snipping Tool unless this is off */
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", 0, KEY_READ | KEY_WRITE, &Key) != ERROR_SUCCESS)
    {
        skip("no keyboard settings\n");
        return;
    }
    Had = RegQueryValueExW(Key, ValueName, NULL, NULL, (BYTE *)&Old, &Size);
    RegSetValueExW(Key, ValueName, 0, REG_DWORD, (const BYTE *)&Off, sizeof(Off));
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Keyboard", SMTO_ABORTIFHUNG, 1000, NULL);

    WndClass.lpfnWndProc = ColorProc;
    WndClass.lpszClassName = L"ProtectedColor";
    RegisterClassW(&WndClass);
    Under = CreateColored(0, WS_POPUP, NULL, 0, 0, 400, UNDER);
    ShowWindow(Under, SW_SHOWNA);
    for (i = 0; i < 3; ++i)
    {
        Window = CreateColored(0, WS_POPUP, NULL, 50, 50, 200, ABOVE);
        ShowWindow(Window, SW_SHOWNA);
        SetWindowDisplayAffinity(Window, Cases[i].Affinity);
        RedrawWindow(Window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        Settle();
        CheckSnapshot(Cases[i].Name, Cases[i].Shown);
        DestroyWindow(Window);
    }
    DestroyWindow(Under);
    if (Had == ERROR_SUCCESS)
        RegSetValueExW(Key, ValueName, 0, REG_DWORD, (const BYTE *)&Old, sizeof(Old));
    else
        RegDeleteValueW(Key, ValueName);
    RegCloseKey(Key);
}
