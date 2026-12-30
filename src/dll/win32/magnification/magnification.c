/*
 * PROJECT:     LiberNT Magnification API
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Magnifier window class and magnification state
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

#define WIN32_NO_STATUS
#include <windows.h>
#include <ndk/rtlfuncs.h>
#include <magnification.h>
#include <libernt/dwmframe.h>

DWORD_PTR NTAPI NtUserCallOneParam(DWORD_PTR Param, DWORD Routine);

/* The compositor also leaves out the window of the lens */
#define MAG_MAX_FILTERS (DWM_MAX_LENS_WINDOWS - 1)

typedef struct _MAG_WINDOW
{
    RECT Source;
    MAGTRANSFORM Transform;
    MAGCOLOREFFECT ColorEffect;
    BOOL HasColorEffect;
    DWORD FilterMode;
    int FilterCount;
    HWND *FilterList;
    MagImageScalingCallback ScalingCallback;
    BOOL Smooth;
    ULONG *Picture;
    LONG PictureWidth;
    LONG PictureHeight;
} MAG_WINDOW, *PMAG_WINDOW;

/* GUID_WICPixelFormat32bppRGBA */
static const GUID MagPixelFormat = {0xf5c7ad2d, 0x6a8d, 0x43dd, {0xa7, 0xa8, 0xa2, 0x99, 0x35, 0x26, 0x1a, 0xe9}};
static HINSTANCE MagInstance;
static CRITICAL_SECTION MagLock;
static LONG MagInitCount;
static ATOM MagClassAtom;
static DWM_MAGNIFICATION MagScreen;

static VOID
MagIdentityTransform(
    _Out_ PMAGTRANSFORM Transform)
{
    ZeroMemory(Transform, sizeof(*Transform));
    Transform->v[0][0] = Transform->v[1][1] = Transform->v[2][2] = 1.0f;
}

static VOID
MagIdentityColorEffect(
    _Out_ PMAGCOLOREFFECT Effect)
{
    int i;

    ZeroMemory(Effect, sizeof(*Effect));
    for (i = 0; i < 5; i++)
        Effect->transform[i][i] = 1.0f;
}

static BOOL
MagIsIdentityColorEffect(
    _In_ const MAGCOLOREFFECT *Effect)
{
    MAGCOLOREFFECT Identity;

    MagIdentityColorEffect(&Identity);
    return memcmp(&Identity, Effect, sizeof(Identity)) == 0;
}

static PMAG_WINDOW
MagGetWindow(
    _In_ HWND hwnd)
{
    DWORD ProcessId = 0;

    if (!MagClassAtom || !IsWindow(hwnd) || GetClassWord(hwnd, GCW_ATOM) != MagClassAtom)
        return NULL;

    GetWindowThreadProcessId(hwnd, &ProcessId);
    if (ProcessId != GetCurrentProcessId())
        return NULL;

    return (PMAG_WINDOW)GetWindowLongPtrW(hwnd, 0);
}

static BYTE
MagClampChannel(
    _In_ float Value)
{
    if (Value <= 0.0f)
        return 0;
    if (Value >= 1.0f)
        return 255;
    return (BYTE)(Value * 255.0f + 0.5f);
}

static VOID
MagApplyColorEffect(
    _Inout_ PDWORD Pixels,
    _In_ SIZE_T Count,
    _In_ const MAGCOLOREFFECT *Effect,
    _In_ BOOL ApplyEffect,
    _In_ BOOL Invert)
{
    SIZE_T i;
    int Column;

    for (i = 0; i < Count; i++)
    {
        float In[5], Out[4];
        DWORD Pixel = Pixels[i];

        In[0] = (float)((Pixel >> 16) & 0xFF) / 255.0f;
        In[1] = (float)((Pixel >> 8) & 0xFF) / 255.0f;
        In[2] = (float)(Pixel & 0xFF) / 255.0f;
        In[3] = 1.0f;
        In[4] = 1.0f;

        for (Column = 0; Column < 4; Column++)
        {
            Out[Column] = ApplyEffect ? In[0] * Effect->transform[0][Column] +
                                        In[1] * Effect->transform[1][Column] +
                                        In[2] * Effect->transform[2][Column] +
                                        In[3] * Effect->transform[3][Column] +
                                        In[4] * Effect->transform[4][Column]
                                      : In[Column];
            if (Invert && Column < 3)
                Out[Column] = 1.0f - Out[Column];
        }

        Pixels[i] = ((DWORD)MagClampChannel(Out[0]) << 16) |
                    ((DWORD)MagClampChannel(Out[1]) << 8) |
                    (DWORD)MagClampChannel(Out[2]);
    }
}

