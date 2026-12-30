/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Thumbnails that a window shows of another window (DwmRegisterThumbnail)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <win32k.h>
#include <libernt/dwmframe.h>

#define TAG_THUMBNAIL 'nTwD'
#define THUMBNAIL_FIRST_ID 0x10000u

/* DWM_TNP_* */
#define THUMBNAIL_RECTDESTINATION 0x01u
#define THUMBNAIL_RECTSOURCE      0x02u
#define THUMBNAIL_OPACITY         0x04u
#define THUMBNAIL_VISIBLE         0x08u
#define THUMBNAIL_CLIENTAREAONLY  0x10u

typedef struct _THUMBNAIL
{
    LIST_ENTRY Link;
    ULONG Id;
    PWND Dest;   /* NULL for the content of a visual */
    PWND Source;
    RECTL Destination;
    RECTL SourceRect;
    BOOL HasSourceRect;
    BOOL Visible;
    BOOL ClientOnly;
    BOOL Shared;
    ULONG Opacity;
} THUMBNAIL, *PTHUMBNAIL;

/* Bottom first. The global USER lock protects it. */
static LIST_ENTRY g_Thumbnails = {&g_Thumbnails, &g_Thumbnails};
static ULONG g_LastThumbnailId = THUMBNAIL_FIRST_ID;

static PTHUMBNAIL
IntThumbnailFind(_In_ ULONG Id)
{
    PLIST_ENTRY Link;
    PTHUMBNAIL Thumbnail;

    ASSERT(UserIsEntered());
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails; Link = Link->Flink)
    {
        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Id == Id)
            return Thumbnail;
    }
    return NULL;
}

static VOID
IntThumbnailRemove(_In_ PTHUMBNAIL Thumbnail)
{
    ASSERT(UserIsEnteredExclusive());
    ASSERT(IntThumbnailFind(Thumbnail->Id) == Thumbnail);
    IntCompositionDamageWindow(Thumbnail->Dest != NULL ? Thumbnail->Dest : IntCompositionTopLevel(Thumbnail->Source));
    RemoveEntryList(&Thumbnail->Link);
    if (Thumbnail->Dest != NULL)
        IntIconicOnThumbnailRemoved(Thumbnail->Source);
    ExFreePoolWithTag(Thumbnail, TAG_THUMBNAIL);
}

VOID
IntThumbnailOnWindowDestroy(_In_ PWND Wnd)
{
    PLIST_ENTRY Link, Next;
    PTHUMBNAIL Thumbnail;

    ASSERT(Wnd != NULL);
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails; Link = Next)
    {
        Next = Link->Flink;
        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Dest == Wnd || Thumbnail->Source == Wnd)
            IntThumbnailRemove(Thumbnail);
    }
}

static BOOL
IntThumbnailIsShown(_In_ const THUMBNAIL *Thumbnail)
{
    return Thumbnail->Visible && Thumbnail->Opacity != 0 && !RECTL_bIsEmptyRect(&Thumbnail->Destination) &&
           (!Thumbnail->HasSourceRect || !RECTL_bIsEmptyRect(&Thumbnail->SourceRect));
}

BOOL
IntThumbnailShownIn(_In_ PWND Wnd)
{
    PLIST_ENTRY Link;
    PTHUMBNAIL Thumbnail;

    ASSERT(UserIsEntered());
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails; Link = Link->Flink)
    {
        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Dest == Wnd && IntThumbnailIsShown(Thumbnail))
            return TRUE;
    }
    return FALSE;
}

BOOL
IntThumbnailIsSource(_In_ PWND Wnd)
{
    PLIST_ENTRY Link;
    PTHUMBNAIL Thumbnail;

    ASSERT(UserIsEntered());
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails; Link = Link->Flink)
    {
        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Source == Wnd && Thumbnail->Dest != NULL)
            return TRUE;
    }
    return FALSE;
}

