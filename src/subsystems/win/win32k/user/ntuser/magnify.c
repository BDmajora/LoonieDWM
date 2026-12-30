/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Magnification of the desktop and pictures for magnifier windows
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <win32k.h>
#include <libernt/dwmframe.h>

#define TAG_LENS 'eLwD'
#define LENS_TIMEOUT (1000 * 10000ULL)
#define LENS_MAX_SIZE 16384
#define MAGNIFY_LEVEL_MAX 0x45800000u /* 4096 */

typedef struct _LENS_READ
{
    LIST_ENTRY Link;
    KEVENT Event;
    ULONGLONG Request;
    RECTL Source;
    ULONG WindowCount;
    ULONGLONG Windows[DWM_MAX_LENS_WINDOWS];
    BOOL Ready;
    PULONG Pixels;
} LENS_READ, *PLENS_READ;

/* The global USER lock protects all of it. */
static LIST_ENTRY g_LensReads = {&g_LensReads, &g_LensReads};
static ULONGLONG g_LensSequence;

static struct
{
    PEPROCESS Process; /* that set it, or NULL */
    DWM_MAGNIFICATION Screen;
} g_Magnify;

BOOL
IntMagnifyIsActive(VOID)
{
    ASSERT(UserIsEntered());
    return g_Magnify.Process != NULL &&
           (g_Magnify.Screen.Level != DWM_MAGNIFY_LEVEL_ONE || g_Magnify.Screen.HasEffect ||
            g_Magnify.Screen.HidePointer);
}

static LONG
IntMagnifyCoordinate(_In_ LONG Value, _In_ LONG Offset, _In_ BOOL Up)
{
    ULONG Bits = g_Magnify.Screen.Level;
    ULONG Shift = 23 - ((Bits >> 23) - 127);
    LONGLONG Scaled = ((LONGLONG)Value - Offset) * (LONGLONG)((Bits & 0x7fffff) | 0x800000);

    ASSERT(Bits >= DWM_MAGNIFY_LEVEL_ONE);
    ASSERT(Bits <= MAGNIFY_LEVEL_MAX);
    if (Up)
        Scaled += (1LL << Shift) - 1;
    Scaled >>= Shift;
    return (LONG)max(-MAXLONG / 4, min(MAXLONG / 4, Scaled));
}

/* Moves a region of the desktop to where the magnified desktop shows it */
VOID
IntMagnifyRegion(_Inout_ PREGION Region)
{
    PREGION Result, Part;
    RECTL Rect;
    ULONG Index;

    ASSERT(UserIsEntered());
    ASSERT(Region != NULL);
    if (g_Magnify.Process == NULL || g_Magnify.Screen.Level == DWM_MAGNIFY_LEVEL_ONE)
        return;
    Result = IntSysCreateRectpRgn(0, 0, 0, 0);
    Part = IntSysCreateRectpRgn(0, 0, 0, 0);
    for (Index = 0; Result != NULL && Part != NULL && Index < Region->rdh.nCount; ++Index)
    {
        Rect.left = IntMagnifyCoordinate(Region->Buffer[Index].left, g_Magnify.Screen.X, FALSE);
        Rect.top = IntMagnifyCoordinate(Region->Buffer[Index].top, g_Magnify.Screen.Y, FALSE);
        Rect.right = IntMagnifyCoordinate(Region->Buffer[Index].right, g_Magnify.Screen.X, TRUE);
        Rect.bottom = IntMagnifyCoordinate(Region->Buffer[Index].bottom, g_Magnify.Screen.Y, TRUE);
        REGION_SetRectRgn(Part, Rect.left, Rect.top, Rect.right, Rect.bottom);
        if (IntGdiCombineRgn(Result, Result, Part, RGN_OR) == ERROR)
            break;
    }
    if (Result == NULL || Part == NULL || Index < Region->rdh.nCount ||
        IntGdiCombineRgn(Region, Result, NULL, RGN_COPY) == ERROR)
    {
        REGION_SetRectRgn(Region, -MAXLONG / 4, -MAXLONG / 4, MAXLONG / 4, MAXLONG / 4);
    }
    if (Part != NULL)
        REGION_Delete(Part);
    if (Result != NULL)
        REGION_Delete(Result);
}