static VOID
MagDrawCursor(
    _In_ HDC hdc,
    _In_ const RECT *Source,
    _In_ float ScaleX,
    _In_ float ScaleY)
{
    CURSORINFO Cursor;
    ICONINFO Icon;
    int X, Y;

    Cursor.cbSize = sizeof(Cursor);
    if (!GetCursorInfo(&Cursor) || !(Cursor.flags & CURSOR_SHOWING) || !Cursor.hCursor)
        return;
    if (!GetIconInfo(Cursor.hCursor, &Icon))
        return;

    X = (int)((Cursor.ptScreenPos.x - Source->left - (LONG)Icon.xHotspot) * ScaleX);
    Y = (int)((Cursor.ptScreenPos.y - Source->top - (LONG)Icon.yHotspot) * ScaleY);
    DrawIconEx(hdc, X, Y, Cursor.hCursor,
               (int)(GetSystemMetrics(SM_CXCURSOR) * ScaleX),
               (int)(GetSystemMetrics(SM_CYCURSOR) * ScaleY),
               0, NULL, DI_NORMAL);

    if (Icon.hbmMask)
        DeleteObject(Icon.hbmMask);
    if (Icon.hbmColor)
        DeleteObject(Icon.hbmColor);
}

static BOOL
MagScreenCopy(
    _In_ const RECT *Area,
    _Out_ ULONG *Pixels)
{
    LONG Width = Area->right - Area->left, Height = Area->bottom - Area->top;
    BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER)}};
    HGDIOBJ OldBitmap;
    HBITMAP Bitmap;
    ULONG *Bits;
    HDC Screen, Memory;
    BOOL Result = FALSE;

    Info.bmiHeader.biWidth = Width;
    Info.bmiHeader.biHeight = -Height;
    Info.bmiHeader.biPlanes = 1;
    Info.bmiHeader.biBitCount = 32;
    Screen = GetDC(NULL);
    Memory = CreateCompatibleDC(Screen);
    Bitmap = CreateDIBSection(Screen, &Info, DIB_RGB_COLORS, (void **)&Bits, NULL, 0);
    if (Memory && Bitmap)
    {
        OldBitmap = SelectObject(Memory, Bitmap);
        Result = BitBlt(Memory, 0, 0, Width, Height, Screen, Area->left, Area->top, SRCCOPY);
        GdiFlush();
        CopyMemory(Pixels, Bits, (SIZE_T)Width * Height * sizeof(ULONG));
        SelectObject(Memory, OldBitmap);
    }
    if (Bitmap)
        DeleteObject(Bitmap);
    if (Memory)
        DeleteDC(Memory);
    ReleaseDC(NULL, Screen);
    return Result;
}

/* The compositor draws the desktop without the lens and the windows it filters */
static BOOL
MagCapture(
    _In_ HWND hwnd,
    _In_ const MAG_WINDOW *Mag,
    _In_ const RECT *Area,
    _Out_ ULONG *Pixels)
{
    DWM_MAGNIFY_REQUEST Request = {0};
    int i;

    Request.StructSize = sizeof(Request);
    Request.Action = DWM_MAGNIFY_CAPTURE;
    Request.Source.left = Area->left;
    Request.Source.top = Area->top;
    Request.Source.right = Area->right;
    Request.Source.bottom = Area->bottom;
    Request.Pitch = (Area->right - Area->left) * sizeof(ULONG);
    Request.Pixels = (ULONGLONG)(ULONG_PTR)Pixels;
    Request.Windows[Request.WindowCount++] = (ULONGLONG)(ULONG_PTR)GetAncestor(hwnd, GA_ROOT);
    /* Windows 11 leaves the windows of a MW_FILTERMODE_INCLUDE list out as well */
    for (i = 0; i < Mag->FilterCount && Request.WindowCount < DWM_MAX_LENS_WINDOWS; i++)
        Request.Windows[Request.WindowCount++] = (ULONGLONG)(ULONG_PTR)Mag->FilterList[i];
    if ((LONG)NtUserCallOneParam((DWORD_PTR)&Request, DWM_ROUTINE_MAGNIFY) == 0)
        return TRUE;
    return MagScreenCopy(Area, Pixels);
}