/* TRUE when a visual shows the top-level window or a child of it */
BOOL
IntThumbnailIsContent(_In_ PWND Wnd)
{
    PLIST_ENTRY Link;
    PTHUMBNAIL Thumbnail;

    ASSERT(UserIsEntered());
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails; Link = Link->Flink)
    {
        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Dest == NULL && IntCompositionTopLevel(Thumbnail->Source) == Wnd)
            return TRUE;
    }
    return FALSE;
}

/* TRUE for the picture of the window, FALSE for the bitmap it supplied or the stand-in of a hidden one */
static BOOL
IntThumbnailBounds(_In_ PWND Source, _In_ BOOL ClientOnly, _Out_ PRECTL Bounds, _Out_ PULONG IconicStamp)
{
    SIZEL Size;

    *IconicStamp = 0;
    if (!IntIconicIsForced(Source) && IntCompositionPictureBounds(Source, ClientOnly, Bounds))
        return TRUE;
    if (!IntIconicThumbnailSize(Source, IconicStamp, &Size))
    {
        Size.cx = DWM_THUMBNAIL_SUBSTITUTE_WIDTH;
        Size.cy = DWM_THUMBNAIL_SUBSTITUTE_HEIGHT;
    }
    RECTL_vSetRect(Bounds, 0, 0, Size.cx, Size.cy);
    return FALSE;
}

BOOL
IntThumbnailNeedsIconic(_In_ PWND Wnd)
{
    ULONG Stamp;
    RECTL Bounds;

    return IntThumbnailIsSource(Wnd) && !IntThumbnailBounds(Wnd, FALSE, &Bounds, &Stamp);
}

ULONGLONG
IntThumbnailIcon(_In_ PWND Wnd)
{
    HICON Icon = UserGetProp(Wnd, gpsi->atomIconProp, TRUE);
    PCURICON_OBJECT Object;

    if (Icon == NULL && Wnd->pcls->spicn != NULL)
        Icon = UserHMGetHandle(Wnd->pcls->spicn);
    if (Icon == NULL)
    {
        Object = NC_IconForWindow(Wnd);
        Icon = Object != NULL ? UserHMGetHandle(Object) : NULL;
    }
    return (ULONGLONG)(ULONG_PTR)Icon;
}

/* A visual shows the client area of a top-level window or of a layered child. A hidden window leaves its last picture. */
static BOOL
IntThumbnailPublishContent(_In_ const THUMBNAIL *Thumbnail, _Out_ DWM_THUMBNAIL *Out)
{
    PWND Source = Thumbnail->Source, Top = IntCompositionTopLevel(Source);

    ASSERT(Thumbnail->Dest == NULL);
    RtlZeroMemory(Out, sizeof(*Out));
    if (Top == NULL || (Top != Source && !(Source->ExStyle & WS_EX_LAYERED)) ||
        !IntCompositionContentBounds(Top, Source, &Out->Bounds))
        return FALSE;
    Out->Source = (ULONGLONG)(ULONG_PTR)UserHMGetHandle(Top);
    Out->Id = Thumbnail->Id;
    Out->Opacity = 255;
    Out->Flags = DWM_THUMBNAIL_SHARED | DWM_THUMBNAIL_CONTENT;
    Out->Part = Out->Bounds;
    RECTL_vSetRect(&Out->Destination, 0, 0, Out->Bounds.right - Out->Bounds.left, Out->Bounds.bottom - Out->Bounds.top);
    return !RECTL_bIsEmptyRect(&Out->Bounds);
}