static VOID
IntMagnifyChanged(VOID)
{
    ASSERT(UserIsEnteredExclusive());
    IntCompositionDamageWindow(NULL);
    IntCompositionWakeDwm();
}

static VOID
IntMagnifyReset(VOID)
{
    BOOL Active = IntMagnifyIsActive();

    ASSERT(UserIsEnteredExclusive());
    g_Magnify.Process = NULL;
    RtlZeroMemory(&g_Magnify.Screen, sizeof(g_Magnify.Screen));
    if (Active)
        IntMagnifyChanged();
}

VOID
IntMagnifyOnProcessExit(_In_ PEPROCESS Process)
{
    ASSERT(Process != NULL);
    if (g_Magnify.Process == Process)
        IntMagnifyReset();
}

static VOID
IntLensComplete(_Inout_ PLENS_READ Read, _In_ BOOL Ready)
{
    ASSERT(UserIsEnteredExclusive());
    ASSERT(!IsListEmpty(&Read->Link));
    RemoveEntryList(&Read->Link);
    InitializeListHead(&Read->Link);
    Read->Ready = Ready;
    KeSetEvent(&Read->Event, IO_NO_INCREMENT, FALSE);
    if (!IsListEmpty(&g_LensReads))
        IntCompositionWakeDwm();
}

VOID
IntMagnifyOnTeardown(VOID)
{
    while (!IsListEmpty(&g_LensReads))
        IntLensComplete(CONTAINING_RECORD(g_LensReads.Flink, LENS_READ, Link), FALSE);
}

VOID
IntMagnifyPublish(_Inout_ PDWM_FRAME_HEADER Frame)
{
    PLENS_READ Read;

    ASSERT(UserIsEnteredExclusive());
    Frame->Magnification = g_Magnify.Screen;
    if (g_Magnify.Process == NULL)
        Frame->Magnification.Level = DWM_MAGNIFY_LEVEL_ONE;
    ASSERT(Frame->Magnification.Level >= DWM_MAGNIFY_LEVEL_ONE);
    Frame->Magnified = IntMagnifyIsActive();
    if (Frame->Magnified && g_Magnify.Screen.HidePointer)
        Frame->PointerHandle = 0;
    if (IsListEmpty(&g_LensReads))
        return;
    Read = CONTAINING_RECORD(g_LensReads.Flink, LENS_READ, Link);
    ASSERT(Read->Request != 0);
    ASSERT(Read->WindowCount <= RTL_NUMBER_OF(Frame->LensWindows));
    Frame->LensRequest = Read->Request;
    Frame->LensSource = Read->Source;
    Frame->LensWindowCount = Read->WindowCount;
    RtlCopyMemory(Frame->LensWindows, Read->Windows, Read->WindowCount * sizeof(Read->Windows[0]));
}

static NTSTATUS
IntMagnifySet(_In_ const DWM_MAGNIFICATION *Screen)
{
    ASSERT(UserIsEnteredExclusive());
    if (Screen->Level < DWM_MAGNIFY_LEVEL_ONE || Screen->Level > MAGNIFY_LEVEL_MAX)
        return STATUS_INVALID_PARAMETER;
    g_Magnify.Screen = *Screen;
    g_Magnify.Process = PsGetCurrentProcess();
    IntMagnifyChanged();
    return STATUS_SUCCESS;
}

static SIZE_T
IntLensPitch(_In_ const RECTL *Source)
{
    return (SIZE_T)(Source->right - Source->left) * sizeof(ULONG);
}