static LONG
MagFloor(
    _In_ float Value)
{
    LONG Whole;

    if (Value > 1e8f)
        return 100000000;
    if (Value < -1e8f)
        return -100000000;
    Whole = (LONG)Value;
    return Whole > Value ? Whole - 1 : Whole;
}

static ULONG
MagPixel(
    _In_ const ULONG *Pixels,
    _In_ const RECT *Area,
    _In_ LONG x,
    _In_ LONG y)
{
    if (x < Area->left || y < Area->top || x >= Area->right || y >= Area->bottom)
        return 0xff000000;
    return Pixels[(SIZE_T)(y - Area->top) * (Area->right - Area->left) + (x - Area->left)] | 0xff000000;
}

static ULONG
MagMix(
    _In_ ULONG A,
    _In_ ULONG B,
    _In_ float Part)
{
    ULONG Result = 0xff000000;
    int Shift;

    for (Shift = 0; Shift < 24; Shift += 8)
    {
        float From = (float)((A >> Shift) & 0xff), To = (float)((B >> Shift) & 0xff);
        Result |= (ULONG)(From + (To - From) * Part + 0.5f) << Shift;
    }
    return Result;
}

/* Takes a new picture. Without a scale in both directions the lens keeps the one it has. */
static BOOL
MagUpdatePicture(
    _In_ HWND hwnd,
    _Inout_ PMAG_WINDOW Mag)
{
    float ScaleX = Mag->Transform.v[0][0], ScaleY = Mag->Transform.v[1][1];
    float ShiftX = Mag->Transform.v[0][2], ShiftY = Mag->Transform.v[1][2];
    LONG Width, Height, Left, Right, x, y;
    RECT Client, Area, Desktop;
    ULONG *Pixels, *Picture;

    if (IsRectEmpty(&Mag->Source) && Mag->Source.left == 0 && Mag->Source.top == 0)
        return FALSE;
    GetClientRect(hwnd, &Client);
    Width = Client.right;
    Height = Client.bottom;
    if (Width <= 0 || Height <= 0 || ScaleX == 0.0f || ScaleY == 0.0f)
        return Mag->Picture != NULL;
    Picture = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)Width * Height * sizeof(ULONG));
    if (!Picture)
        return Mag->Picture != NULL;

    Left = MagFloor((0.5f - ShiftX) / ScaleX);
    Right = MagFloor((Width - 0.5f - ShiftX) / ScaleX);
    Area.left = Mag->Source.left + min(Left, Right) - 1;
    Area.right = Mag->Source.left + max(Left, Right) + 2;
    Left = MagFloor((0.5f - ShiftY) / ScaleY);
    Right = MagFloor((Height - 0.5f - ShiftY) / ScaleY);
    Area.top = Mag->Source.top + min(Left, Right) - 1;
    Area.bottom = Mag->Source.top + max(Left, Right) + 2;
    Desktop.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    Desktop.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    Desktop.right = Desktop.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    Desktop.bottom = Desktop.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);

    Pixels = NULL;
    if (IntersectRect(&Area, &Area, &Desktop))
    {
        Pixels = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                           (SIZE_T)(Area.right - Area.left) * (Area.bottom - Area.top) * sizeof(ULONG));
        if (!Pixels || !MagCapture(hwnd, Mag, &Area, Pixels))
        {
            HeapFree(GetProcessHeap(), 0, Pixels);
            HeapFree(GetProcessHeap(), 0, Picture);
            return Mag->Picture != NULL;
        }
    }

    for (y = 0; y < Height; y++)
    {
        float SourceY = (y + 0.5f - ShiftY) / ScaleY;

        for (x = 0; x < Width; x++)
        {
            float SourceX = (x + 0.5f - ShiftX) / ScaleX;
            LONG PointX = Mag->Source.left + MagFloor(SourceX), PointY = Mag->Source.top + MagFloor(SourceY);
            ULONG Color = MagPixel(Pixels, &Area, PointX, PointY);

            if (Mag->Smooth && PointX >= Desktop.left && PointX < Desktop.right &&
                PointY >= Desktop.top && PointY < Desktop.bottom)
            {
                LONG BaseX = MagFloor(SourceX - 0.5f), BaseY = MagFloor(SourceY - 0.5f);
                float PartX = SourceX - 0.5f - BaseX, PartY = SourceY - 0.5f - BaseY;
                LONG x0 = max(Mag->Source.left + BaseX, Area.left), x1 = min(Mag->Source.left + BaseX + 1, Area.right - 1);
                LONG y0 = max(Mag->Source.top + BaseY, Area.top), y1 = min(Mag->Source.top + BaseY + 1, Area.bottom - 1);

                Color = MagMix(MagMix(MagPixel(Pixels, &Area, x0, y0), MagPixel(Pixels, &Area, x1, y0), PartX),
                               MagMix(MagPixel(Pixels, &Area, x0, y1), MagPixel(Pixels, &Area, x1, y1), PartX), PartY);
            }
            Picture[(SIZE_T)y * Width + x] = Color;
        }
    }
    HeapFree(GetProcessHeap(), 0, Pixels);
    HeapFree(GetProcessHeap(), 0, Mag->Picture);
    Mag->Picture = Picture;
    Mag->PictureWidth = Width;
    Mag->PictureHeight = Height;
    return TRUE;
}