ULONG
IntThumbnailPublish(_Out_writes_(Count) DWM_THUMBNAIL *Thumbnails, _In_ ULONG Count)
{
    PLIST_ENTRY Link;
    PTHUMBNAIL Thumbnail;
    ULONG Used = 0;

    ASSERT(UserIsEnteredExclusive());
    for (Link = g_Thumbnails.Flink; Link != &g_Thumbnails && Used < Count; Link = Link->Flink)
    {
        DWM_THUMBNAIL *Out = &Thumbnails[Used];

        Thumbnail = CONTAINING_RECORD(Link, THUMBNAIL, Link);
        if (Thumbnail->Dest == NULL)
        {
            Used += IntThumbnailPublishContent(Thumbnail, Out) != FALSE;
            continue;
        }
        if (!IntThumbnailIsShown(Thumbnail) || !(Thumbnail->Dest->style & WS_VISIBLE))
            continue;
        RtlZeroMemory(Out, sizeof(*Out));
        Out->Dest = (ULONGLONG)(ULONG_PTR)UserHMGetHandle(Thumbnail->Dest);
        Out->Source = (ULONGLONG)(ULONG_PTR)UserHMGetHandle(Thumbnail->Source);
        Out->Id = Thumbnail->Id;
        Out->Opacity = Thumbnail->Opacity;
        Out->Destination = Thumbnail->Destination;
        if (!IntThumbnailBounds(Thumbnail->Source, Thumbnail->ClientOnly, &Out->Bounds, &Out->IconicStamp))
        {
            Out->Flags |= DWM_THUMBNAIL_SUBSTITUTE;
            Out->IconHandle = IntThumbnailIcon(Thumbnail->Source);
        }
        if (Thumbnail->Shared)
            Out->Flags |= DWM_THUMBNAIL_SHARED;
        if (RECTL_bIsEmptyRect(&Out->Bounds))
            continue;
        Out->Part = Out->Bounds;
        if (Thumbnail->HasSourceRect)
        {
            Out->Part = Thumbnail->SourceRect;
            RECTL_vOffsetRect(&Out->Part, Out->Bounds.left, Out->Bounds.top);
        }
        ++Used;
    }
    return Used;
}

static BOOL
IntThumbnailPropertiesAreValid(_In_ const DWM_THUMBNAIL_REQUEST *Request)
{
    const RECTL *Destination = &Request->Destination, *Source = &Request->SourceRect;

    return Request->Properties != 0 &&
           (!(Request->Properties & THUMBNAIL_RECTDESTINATION) ||
            (Destination->right >= Destination->left && Destination->bottom >= Destination->top)) &&
           (!(Request->Properties & THUMBNAIL_RECTSOURCE) ||
            (Source->right >= Source->left && Source->bottom >= Source->top));
}

static VOID
IntThumbnailSetProperties(_Inout_ PTHUMBNAIL Thumbnail, _In_ const DWM_THUMBNAIL_REQUEST *Request)
{
    ASSERT(IntThumbnailPropertiesAreValid(Request));
    if (Request->Properties & THUMBNAIL_RECTDESTINATION)
        Thumbnail->Destination = Request->Destination;
    if (Request->Properties & THUMBNAIL_RECTSOURCE)
    {
        Thumbnail->SourceRect = Request->SourceRect;
        Thumbnail->HasSourceRect = TRUE;
    }
    if (Request->Properties & THUMBNAIL_OPACITY)
        Thumbnail->Opacity = min(Request->Opacity, 255u);
    if (Request->Properties & THUMBNAIL_VISIBLE)
        Thumbnail->Visible = Request->Visible != 0;
    if (Request->Properties & THUMBNAIL_CLIENTAREAONLY)
        Thumbnail->ClientOnly = Request->ClientOnly != 0;
}

/* A visual is as large as the destination, so that starts at 0, 0 */
static BOOL
IntThumbnailCanShare(_In_ const DWM_THUMBNAIL_REQUEST *Request)
{
    const ULONG Needed = THUMBNAIL_RECTDESTINATION | THUMBNAIL_VISIBLE;

    return IntThumbnailPropertiesAreValid(Request) && (Request->Properties & Needed) == Needed &&
           Request->Visible && Request->Destination.left == 0 && Request->Destination.top == 0 &&
           Request->Destination.right > 0 && Request->Destination.bottom > 0;
}

