/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     What programs read from the screen while windows are protected from capture
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <win32k.h>
#include <libernt/dwmframe.h>

DBG_DEFAULT_CHANNEL(UserWnd);

/* Another process gets nothing from the picture of a protected window */
static BOOL
UserCaptureForeignWindow(_In_ HDC hdcSrc)
{
    PWND pwnd, pwndRoot;
    BOOL Refused;
    HWND hwnd;

    UserEnterShared();
    hwnd = IntWindowFromDC(hdcSrc);
    pwnd = (hwnd != NULL) ? ValidateHwndNoErr(hwnd) : NULL;
    pwndRoot = (pwnd != NULL) ? UserGetAncestor(pwnd, GA_ROOT) : NULL;
    Refused = pwndRoot != NULL && pwndRoot != UserGetInputDesktopWindow() && pwndRoot->head.pti != NULL &&
              pwndRoot->head.pti->ppi->peProcess != PsGetCurrentProcess() &&
              IntGetWindowDisplayAffinity(pwndRoot) != WDA_NONE;
    UserLeave();
    return Refused;
}

/* The screen area of a top-level window in its shape. The caller deletes it. */
static PREGION
UserCaptureWindowArea(_In_ PWND pwnd)
{
    PREGION prgn = IntSysCreateRectpRgnIndirect(&pwnd->rcWindow), prgnShape;

    if (prgn == NULL || pwnd->hrgnClip == NULL || (pwnd->style & WS_MINIMIZE))
        return prgn;
    prgnShape = REGION_LockRgn(pwnd->hrgnClip);
    if (prgnShape != NULL)
    {
        REGION_bOffsetRgn(prgn, -pwnd->rcWindow.left, -pwnd->rcWindow.top);
        IntGdiCombineRgn(prgn, prgn, prgnShape, RGN_AND);
        REGION_bOffsetRgn(prgn, pwnd->rcWindow.left, pwnd->rcWindow.top);
        REGION_UnlockRgn(prgnShape);
    }
    return prgn;
}

static BOOL
UserCaptureIsProtected(_In_ PWND pwnd)
{
    return (pwnd->style & WS_VISIBLE) && IntGetWindowDisplayAffinity(pwnd) != WDA_NONE && !IntIsWindowCloaked(pwnd) &&
           !IntLayeredHasNoContent(pwnd);
}

/* Where protected windows are on the screen, or NULL. A window above can be partly transparent, so it does not count as cover.
 * Fills the list of the windows that a capture leaves out. */
static PREGION
UserCaptureProtectedRegion(
    _Out_writes_(DWM_MAX_LENS_WINDOWS) PULONGLONG LeftOut,
    _Out_ PULONG LeftOutCount)
{
    PREGION prgnProtected = NULL, prgn;
    PWND pwndDesktop, pwnd;

    ASSERT(UserIsEntered());
    *LeftOutCount = 0;
    pwndDesktop = UserGetInputDesktopWindow();
    for (pwnd = pwndDesktop ? pwndDesktop->spwndChild : NULL; pwnd != NULL; pwnd = pwnd->spwndNext)
    {
        if (!UserCaptureIsProtected(pwnd))
            continue;
        prgn = UserCaptureWindowArea(pwnd);
        if (prgn == NULL)
            continue;
        if (IntGetWindowDisplayAffinity(pwnd) == WDA_EXCLUDEFROMCAPTURE)
        {
            if (*LeftOutCount < DWM_MAX_LENS_WINDOWS)
                LeftOut[*LeftOutCount] = (ULONG_PTR)UserHMGetHandle(pwnd);
            ++*LeftOutCount;
        }
        if (prgnProtected == NULL)
        {
            prgnProtected = prgn;
            continue;
        }
        IntGdiCombineRgn(prgnProtected, prgnProtected, prgn, RGN_OR);
        REGION_Delete(prgn);
    }
    if (prgnProtected != NULL)
        IntMagnifyRegion(prgnProtected);
    return prgnProtected;
}

/* Whether a protected window shows in a part of the desktop */
static BOOL
UserCaptureShowsProtected(_In_ const RECTL *Part)
{
    PWND pwndDesktop, pwnd, pwndAbove;
    PREGION prgn, prgnAbove;
    BOOL Shows = FALSE;

    ASSERT(UserIsEntered());
    pwndDesktop = UserGetInputDesktopWindow();
    for (pwnd = pwndDesktop ? pwndDesktop->spwndChild : NULL; pwnd != NULL && !Shows; pwnd = pwnd->spwndNext)
    {
        if (!UserCaptureIsProtected(pwnd) || (prgn = UserCaptureWindowArea(pwnd)) == NULL)
            continue;
        for (pwndAbove = pwndDesktop->spwndChild; pwndAbove != pwnd; pwndAbove = pwndAbove->spwndNext)
        {
            ASSERT(pwndAbove != NULL);
            if (!(pwndAbove->style & WS_VISIBLE) || (pwndAbove->ExStyle & (WS_EX_LAYERED | WS_EX_TRANSPARENT)) ||
                IntIsWindowCloaked(pwndAbove) || IntCompositionEffectiveBackdropType(pwndAbove) != 0)
            {
                continue;
            }
            prgnAbove = UserCaptureWindowArea(pwndAbove);
            if (prgnAbove == NULL)
                continue;
            IntGdiCombineRgn(prgn, prgn, prgnAbove, RGN_DIFF);
            REGION_Delete(prgnAbove);
        }
        Shows = REGION_RectInRegion(prgn, Part);
        REGION_Delete(prgn);
    }
    return Shows;
}