static VOID
MagCallScaling(
    _In_ HWND hwnd,
    _Inout_ PMAG_WINDOW Mag,
    _Out_ ULONG *Bits)
{
    MAGIMAGEHEADER Header = {0};
    RECT Whole = {0, 0, Mag->PictureWidth, Mag->PictureHeight};
    HRGN Dirty = CreateRectRgnIndirect(&Whole);

    Header.width = Mag->PictureWidth;
    Header.height = Mag->PictureHeight;
    Header.format = MagPixelFormat;
    Header.stride = Header.width * sizeof(ULONG);
    Header.cbSize = (SIZE_T)Header.stride * Header.height;
    Mag->ScalingCallback(hwnd, Mag->Picture, Header, Bits, Header, Whole, Whole, Dirty);
    DeleteObject(Dirty);
}

static VOID
MagPaint(
    _In_ HWND hwnd,
    _Inout_ PMAG_WINDOW Mag,
    _In_ BOOL Capture)
{
    BITMAPINFO Info = {{sizeof(BITMAPINFOHEADER)}};
    HBITMAP Bitmap = NULL, OldBitmap;
    HDC hdc = GetDC(hwnd), Memory = NULL;
    ULONG *Bits;
    LONG Style;
    RECT Client;

    if (!hdc)
        return;
    GetClientRect(hwnd, &Client);
    if (Capture && !MagUpdatePicture(hwnd, Mag))
        goto Done;
    if (!Mag->Picture)
        goto Done;

    Info.bmiHeader.biWidth = Mag->PictureWidth;
    Info.bmiHeader.biHeight = -Mag->PictureHeight;
    Info.bmiHeader.biPlanes = 1;
    Info.bmiHeader.biBitCount = 32;
    Bitmap = CreateDIBSection(hdc, &Info, DIB_RGB_COLORS, (void **)&Bits, NULL, 0);
    Memory = CreateCompatibleDC(hdc);
    if (!Bitmap || !Memory)
        goto Done;
    CopyMemory(Bits, Mag->Picture, (SIZE_T)Mag->PictureWidth * Mag->PictureHeight * sizeof(ULONG));
    if (Mag->ScalingCallback)
        MagCallScaling(hwnd, Mag, Bits);

    Style = GetWindowLongW(hwnd, GWL_STYLE);
    if (Mag->HasColorEffect || (Style & MS_INVERTCOLORS))
    {
        MagApplyColorEffect(Bits, (SIZE_T)Mag->PictureWidth * Mag->PictureHeight, &Mag->ColorEffect,
                            Mag->HasColorEffect, (Style & MS_INVERTCOLORS) != 0);
    }
    OldBitmap = SelectObject(Memory, Bitmap);
    if ((Style & MS_SHOWMAGNIFIEDCURSOR) && Mag->Transform.v[0][0] > 0.0f && Mag->Transform.v[1][1] > 0.0f)
        MagDrawCursor(Memory, &Mag->Source, Mag->Transform.v[0][0], Mag->Transform.v[1][1]);
    BitBlt(hdc, 0, 0, Mag->PictureWidth, Mag->PictureHeight, Memory, 0, 0, SRCCOPY);
    SelectObject(Memory, OldBitmap);
    ExcludeClipRect(hdc, 0, 0, Mag->PictureWidth, Mag->PictureHeight);

Done:
    FillRect(hdc, &Client, GetSysColorBrush(COLOR_BTNFACE));
    if (Memory)
        DeleteDC(Memory);
    if (Bitmap)
        DeleteObject(Bitmap);
    ReleaseDC(hwnd, hdc);
}