static PTHUMBNAIL
IntThumbnailCreate(_In_opt_ PWND Dest, _In_ PWND Source)
{
    PTHUMBNAIL Thumbnail = ExAllocatePoolWithTag(PagedPool, sizeof(*Thumbnail), TAG_THUMBNAIL);

    if (Thumbnail == NULL)
        return NULL;
    RtlZeroMemory(Thumbnail, sizeof(*Thumbnail));
    do
    {
        if (++g_LastThumbnailId < THUMBNAIL_FIRST_ID)
            g_LastThumbnailId = THUMBNAIL_FIRST_ID;
    } while (IntThumbnailFind(g_LastThumbnailId) != NULL);
    Thumbnail->Id = g_LastThumbnailId;
    Thumbnail->Dest = Dest;
    Thumbnail->Source = Source;
    Thumbnail->Visible = TRUE;
    Thumbnail->Opacity = 255;
    InsertTailList(&g_Thumbnails, &Thumbnail->Link);
    return Thumbnail;
}

static NTSTATUS
IntThumbnailRegisterContent(_Inout_ DWM_THUMBNAIL_REQUEST *Request)
{
    PWND Source = Request->Source <= MAXULONG_PTR ? UserGetWindowObject((HWND)(ULONG_PTR)Request->Source) : NULL;
    PTHUMBNAIL Thumbnail;

    if (Source == NULL || Source->head.pti->ppi != PsGetCurrentProcessWin32Process())
        return STATUS_INVALID_PARAMETER;
    Thumbnail = IntThumbnailCreate(NULL, Source);
    if (Thumbnail == NULL)
        return STATUS_NO_MEMORY;
    Request->Id = Thumbnail->Id;
    return STATUS_SUCCESS;
}

static NTSTATUS
IntThumbnailRegister(_Inout_ DWM_THUMBNAIL_REQUEST *Request)
{
    PTHUMBNAIL Thumbnail;
    PWND Dest, Source;
    BOOL Several;

    if (Request->Dest > MAXULONG_PTR || Request->Source > MAXULONG_PTR)
        return STATUS_INVALID_PARAMETER;
    /* The holder of a visual of several windows, which has no source of its own */
    Several = Request->Shared && Request->Dest == Request->Source && Request->Properties == 0;
    if (Request->Dest == Request->Source && !Several)
        return STATUS_INVALID_PARAMETER;
    Dest = UserGetWindowObject((HWND)(ULONG_PTR)Request->Dest);
    Source = UserGetWindowObject((HWND)(ULONG_PTR)Request->Source);
    if (Dest == NULL || Source == NULL || !IntCompositionShowsOnDesktop(Dest) ||
        !IntCompositionShowsOnDesktop(Source) || Dest->head.pti->ppi != PsGetCurrentProcessWin32Process() ||
        (Request->Shared && !Several && !IntThumbnailCanShare(Request)))
    {
        return STATUS_INVALID_PARAMETER;
    }
    Thumbnail = IntThumbnailCreate(Dest, Source);
    if (Thumbnail == NULL)
        return STATUS_NO_MEMORY;
    if (Request->Shared)
    {
        Thumbnail->Shared = TRUE;
        if (!Several)
            IntThumbnailSetProperties(Thumbnail, Request);
    }
    if (Thumbnail->Shared)
        IntCompositionDamageWindow(Dest);
    IntIconicRequest(Source);
    Request->Id = Thumbnail->Id;
    return STATUS_SUCCESS;
}

static NTSTATUS
IntThumbnailUpdate(_Inout_ PTHUMBNAIL Thumbnail, _In_ const DWM_THUMBNAIL_REQUEST *Request)
{
    THUMBNAIL Old = *Thumbnail;

    if (Thumbnail->Shared || !IntThumbnailPropertiesAreValid(Request))
        return STATUS_INVALID_PARAMETER;
    IntThumbnailSetProperties(Thumbnail, Request);
    if (!RtlEqualMemory(&Old, Thumbnail, sizeof(Old)))
        IntCompositionDamageWindow(Thumbnail->Dest);
    return STATUS_SUCCESS;
}

