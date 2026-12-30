/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Iconic bitmaps of windows, the preview of a window and the colour of the frames
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <win32k.h>
#include <libernt/dwmframe.h>

#define TAG_ICONIC 'cIwD'

#ifndef WM_DWMSENDICONICTHUMBNAIL
#define WM_DWMSENDICONICTHUMBNAIL         0x0323
#define WM_DWMSENDICONICLIVEPREVIEWBITMAP 0x0326
#endif

typedef struct _ICONIC_BITMAP
{
    PULONG Bits;
    LONG Width;
    LONG Height;
    LONG X;
    LONG Y;
    ULONG Flags;
    ULONG Stamp;
} ICONIC_BITMAP, *PICONIC_BITMAP;

/* What a window with DWMWA_HAS_ICONIC_BITMAP supplied for its thumbnails */
typedef struct _ICONIC
{
    LIST_ENTRY Link;
    PWND Wnd;
    ICONIC_BITMAP Bitmap;
    BOOL Stale;     /* shown until the window supplies another one */
    BOOL Requested; /* the window has not answered yet */
} ICONIC, *PICONIC;

/* The global USER lock protects all of it. */
static LIST_ENTRY g_Iconics = {&g_Iconics, &g_Iconics};
static ULONG g_IconicStamp;

static struct
{
    PEPROCESS Process; /* that asked for it, or NULL */
    PWND Wnd;
    ICONIC_BITMAP Bitmap;
    BOOL Requested;
    ULONG Stamp;
} g_Preview;

static DWM_COLORIZATION g_Colorization;
static BOOL g_ColorizationSet;

static ULONG
IntIconicNextStamp(VOID)
{
    if (++g_IconicStamp == 0)
        ++g_IconicStamp;
    return g_IconicStamp;
}

static VOID
IntIconicFreeBitmap(_Inout_ PICONIC_BITMAP Bitmap)
{
    if (Bitmap->Bits != NULL)
        ExFreePoolWithTag(Bitmap->Bits, TAG_ICONIC);
    RtlZeroMemory(Bitmap, sizeof(*Bitmap));
}

static PICONIC
IntIconicFind(_In_ PWND Wnd, _In_ BOOL Create)
{
    PLIST_ENTRY Link;
    PICONIC Iconic;

    ASSERT(UserIsEntered());
    for (Link = g_Iconics.Flink; Link != &g_Iconics; Link = Link->Flink)
    {
        Iconic = CONTAINING_RECORD(Link, ICONIC, Link);
        if (Iconic->Wnd == Wnd)
            return Iconic;
    }
    if (!Create)
        return NULL;
    ASSERT(UserIsEnteredExclusive());
    Iconic = ExAllocatePoolWithTag(PagedPool, sizeof(*Iconic), TAG_ICONIC);
    if (Iconic == NULL)
        return NULL;
    RtlZeroMemory(Iconic, sizeof(*Iconic));
    Iconic->Wnd = Wnd;
    InsertTailList(&g_Iconics, &Iconic->Link);
    return Iconic;
}

static VOID
IntIconicRemove(_In_ PICONIC Iconic)
{
    ASSERT(UserIsEnteredExclusive());
    RemoveEntryList(&Iconic->Link);
    IntIconicFreeBitmap(&Iconic->Bitmap);
    ExFreePoolWithTag(Iconic, TAG_ICONIC);
}

BOOL
IntIconicIsForced(_In_ PWND Wnd)
{
    return UserGetProp(Wnd, AtomDwmForceIconic, FALSE) != NULL;
}

static BOOL
IntIconicSupplies(_In_ PWND Wnd)
{
    return UserGetProp(Wnd, AtomDwmHasIconicBitmap, FALSE) != NULL;
}

/* FALSE when the window supplied no bitmap */
BOOL
IntIconicThumbnailSize(_In_ PWND Wnd, _Out_ PULONG Stamp, _Out_ PSIZEL Size)
{
    PICONIC Iconic = IntIconicFind(Wnd, FALSE);

    if (Iconic == NULL || Iconic->Bitmap.Bits == NULL)
    {
        *Stamp = 0;
        Size->cx = Size->cy = 0;
        return FALSE;
    }
    ASSERT(Iconic->Bitmap.Stamp != 0);
    *Stamp = Iconic->Bitmap.Stamp;
    Size->cx = Iconic->Bitmap.Width;
    Size->cy = Iconic->Bitmap.Height;
    return TRUE;
}