/* STATUS_NOT_FOUND when no protected window shows in the rectangle */
NTSTATUS
UserCaptureProtectedCall(_In_ PVOID Buffer)
{
    RECTL Part;

    ASSERT(UserIsEntered());
    _SEH2_TRY
    {
        ProbeForRead(Buffer, sizeof(Part), sizeof(LONG));
        Part = *(const RECTL *)Buffer;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        _SEH2_YIELD(return _SEH2_GetExceptionCode());
    }
    _SEH2_END;
    return UserCaptureShowsProtected(&Part) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
}

/* The part of the surface that a read touches, with a margin for the rounding of stretched reads */
static BOOL
UserCaptureSourceRect(
    _In_ PDC pdc,
    _In_ INT x,
    _In_ INT y,
    _In_ INT cx,
    _In_ INT cy,
    _Out_ PRECTL Source)
{
    const SIZEL *Size = &pdc->dclevel.pSurface->SurfObj.sizlBitmap;
    const RECTL Surface = {0, 0, Size->cx, Size->cy};
    POINTL Corners[4];
    ULONG Index;

    Corners[0].x = Corners[3].x = x;
    Corners[1].x = Corners[2].x = x + cx;
    Corners[0].y = Corners[1].y = y;
    Corners[2].y = Corners[3].y = y + cy;
    IntLPtoDP(pdc, Corners, RTL_NUMBER_OF(Corners));
    Source->left = Source->top = MAXLONG;
    Source->right = Source->bottom = -MAXLONG;
    for (Index = 0; Index < RTL_NUMBER_OF(Corners); ++Index)
    {
        LONG Left = max(-MAXLONG / 4, min(MAXLONG / 4, Corners[Index].x)) + pdc->ptlDCOrig.x;
        LONG Top = max(-MAXLONG / 4, min(MAXLONG / 4, Corners[Index].y)) + pdc->ptlDCOrig.y;

        Source->left = min(Source->left, Left - 1);
        Source->top = min(Source->top, Top - 1);
        Source->right = max(Source->right, Left + 2);
        Source->bottom = max(Source->bottom, Top + 2);
    }
    return RECTL_bIntersectRect(Source, Source, &Surface);
}

/* A memory DC that stands in for a DC of the screen: it takes the same coordinates, but holds only one part */
static HDC
UserCaptureCreateDC(
    _In_ HDC hdcSrc,
    _In_ const RECTL *Source,
    _In_ const ULONG *Pixels)
{
    LONG Width = Source->right - Source->left, Height = Source->bottom - Source->top, Row;
    HBITMAP hbm = NtGdiCreateBitmap(Width, Height, 1, 32, NULL);
    HDC hdc = NtGdiCreateCompatibleDC(hdcSrc);
    PGDIOBJ apObj[2];
    HDC ahDC[2];
    PSURFACE psurf;
    PDC pdc, pdcSrc;
    SIZEL Size;

    ASSERT(Width > 0);
    ASSERT(Height > 0);
    psurf = hbm != NULL ? SURFACE_ShareLockSurface(hbm) : NULL;
    if (psurf == NULL || hdc == NULL)
        goto Failed;
    ASSERT(psurf->SurfObj.iBitmapFormat == BMF_32BPP);
    for (Row = 0; Row < Height; ++Row)
        RtlCopyMemory((PUCHAR)psurf->SurfObj.pvScan0 + Row * psurf->SurfObj.lDelta, Pixels + (SIZE_T)Row * Width, (SIZE_T)Width * sizeof(ULONG));
    SURFACE_ShareUnlockSurface(psurf);
    psurf = NULL;
    if (NtGdiSelectBitmap(hdc, hbm) == NULL)
        goto Failed;

    ahDC[0] = hdc;
    ahDC[1] = hdcSrc;
    if (!GDIOBJ_bLockMultipleObjects(2, (HGDIOBJ *)ahDC, apObj, GDIObjType_DC_TYPE))
    {
        NtGdiSelectBitmap(hdc, StockObjects[DEFAULT_BITMAP]);
        goto Failed;
    }
    pdc = apObj[0];
    pdcSrc = apObj[1];
    Size = pdc->dclevel.sizl;
    DC_vCopyState(pdcSrc, pdc, TRUE);
    pdc->dclevel.sizl = Size;
    pdc->ptlDCOrig.x = pdcSrc->ptlDCOrig.x - Source->left;
    pdc->ptlDCOrig.y = pdcSrc->ptlDCOrig.y - Source->top;
    DC_vSetBrushOrigin(pdc, pdc->pdcattr->ptlBrushOrigin.x, pdc->pdcattr->ptlBrushOrigin.y);
    REGION_SetRectRgn(pdc->prgnVis, -pdc->ptlDCOrig.x, -pdc->ptlDCOrig.y, Width - pdc->ptlDCOrig.x,
                      Height - pdc->ptlDCOrig.y);
    pdc->fs |= DC_DIRTY_RAO;
    GDIOBJ_vUnlockObject(&pdcSrc->BaseObject);
    GDIOBJ_vUnlockObject(&pdc->BaseObject);
    return hdc;

Failed:
    if (psurf != NULL)
        SURFACE_ShareUnlockSurface(psurf);
    if (hdc != NULL)
        IntGdiDeleteDC(hdc, FALSE);
    if (hbm != NULL)
        GreDeleteObject(hbm);
    return NULL;
}