NTSTATUS
IntThumbnailCall(_In_ PVOID Buffer)
{
    DWM_THUMBNAIL_REQUEST Request = {0};
    PTHUMBNAIL Thumbnail = NULL;
    PWND Source;
    NTSTATUS Status;
    RECTL Bounds;
    ULONG Stamp;

    ASSERT(UserIsEnteredExclusive());
    _SEH2_TRY
    {
        ProbeForWrite(Buffer, sizeof(Request), sizeof(ULONG));
        Request = *(DWM_THUMBNAIL_REQUEST *)Buffer;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        _SEH2_YIELD(return _SEH2_GetExceptionCode());
    }
    _SEH2_END;

    if (Request.StructSize != sizeof(Request))
        return STATUS_INVALID_PARAMETER;
    if (!IntCompositionIsEnabled())
        return STATUS_DEVICE_NOT_READY;
    if (Request.Action != DWM_THUMBNAIL_REGISTER && Request.Action != DWM_THUMBNAIL_WINDOW_SIZE &&
        Request.Action != DWM_THUMBNAIL_REGISTER_CONTENT)
    {
        Thumbnail = IntThumbnailFind(Request.Id);
        if (Thumbnail == NULL || (Thumbnail->Dest == NULL && Request.Action != DWM_THUMBNAIL_UNREGISTER))
            return STATUS_INVALID_PARAMETER;
        Source = Thumbnail->Dest != NULL ? Thumbnail->Dest : Thumbnail->Source;
        if (Source->head.pti->ppi != PsGetCurrentProcessWin32Process())
            return STATUS_INVALID_PARAMETER;
    }
    switch (Request.Action)
    {
        case DWM_THUMBNAIL_REGISTER:
            Status = IntThumbnailRegister(&Request);
            break;
        case DWM_THUMBNAIL_REGISTER_CONTENT:
            Status = IntThumbnailRegisterContent(&Request);
            break;
        case DWM_THUMBNAIL_UNREGISTER:
            IntThumbnailRemove(Thumbnail);
            return STATUS_SUCCESS;
        case DWM_THUMBNAIL_UPDATE:
            return IntThumbnailUpdate(Thumbnail, &Request);
        case DWM_THUMBNAIL_QUERY_SIZE:
            IntThumbnailBounds(Thumbnail->Source, Thumbnail->ClientOnly, &Bounds, &Stamp);
            Request.Width = Bounds.right - Bounds.left;
            Request.Height = Bounds.bottom - Bounds.top;
            Status = STATUS_SUCCESS;
            break;
        case DWM_THUMBNAIL_WINDOW_SIZE:
            Source = Request.Source <= MAXULONG_PTR ? UserGetWindowObject((HWND)(ULONG_PTR)Request.Source) : NULL;
            if (Source == NULL || !IntCompositionShowsOnDesktop(Source))
                return STATUS_INVALID_PARAMETER;
            IntThumbnailBounds(Source, Request.ClientOnly != 0, &Bounds, &Stamp);
            Request.Width = Bounds.right - Bounds.left;
            Request.Height = Bounds.bottom - Bounds.top;
            Status = STATUS_SUCCESS;
            break;
        default:
            return STATUS_INVALID_PARAMETER;
    }
    if (!NT_SUCCESS(Status))
        return Status;
    _SEH2_TRY
    {
        *(DWM_THUMBNAIL_REQUEST *)Buffer = Request;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Status = _SEH2_GetExceptionCode();
    }
    _SEH2_END;
    if (!NT_SUCCESS(Status))
        IntThumbnailRemove(IntThumbnailFind(Request.Id));
    return Status;
}