static NTSTATUS
IntLensPicture(_In_ const DWM_MAGNIFY_REQUEST *Request)
{
    NTSTATUS Status = STATUS_SUCCESS;
    PLENS_READ Read;
    SIZE_T Pitch;
    ULONG Row, Rows;

    if (!IntCompositionIsDwm())
        return STATUS_ACCESS_DENIED;
    if (IsListEmpty(&g_LensReads))
        return STATUS_NOT_FOUND;
    Read = CONTAINING_RECORD(g_LensReads.Flink, LENS_READ, Link);
    if (Read->Request != Request->Request)
        return STATUS_NOT_FOUND;
    Pitch = IntLensPitch(&Read->Source);
    Rows = Read->Source.bottom - Read->Source.top;
    if (Request->Pixels == 0 || Request->Pixels > MAXULONG_PTR || Request->Pitch < Pitch ||
        Request->Pitch > MAXULONG / Rows)
    {
        Status = STATUS_INVALID_PARAMETER;
    }
    else
    {
        _SEH2_TRY
        {
            ProbeForRead((PVOID)(ULONG_PTR)Request->Pixels, (SIZE_T)Request->Pitch * Rows, sizeof(ULONG));
            for (Row = 0; Row < Rows; ++Row)
            {
                RtlCopyMemory((PUCHAR)Read->Pixels + Row * Pitch,
                              (PUCHAR)(ULONG_PTR)Request->Pixels + (SIZE_T)Row * Request->Pitch, Pitch);
            }
        }
        _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
        {
            Status = _SEH2_GetExceptionCode();
        }
        _SEH2_END;
    }
    IntLensComplete(Read, NT_SUCCESS(Status));
    return Status;
}

/* A picture of the desktop without some windows, with the protected ones black. The caller frees it with IntLensFree.
 * The USER lock is released during the wait. STATUS_TIMEOUT when dwm had no picture in time. */
NTSTATUS
IntLensRead(
    _In_ const RECTL *Source,
    _In_ ULONG WindowCount,
    _In_reads_(WindowCount) const ULONGLONG *Windows,
    _Outptr_result_maybenull_ PULONG *Pixels)
{
    LENS_READ Read = {0};
    LONGLONG Width = (LONGLONG)Source->right - Source->left;
    LONGLONG Height = (LONGLONG)Source->bottom - Source->top;
    ULONGLONG Deadline, Now;
    LARGE_INTEGER Timeout;

    ASSERT(UserIsEnteredExclusive());
    *Pixels = NULL;
    if (Width <= 0 || Height <= 0 || Width > LENS_MAX_SIZE || Height > LENS_MAX_SIZE || WindowCount > DWM_MAX_LENS_WINDOWS)
        return STATUS_INVALID_PARAMETER;
    if (!IntCompositionIsEnabled() || IntCompositionIsDwm())
        return STATUS_DEVICE_NOT_READY;
    Read.Pixels = ExAllocatePoolWithTag(PagedPool, IntLensPitch(Source) * (SIZE_T)Height, TAG_LENS);
    if (Read.Pixels == NULL)
        return STATUS_NO_MEMORY;
    Read.Source = *Source;
    Read.WindowCount = WindowCount;
    RtlCopyMemory(Read.Windows, Windows, WindowCount * sizeof(Read.Windows[0]));
    Read.Request = ++g_LensSequence;
    KeInitializeEvent(&Read.Event, SynchronizationEvent, FALSE);
    InsertTailList(&g_LensReads, &Read.Link);
    IntCompositionWakeDwm();
    Deadline = KeQueryInterruptTime() + LENS_TIMEOUT;
    while (!IsListEmpty(&Read.Link))
    {
        Now = KeQueryInterruptTime();
        if (Now >= Deadline)
        {
            IntLensComplete(&Read, FALSE);
            break;
        }
        Timeout.QuadPart = -(LONGLONG)(Deadline - Now);
        UserLeave();
        (VOID)KeWaitForSingleObject(&Read.Event, WrUserRequest, KernelMode, FALSE, &Timeout);
        UserEnterExclusive();
    }
    ASSERT(IsListEmpty(&Read.Link));
    if (!Read.Ready)
    {
        ExFreePoolWithTag(Read.Pixels, TAG_LENS);
        return STATUS_TIMEOUT;
    }
    *Pixels = Read.Pixels;
    return STATUS_SUCCESS;
}