/* Asks the window for its bitmap when a thumbnail needs one */
VOID
IntIconicRequest(_In_ PWND Wnd)
{
    PICONIC Iconic;

    ASSERT(UserIsEnteredExclusive());
    if (!IntIconicSupplies(Wnd) || !IntThumbnailNeedsIconic(Wnd))
        return;
    Iconic = IntIconicFind(Wnd, TRUE);
    if (Iconic == NULL || Iconic->Requested || (Iconic->Bitmap.Bits != NULL && !Iconic->Stale))
        return;
    Iconic->Requested = TRUE;
    UserPostMessage(UserHMGetHandle(Wnd), WM_DWMSENDICONICTHUMBNAIL, 0,
                    MAKELPARAM(DWM_THUMBNAIL_SUBSTITUTE_HEIGHT, DWM_THUMBNAIL_SUBSTITUTE_WIDTH));
}

BOOL
IntPreviewIsActive(VOID)
{
    ASSERT(UserIsEntered());
    return g_Preview.Process != NULL;
}

BOOL
IntPreviewIsOf(_In_ PWND Wnd)
{
    ASSERT(UserIsEntered());
    ASSERT(Wnd != NULL);
    return g_Preview.Process != NULL && g_Preview.Wnd == Wnd;
}

static BOOL
IntPreviewIsIconic(VOID)
{
    RECTL Bounds;

    return g_Preview.Process != NULL && g_Preview.Wnd != NULL &&
           (IntIconicIsForced(g_Preview.Wnd) || !IntCompositionPictureBounds(g_Preview.Wnd, FALSE, &Bounds));
}

static VOID
IntPreviewRequest(VOID)
{
    if (g_Preview.Requested || !IntPreviewIsIconic() || !IntIconicSupplies(g_Preview.Wnd))
        return;
    g_Preview.Requested = TRUE;
    UserPostMessage(UserHMGetHandle(g_Preview.Wnd), WM_DWMSENDICONICLIVEPREVIEWBITMAP, 0, 0);
}

VOID
IntPreviewPublish(_Out_ DWM_PREVIEW *Preview)
{
    RtlZeroMemory(Preview, sizeof(*Preview));
    if (!IntPreviewIsIconic())
        return;
    ASSERT(g_Preview.Stamp != 0);
    Preview->Window = (ULONGLONG)(ULONG_PTR)UserHMGetHandle(g_Preview.Wnd);
    Preview->IconHandle = IntThumbnailIcon(g_Preview.Wnd);
    Preview->Stamp = g_Preview.Stamp;
    Preview->Flags = g_Preview.Bitmap.Flags;
    Preview->X = g_Preview.Bitmap.X;
    Preview->Y = g_Preview.Bitmap.Y;
    Preview->Width = g_Preview.Bitmap.Width;
    Preview->Height = g_Preview.Bitmap.Height;
}

static VOID
IntPreviewEnd(VOID)
{
    ASSERT(UserIsEnteredExclusive());
    if (g_Preview.Process == NULL)
        return;
    IntIconicFreeBitmap(&g_Preview.Bitmap);
    RtlZeroMemory(&g_Preview, sizeof(g_Preview));
    IntCompositionPreview(FALSE, NULL);
}

static VOID
IntPreviewStart(_In_opt_ PWND Wnd)
{
    ASSERT(UserIsEnteredExclusive());
    IntIconicFreeBitmap(&g_Preview.Bitmap);
    g_Preview.Process = PsGetCurrentProcess();
    g_Preview.Wnd = Wnd;
    g_Preview.Requested = FALSE;
    g_Preview.Stamp = IntIconicNextStamp();
    IntCompositionPreview(TRUE, Wnd);
    IntPreviewRequest();
}

VOID
IntIconicOnProcessExit(_In_ PEPROCESS Process)
{
    if (g_Preview.Process == Process)
        IntPreviewEnd();
}

VOID
IntIconicOnWindowDestroy(_In_ PWND Wnd)
{
    PICONIC Iconic = IntIconicFind(Wnd, FALSE);

    if (Iconic != NULL)
        IntIconicRemove(Iconic);
    if (g_Preview.Wnd == Wnd)
    {
        IntIconicFreeBitmap(&g_Preview.Bitmap);
        g_Preview.Wnd = NULL;
    }
    ASSERT(IntIconicFind(Wnd, FALSE) == NULL);
}

VOID
IntIconicPropChanged(_In_ PWND Wnd, _In_ ATOM Atom)
{
    PICONIC Iconic;

    ASSERT(UserIsEnteredExclusive());
    if (Atom == AtomDwmHasIconicBitmap && !IntIconicSupplies(Wnd) && (Iconic = IntIconicFind(Wnd, FALSE)) != NULL)
        IntIconicRemove(Iconic);
    if (Atom == AtomDwmForceIconic)
    {
        IntIconicRequest(Wnd);
        if (IntPreviewIsOf(Wnd))
            IntPreviewRequest();
    }
    if (Atom == AtomDwmForceIconic || Atom == AtomDwmHasIconicBitmap)
    {
        IntCompositionDamageWindow(NULL);
    }
}