static LRESULT CALLBACK
MagWindowProc(
    _In_ HWND hwnd,
    _In_ UINT Message,
    _In_ WPARAM wParam,
    _In_ LPARAM lParam)
{
    PMAG_WINDOW Mag = (PMAG_WINDOW)GetWindowLongPtrW(hwnd, 0);

    switch (Message)
    {
        case WM_NCCREATE:
            Mag = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Mag));
            if (!Mag)
                return FALSE;
            MagIdentityTransform(&Mag->Transform);
            MagIdentityColorEffect(&Mag->ColorEffect);
            Mag->FilterMode = MW_FILTERMODE_EXCLUDE;
            SetWindowLongPtrW(hwnd, 0, (LONG_PTR)Mag);
            break;

        case WM_NCDESTROY:
            if (Mag)
            {
                SetWindowLongPtrW(hwnd, 0, 0);
                HeapFree(GetProcessHeap(), 0, Mag->Picture);
                HeapFree(GetProcessHeap(), 0, Mag->FilterList);
                HeapFree(GetProcessHeap(), 0, Mag);
            }
            break;

        case WM_ERASEBKGND:
            return TRUE;

        case WM_PAINT:
            if (Mag)
            {
                ValidateRect(hwnd, NULL);
                MagPaint(hwnd, Mag, TRUE);
                return 0;
            }
            break;
    }

    return DefWindowProcW(hwnd, Message, wParam, lParam);
}

static VOID
MagDefaultScreen(
    _Out_ DWM_MAGNIFICATION *Screen)
{
    MAGCOLOREFFECT Identity;

    C_ASSERT(sizeof(Screen->Effect) == sizeof(MAGCOLOREFFECT));
    ZeroMemory(Screen, sizeof(*Screen));
    MagIdentityColorEffect(&Identity);
    CopyMemory(Screen->Effect, &Identity, sizeof(Identity));
    Screen->Level = DWM_MAGNIFY_LEVEL_ONE;
}

BOOL WINAPI
MagInitialize(void)
{
    WNDCLASSEXW Class;
    BOOL Result = TRUE;

    EnterCriticalSection(&MagLock);
    if (MagInitCount == 0)
    {
        ZeroMemory(&Class, sizeof(Class));
        Class.cbSize = sizeof(Class);
        Class.style = CS_GLOBALCLASS | CS_HREDRAW | CS_VREDRAW;
        Class.lpfnWndProc = MagWindowProc;
        Class.cbWndExtra = sizeof(LONG_PTR);
        Class.hInstance = MagInstance;
        Class.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        Class.lpszClassName = WC_MAGNIFIERW;
        MagClassAtom = RegisterClassExW(&Class);
        MagDefaultScreen(&MagScreen);
        Result = MagClassAtom != 0;
    }
    if (Result)
        MagInitCount++;
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
MagUninitialize(void)
{
    EnterCriticalSection(&MagLock);
    if (MagInitCount > 0 && --MagInitCount == 0)
    {
        DWM_MAGNIFY_REQUEST Request = {0};

        Request.StructSize = sizeof(Request);
        Request.Action = DWM_MAGNIFY_RESET;
        NtUserCallOneParam((DWORD_PTR)&Request, DWM_ROUTINE_MAGNIFY);
        UnregisterClassW(WC_MAGNIFIERW, MagInstance);
        MagClassAtom = 0;
    }
    LeaveCriticalSection(&MagLock);
    return TRUE;
}

BOOL WINAPI
MagSetWindowSource(
    HWND hwnd,
    RECT rect)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;

    Mag->Source = rect;
    MagPaint(hwnd, Mag, TRUE);
    return TRUE;
}