VOID
IntLensFree(_In_ PULONG Pixels)
{
    ASSERT(Pixels != NULL);
    ExFreePoolWithTag(Pixels, TAG_LENS);
}

static NTSTATUS
IntLensCapture(_In_ const DWM_MAGNIFY_REQUEST *Request)
{
    PTHREADINFO pti = PsGetCurrentThreadWin32Thread();
    LONGLONG Width = (LONGLONG)Request->Source.right - Request->Source.left;
    LONGLONG Height = (LONGLONG)Request->Source.bottom - Request->Source.top;
    NTSTATUS Status;
    PULONG Pixels;
    SIZE_T Pitch;
    ULONG Row;

    if (Width <= 0 || Height <= 0 || Width > LENS_MAX_SIZE || Height > LENS_MAX_SIZE || Request->Pixels == 0 ||
        Request->Pixels > MAXULONG_PTR)
    {
        return STATUS_INVALID_PARAMETER;
    }
    if (pti->rpdesk == NULL || pti->rpdesk != IntGetActiveDesktop())
        return STATUS_ACCESS_DENIED;
    Pitch = IntLensPitch(&Request->Source);
    if (Request->Pitch < Pitch || Request->Pitch > MAXULONG / (ULONG)Height)
        return STATUS_INVALID_PARAMETER;
    Status = IntLensRead(&Request->Source, Request->WindowCount, Request->Windows, &Pixels);
    if (!NT_SUCCESS(Status) || Pixels == NULL)
        return Status;
    if (pti->rpdesk != IntGetActiveDesktop())
    {
        Status = STATUS_ACCESS_DENIED;
    }
    else
    {
        _SEH2_TRY
        {
            ProbeForWrite((PVOID)(ULONG_PTR)Request->Pixels, (SIZE_T)Request->Pitch * (SIZE_T)Height, sizeof(ULONG));
            for (Row = 0; Row < (ULONG)Height; ++Row)
            {
                RtlCopyMemory((PUCHAR)(ULONG_PTR)Request->Pixels + (SIZE_T)Row * Request->Pitch,
                              (PUCHAR)Pixels + Row * Pitch, Pitch);
            }
        }
        _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
        {
            Status = _SEH2_GetExceptionCode();
        }
        _SEH2_END;
    }
    IntLensFree(Pixels);
    return Status;
}

NTSTATUS
IntMagnifyCall(_In_ PVOID Buffer)
{
    DWM_MAGNIFY_REQUEST Request = {0};

    ASSERT(UserIsEnteredExclusive());
    _SEH2_TRY
    {
        ProbeForRead(Buffer, sizeof(Request), sizeof(ULONG));
        Request = *(DWM_MAGNIFY_REQUEST *)Buffer;
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        _SEH2_YIELD(return _SEH2_GetExceptionCode());
    }
    _SEH2_END;

    if (Request.StructSize != sizeof(Request))
        return STATUS_INVALID_PARAMETER;
    switch (Request.Action)
    {
        case DWM_MAGNIFY_SET:
            return IntMagnifySet(&Request.Screen);
        case DWM_MAGNIFY_RESET:
            IntMagnifyOnProcessExit(PsGetCurrentProcess());
            return STATUS_SUCCESS;
        case DWM_MAGNIFY_CAPTURE:
            return IntLensCapture(&Request);
        case DWM_MAGNIFY_PICTURE:
            return IntLensPicture(&Request);
    }
    return STATUS_INVALID_PARAMETER;
}