VOID
IntIconicOnThumbnailRemoved(_In_ PWND Source)
{
    PICONIC Iconic = IntIconicFind(Source, FALSE);

    if (Iconic != NULL && Iconic->Stale && !IntThumbnailIsSource(Source))
        IntIconicRemove(Iconic);
}

static NTSTATUS
IntIconicSet(_In_ PWND Wnd, _In_ const DWM_ICONIC_REQUEST *Request)
{
    BOOL Preview = Request->Action == DWM_ICONIC_SET_PREVIEW;
    ICONIC_BITMAP Bitmap = {0};
    NTSTATUS Status = STATUS_SUCCESS;
    PICONIC Iconic;
    LONG MaxWidth = DWM_THUMBNAIL_SUBSTITUTE_WIDTH, MaxHeight = DWM_THUMBNAIL_SUBSTITUTE_HEIGHT;
    SIZE_T Bytes;

    if (!IntIconicSupplies(Wnd))
        return STATUS_INVALID_PARAMETER;
    if (Preview)
    {
        const RECTL *Rect = (Wnd->style & WS_MINIMIZE) ? (const RECTL *)&Wnd->InternalPos.NormalRect :
                                                         (const RECTL *)&Wnd->rcWindow;

        MaxWidth = Rect->right - Rect->left;
        MaxHeight = Rect->bottom - Rect->top;
    }
    if (Request->Width <= 0 || Request->Height <= 0 || Request->Width > MaxWidth || Request->Height > MaxHeight ||
        Request->Width > MAXLONG / 4 / Request->Height || Request->Bits == 0 || Request->Bits > MAXULONG_PTR)
    {
        return STATUS_INVALID_PARAMETER;
    }
    if (Preview && !(IntPreviewIsOf(Wnd) && IntPreviewIsIconic()))
        return STATUS_SUCCESS;
    Bytes = (SIZE_T)Request->Width * Request->Height * sizeof(ULONG);
    Bitmap.Bits = ExAllocatePoolWithTag(PagedPool, Bytes, TAG_ICONIC);
    if (Bitmap.Bits == NULL)
        return STATUS_NO_MEMORY;
    _SEH2_TRY
    {
        ProbeForRead((PVOID)(ULONG_PTR)Request->Bits, Bytes, sizeof(ULONG));
        RtlCopyMemory(Bitmap.Bits, (PVOID)(ULONG_PTR)Request->Bits, Bytes);
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Status = _SEH2_GetExceptionCode();
    }
    _SEH2_END;
    Iconic = NT_SUCCESS(Status) && !Preview ? IntIconicFind(Wnd, TRUE) : NULL;
    if (!NT_SUCCESS(Status) || (!Preview && Iconic == NULL))
    {
        IntIconicFreeBitmap(&Bitmap);
        return NT_SUCCESS(Status) ? STATUS_NO_MEMORY : Status;
    }
    Bitmap.Width = Request->Width;
    Bitmap.Height = Request->Height;
    Bitmap.X = Request->X;
    Bitmap.Y = Request->Y;
    Bitmap.Flags = Request->Flags;
    Bitmap.Stamp = IntIconicNextStamp();
    if (Preview)
    {
        IntIconicFreeBitmap(&g_Preview.Bitmap);
        g_Preview.Bitmap = Bitmap;
        g_Preview.Stamp = Bitmap.Stamp;
        g_Preview.Requested = FALSE;
    }
    else
    {
        IntIconicFreeBitmap(&Iconic->Bitmap);
        Iconic->Bitmap = Bitmap;
        Iconic->Stale = FALSE;
        Iconic->Requested = FALSE;
    }
    if (Preview || IntThumbnailIsSource(Wnd))
        IntCompositionDamageWindow(NULL);
    return STATUS_SUCCESS;
}

static VOID
IntIconicInvalidate(_In_ PWND Wnd)
{
    PICONIC Iconic = IntIconicFind(Wnd, FALSE);

    if (Iconic != NULL && !IntThumbnailIsSource(Wnd))
        IntIconicRemove(Iconic);
    else if (Iconic != NULL)
        Iconic->Stale = TRUE;
    IntIconicRequest(Wnd);
    if (IntPreviewIsOf(Wnd))
        IntPreviewRequest();
}