BOOL WINAPI
MagGetWindowSource(
    HWND hwnd,
    RECT *pRect)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;
    if (!pRect)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    *pRect = Mag->Source;
    return TRUE;
}

BOOL WINAPI
MagSetWindowTransform(
    HWND hwnd,
    PMAGTRANSFORM pTransform)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;
    if (!pTransform)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Mag->Transform = *pTransform;
    MagPaint(hwnd, Mag, TRUE);
    return TRUE;
}

BOOL WINAPI
MagGetWindowTransform(
    HWND hwnd,
    PMAGTRANSFORM pTransform)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;
    if (!pTransform)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    *pTransform = Mag->Transform;
    return TRUE;
}

BOOL WINAPI
MagSetWindowFilterList(
    HWND hwnd,
    DWORD dwFilterMode,
    int count,
    HWND *pHWND)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);
    HWND *List = NULL;

    if (!Mag)
        return FALSE;
    if (count < 0 || count > MAG_MAX_FILTERS || (count > 0 && !pHWND))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (count > 0)
    {
        List = HeapAlloc(GetProcessHeap(), 0, count * sizeof(HWND));
        if (!List)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return FALSE;
        }
        CopyMemory(List, pHWND, count * sizeof(HWND));
    }

    HeapFree(GetProcessHeap(), 0, Mag->FilterList);
    Mag->FilterList = List;
    Mag->FilterCount = count;
    Mag->FilterMode = dwFilterMode;
    InvalidateRect(hwnd, NULL, FALSE);
    return TRUE;
}

int WINAPI
MagGetWindowFilterList(
    HWND hwnd,
    DWORD *pdwFilterMode,
    int count,
    HWND *pHWND)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return 0;

    if (pdwFilterMode)
        *pdwFilterMode = Mag->FilterMode;
    if (count > 0 && pHWND)
        CopyMemory(pHWND, Mag->FilterList, min(count, Mag->FilterCount) * sizeof(HWND));
    return Mag->FilterCount;
}

BOOL WINAPI
MagSetImageScalingCallback(
    HWND hwnd,
    MagImageScalingCallback callback)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;

    Mag->ScalingCallback = callback;
    return TRUE;
}

MagImageScalingCallback WINAPI
MagGetImageScalingCallback(
    HWND hwnd)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    return Mag ? Mag->ScalingCallback : NULL;
}

BOOL WINAPI
MagSetColorEffect(
    HWND hwnd,
    PMAGCOLOREFFECT pEffect)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;

    if (pEffect)
    {
        Mag->ColorEffect = *pEffect;
        Mag->HasColorEffect = !MagIsIdentityColorEffect(pEffect);
    }
    else
    {
        MagIdentityColorEffect(&Mag->ColorEffect);
        Mag->HasColorEffect = FALSE;
    }

    InvalidateRect(hwnd, NULL, FALSE);
    return TRUE;
}

BOOL WINAPI
MagGetColorEffect(
    HWND hwnd,
    PMAGCOLOREFFECT pEffect)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;
    if (!pEffect)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    *pEffect = Mag->ColorEffect;
    return TRUE;
}

BOOL WINAPI
MagSetLensUseBitmapSmoothing(
    HWND hwnd,
    BOOL fSmooth)
{
    PMAG_WINDOW Mag = MagGetWindow(hwnd);

    if (!Mag)
        return FALSE;
    Mag->Smooth = fSmooth != FALSE;
    return TRUE;
}

/* The caller holds MagLock */
static BOOL
MagApplyScreen(
    _In_ const DWM_MAGNIFICATION *Screen)
{
    DWM_MAGNIFY_REQUEST Request = {0};
    LONG Status;

    if (MagInitCount == 0)
        return FALSE;
    Request.StructSize = sizeof(Request);
    Request.Action = DWM_MAGNIFY_SET;
    Request.Screen = *Screen;
    Status = (LONG)NtUserCallOneParam((DWORD_PTR)&Request, DWM_ROUTINE_MAGNIFY);
    if (Status < 0)
    {
        SetLastError(RtlNtStatusToDosError(Status));
        return FALSE;
    }
    MagScreen = *Screen;
    return TRUE;
}