/* The compositor's picture of the screen without the windows that are left out of captures, the other protected ones black.
 * Without one, the caller has to black out the region it gets. */
HDC
UserCaptureScreen(
    _In_ HDC hdcSrc,
    _In_ INT x,
    _In_ INT y,
    _In_ INT cx,
    _In_ INT cy,
    _Outptr_result_maybenull_ PREGION *Protected)
{
    ULONGLONG LeftOut[DWM_MAX_LENS_WINDOWS];
    ULONG LeftOutCount;
    PULONG Pixels = NULL;
    RECTL Source;
    HDC hdc = NULL;
    PDC pdc;

    ASSERT(UserIsEnteredExclusive());
    *Protected = UserCaptureProtectedRegion(LeftOut, &LeftOutCount);
    if (*Protected == NULL)
        return NULL;
    pdc = DC_LockDc(hdcSrc);
    if (pdc == NULL)
        return NULL;
    if (!UserCaptureSourceRect(pdc, x, y, cx, cy, &Source))
        RECTL_vSetEmptyRect(&Source);
    DC_UnlockDc(pdc);
    if (RECTL_bIsEmptyRect(&Source) || !REGION_RectInRegion(*Protected, &Source))
    {
        REGION_Delete(*Protected);
        *Protected = NULL;
        return NULL;
    }
    /* TODO: a picture of the magnified desktop; the windows that captures leave out read black there */
    if (IntMagnifyIsActive() || LeftOutCount > DWM_MAX_LENS_WINDOWS)
        return NULL;
    if (NT_SUCCESS(IntLensRead(&Source, LeftOutCount, LeftOut, &Pixels)) && Pixels != NULL)
    {
        hdc = UserCaptureCreateDC(hdcSrc, &Source, Pixels);
        IntLensFree(Pixels);
    }
    if (hdc == NULL)
    {
        WARN("No picture of the screen without its protected windows\n");
        return NULL;
    }
    REGION_Delete(*Protected);
    *Protected = NULL;
    return hdc;
}

/* Every read from a DC by a program begins here. FALSE refuses it. A picture replaces the source until UserCaptureEnd. */
BOOL
FASTCALL
UserCaptureBegin(
    _In_opt_ HDC hdcSrc,
    _In_ INT x,
    _In_ INT y,
    _In_ INT cx,
    _In_ INT cy,
    _Out_ HDC *Picture,
    _Outptr_result_maybenull_ PREGION *Protected)
{
    PWND pwndDesktop, pwnd;
    BOOL Direct, Screen, Any = FALSE;
    PDC pdc;

    *Picture = NULL;
    *Protected = NULL;
    if (hdcSrc == NULL || ExGetPreviousMode() != UserMode || UserIsEntered() || IntCompositionIsAttachedProcess())
        return TRUE;
    pdc = DC_LockDc(hdcSrc);
    if (pdc == NULL)
        return TRUE;
    Direct = pdc->dctype == DCTYPE_DIRECT;
    Screen = Direct && pdc->ppdev != NULL && pdc->dclevel.pSurface != NULL && pdc->dclevel.pSurface == pdc->ppdev->pSurface;
    DC_UnlockDc(pdc);
    if (!Direct)
        return TRUE;
    if (!Screen)
        return !UserCaptureForeignWindow(hdcSrc);
    if (IntCompositionScreenHidden(hdcSrc))
        return FALSE;

    UserEnterShared();
    pwndDesktop = UserGetInputDesktopWindow();
    for (pwnd = pwndDesktop ? pwndDesktop->spwndChild : NULL; pwnd != NULL && !Any; pwnd = pwnd->spwndNext)
        Any = (pwnd->style & WS_VISIBLE) && IntGetWindowDisplayAffinity(pwnd) != WDA_NONE;
    UserLeave();
    if (!Any)
        return TRUE;

    UserEnterExclusive();
    *Picture = UserCaptureScreen(hdcSrc, x, y, cx, cy, Protected);
    UserLeave();
    return TRUE;
}

VOID
FASTCALL
UserCaptureEnd(_In_ HDC Picture)
{
    HBITMAP hbm;

    ASSERT(Picture != NULL);
    hbm = NtGdiSelectBitmap(Picture, StockObjects[DEFAULT_BITMAP]);
    IntGdiDeleteDC(Picture, FALSE);
    if (hbm != NULL)
        GreDeleteObject(hbm);
}