/* Copies a bitmap to dwm */
static NTSTATUS
IntIconicRead(_In_ const DWM_ICONIC_REQUEST *Request)
{
    const ICONIC_BITMAP *Bitmap = NULL;
    NTSTATUS Status = STATUS_SUCCESS;
    PICONIC Iconic;
    PWND Wnd = Request->Window <= MAXULONG_PTR ? UserGetWindowObject((HWND)(ULONG_PTR)Request->Window) : NULL;
    SIZE_T Bytes;

    if (!IntCompositionIsAttachedProcess())
        return STATUS_ACCESS_DENIED;
    if (Wnd == NULL || Request->Bits > MAXULONG_PTR)
        return STATUS_INVALID_PARAMETER;
    if (Request->Action == DWM_ICONIC_GET_PREVIEW)
        Bitmap = IntPreviewIsOf(Wnd) ? &g_Preview.Bitmap : NULL;
    else if ((Iconic = IntIconicFind(Wnd, FALSE)) != NULL)
        Bitmap = &Iconic->Bitmap;
    if (Bitmap == NULL || Bitmap->Bits == NULL || Bitmap->Stamp != Request->Stamp ||
        Bitmap->Width != Request->Width || Bitmap->Height != Request->Height)
    {
        return STATUS_NOT_FOUND;
    }
    Bytes = (SIZE_T)Bitmap->Width * Bitmap->Height * sizeof(ULONG);
    _SEH2_TRY
    {
        ProbeForWrite((PVOID)(ULONG_PTR)Request->Bits, Bytes, sizeof(ULONG));
        RtlCopyMemory((PVOID)(ULONG_PTR)Request->Bits, Bitmap->Bits, Bytes);
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Status = _SEH2_GetExceptionCode();
    }
    _SEH2_END;
    return Status;
}

NTSTATUS
IntIconicCall(_In_ PVOID Buffer)
{
    DWM_ICONIC_REQUEST Request = {0};
    PWND Wnd;

    ASSERT(UserIsEnteredExclusive());
    _SEH2_TRY
    {
        ProbeForRead(Buffer, sizeof(Request), sizeof(ULONG));
        Request = *(DWM_ICONIC_REQUEST *)Buffer;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        _SEH2_YIELD(return _SEH2_GetExceptionCode());
    }
    _SEH2_END;

    if (Request.StructSize != sizeof(Request))
        return STATUS_INVALID_PARAMETER;
    if (Request.Action == DWM_ICONIC_GET_THUMBNAIL || Request.Action == DWM_ICONIC_GET_PREVIEW)
        return IntIconicRead(&Request);
    if (!IntCompositionIsEnabled())
        return STATUS_DEVICE_NOT_READY;
    Wnd = Request.Window != 0 && Request.Window <= MAXULONG_PTR ?
          ValidateHwndNoErr((HWND)(ULONG_PTR)Request.Window) : NULL;
    if (Wnd != NULL && !IntCompositionShowsOnDesktop(Wnd))
        Wnd = NULL;
    switch (Request.Action)
    {
        case DWM_ICONIC_START_PREVIEW:
            if (Request.Flags < 1 || Request.Flags > 6)
                return STATUS_INVALID_PARAMETER;
            IntPreviewStart(Wnd);
            return STATUS_SUCCESS;
        case DWM_ICONIC_END_PREVIEW:
            if (Request.Flags < 1 || Request.Flags > 6)
                return STATUS_INVALID_PARAMETER;
            IntPreviewEnd();
            return STATUS_SUCCESS;
        case DWM_ICONIC_SET_THUMBNAIL:
        case DWM_ICONIC_SET_PREVIEW:
        case DWM_ICONIC_INVALIDATE:
            if (Wnd == NULL || Wnd->head.pti->ppi != PsGetCurrentProcessWin32Process())
                return STATUS_INVALID_PARAMETER;
            if (Request.Action != DWM_ICONIC_INVALIDATE)
                return IntIconicSet(Wnd, &Request);
            IntIconicInvalidate(Wnd);
            return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}

/* STATUS_NOT_FOUND to a reader until the session's colour was set; the caller then uses the stored one. */
NTSTATUS
IntColorizationCall(_In_ PVOID Buffer)
{
    DWM_COLORIZATION Request = {0};
    NTSTATUS Status = STATUS_SUCCESS;

    ASSERT(UserIsEnteredExclusive());
    _SEH2_TRY
    {
        ProbeForWrite(Buffer, sizeof(Request), sizeof(ULONG));
        Request = *(DWM_COLORIZATION *)Buffer;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        _SEH2_YIELD(return _SEH2_GetExceptionCode());
    }
    _SEH2_END;

    if (Request.StructSize != sizeof(Request))
        return STATUS_INVALID_PARAMETER;
    if (Request.Set)
    {
        g_Colorization = Request;
        g_ColorizationSet = TRUE;
        return STATUS_SUCCESS;
    }
    if (!g_ColorizationSet)
        return STATUS_NOT_FOUND;
    _SEH2_TRY
    {
        *(DWM_COLORIZATION *)Buffer = g_Colorization;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Status = _SEH2_GetExceptionCode();
    }
    _SEH2_END;
    return Status;
}