BOOL WINAPI
MagSetFullscreenTransform(
    float magLevel,
    int xOffset,
    int yOffset)
{
    DWM_MAGNIFICATION Screen;
    BOOL Result;

    if (!(magLevel >= 1.0f && magLevel <= 4096.0f))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    EnterCriticalSection(&MagLock);
    Screen = MagScreen;
    CopyMemory(&Screen.Level, &magLevel, sizeof(magLevel));
    Screen.X = xOffset;
    Screen.Y = yOffset;
    Result = MagApplyScreen(&Screen);
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
MagGetFullscreenTransform(
    float *pMagLevel,
    int *pxOffset,
    int *pyOffset)
{
    BOOL Result;

    if (!pMagLevel || !pxOffset || !pyOffset)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    EnterCriticalSection(&MagLock);
    Result = MagInitCount != 0;
    if (Result)
    {
        CopyMemory(pMagLevel, &MagScreen.Level, sizeof(*pMagLevel));
        *pxOffset = MagScreen.X;
        *pyOffset = MagScreen.Y;
    }
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
MagSetFullscreenUseBitmapSmoothing(
    BOOL fSmooth)
{
    DWM_MAGNIFICATION Screen;
    BOOL Result;

    EnterCriticalSection(&MagLock);
    Screen = MagScreen;
    Screen.Smooth = fSmooth != FALSE;
    Result = MagApplyScreen(&Screen);
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
MagSetFullscreenColorEffect(
    PMAGCOLOREFFECT pEffect)
{
    DWM_MAGNIFICATION Screen;
    BOOL Result;

    if (!pEffect)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    EnterCriticalSection(&MagLock);
    Screen = MagScreen;
    CopyMemory(Screen.Effect, pEffect, sizeof(*pEffect));
    Screen.HasEffect = !MagIsIdentityColorEffect(pEffect);
    Result = MagApplyScreen(&Screen);
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
MagGetFullscreenColorEffect(
    PMAGCOLOREFFECT pEffect)
{
    BOOL Result;

    if (!pEffect)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    EnterCriticalSection(&MagLock);
    Result = MagInitCount != 0;
    if (Result)
        CopyMemory(pEffect, MagScreen.Effect, sizeof(*pEffect));
    LeaveCriticalSection(&MagLock);
    return Result;
}

/* TODO: the input transform for a process with UI access */
BOOL WINAPI
MagSetInputTransform(
    BOOL fEnabled,
    const LPRECT pRectSource,
    const LPRECT pRectDest)
{
    if (!fEnabled)
        return TRUE;

    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

BOOL WINAPI
MagGetInputTransform(
    BOOL *pfEnabled,
    LPRECT pRectSource,
    LPRECT pRectDest)
{
    if (!pfEnabled || !pRectSource || !pRectDest)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    *pfEnabled = FALSE;
    SetRectEmpty(pRectSource);
    SetRectEmpty(pRectDest);
    return TRUE;
}

BOOL WINAPI
MagShowSystemCursor(
    BOOL fShowCursor)
{
    DWM_MAGNIFICATION Screen;
    BOOL Result;

    EnterCriticalSection(&MagLock);
    Screen = MagScreen;
    Screen.HidePointer = !fShowCursor;
    Result = MagApplyScreen(&Screen);
    LeaveCriticalSection(&MagLock);
    return Result;
}

BOOL WINAPI
DllMain(
    HINSTANCE hInstance,
    DWORD Reason,
    LPVOID Reserved)
{
    switch (Reason)
    {
        case DLL_PROCESS_ATTACH:
            MagInstance = hInstance;
            InitializeCriticalSection(&MagLock);
            DisableThreadLibraryCalls(hInstance);
            break;

        case DLL_PROCESS_DETACH:
            if (!Reserved)
                DeleteCriticalSection(&MagLock);
            break;
    }

    return TRUE;
}
