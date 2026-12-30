/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The frames of the compositor and when they were shown (DCompositionGetFrameId and DCompositionGetStatistics)
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <win32k.h>
#include <libernt/dwmframe.h>
#include "composition.h"
#include "frameclock.h"

#define FRAME_CLOCK_HISTORY 300

C_ASSERT(sizeof(DWM_FRAME_RECORD) == 72);

/* The USER lock protects these. Frame Id is in slot Id % FRAME_CLOCK_HISTORY; completed frames are the confirmed ones whose target passed. */
static DWM_FRAME_RECORD g_Frames[FRAME_CLOCK_HISTORY];
static ULONGLONG g_CreatedFrame;
static ULONGLONG g_ConfirmedFrame;
static ULONG g_ShownFrames;

static PDWM_FRAME_RECORD
IntFrameClockFind(_In_ ULONGLONG Id)
{
    PDWM_FRAME_RECORD Record;

    ASSERT(UserIsEnteredExclusive());
    if (Id == 0 || Id > g_CreatedFrame || g_CreatedFrame - Id >= FRAME_CLOCK_HISTORY)
        return NULL;
    Record = &g_Frames[Id % FRAME_CLOCK_HISTORY];
    ASSERT(Record->Id == Id);
    return Record;
}

static ULONGLONG
IntFrameClockCompleted(_In_ ULONGLONG Now)
{
    ULONGLONG Id;
    PDWM_FRAME_RECORD Record;

    for (Id = g_ConfirmedFrame; (Record = IntFrameClockFind(Id)) != NULL; --Id)
    {
        if (Record->PresentTime != 0 && Record->TargetTime <= Now)
            return Id;
    }
    return 0;
}

NTSTATUS
IntFrameClockBegin(_In_ const DWM_FRAME_RECORD *Frame)
{
    PDWM_FRAME_RECORD Record;

    ASSERT(UserIsEnteredExclusive());
    ASSERT(g_ConfirmedFrame <= g_CreatedFrame);
    if (Frame->StartTime == 0 || Frame->Period == 0 || Frame->TargetTime < Frame->StartTime)
        return STATUS_INVALID_PARAMETER;
    ++g_CreatedFrame;
    Record = &g_Frames[g_CreatedFrame % FRAME_CLOCK_HISTORY];
    ASSERT(Record->Id < g_CreatedFrame);
    *Record = *Frame;
    Record->Id = g_CreatedFrame;
    Record->PresentTime = 0;
    Record->Presents = g_ShownFrames;
    return STATUS_SUCCESS;
}

VOID
IntFrameClockPresented(VOID)
{
    PDWM_FRAME_RECORD Record;

    ASSERT(UserIsEnteredExclusive());
    ASSERT(g_ConfirmedFrame <= g_CreatedFrame);
    if (g_ConfirmedFrame == g_CreatedFrame)
        return;
    Record = IntFrameClockFind(g_CreatedFrame);
    ASSERT(Record != NULL);
    ASSERT(Record->PresentTime == 0);
    Record->PresentTime = KeQueryPerformanceCounter(NULL).QuadPart;
    /* A present that missed its blank shows at a later one */
    while (Record->TargetTime < Record->PresentTime)
    {
        ULONGLONG Late = (Record->PresentTime - Record->TargetTime + Record->Period - 1) / Record->Period;

        Record->TargetTime += Late * Record->Period;
        Record->Refreshes += (ULONG)Late;
    }
    Record->Presents = ++g_ShownFrames;
    g_ConfirmedFrame = g_CreatedFrame;
}

NTSTATUS
IntFrameClockQuery(_Inout_ PDWM_FRAME_RECORD Frame)
{
    ULONGLONG Now = KeQueryPerformanceCounter(NULL).QuadPart;
    PDWM_FRAME_RECORD Record;

    ASSERT(UserIsEnteredExclusive());
    switch (Frame->Query)
    {
        case DWM_FRAME_QUERY_CREATED:
            Frame->Id = g_CreatedFrame;
            return STATUS_SUCCESS;
        case DWM_FRAME_QUERY_CONFIRMED:
            Frame->Id = g_ConfirmedFrame;
            return STATUS_SUCCESS;
        case DWM_FRAME_QUERY_COMPLETED:
            Frame->Id = IntFrameClockCompleted(Now);
            return STATUS_SUCCESS;
        case DWM_FRAME_QUERY_RECORD:
            Record = IntFrameClockFind(Frame->Id);
            if (Record == NULL)
                return STATUS_NOT_FOUND;
            *Frame = *Record;
            Frame->Query = DWM_FRAME_QUERY_RECORD;
            Frame->Outstanding = Record->PresentTime != 0 && Record->TargetTime > Now;
            return STATUS_SUCCESS;
        default:
            return STATUS_INVALID_PARAMETER;
    }
}
