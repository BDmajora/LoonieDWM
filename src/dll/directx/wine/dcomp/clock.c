/*
 * PROJECT:     LiberNT DirectComposition
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The compositor clock: frames, their statistics and waits for the next one
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include <ntstatus.h>
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winuser.h"
#include "winternl.h"
#include "dxgi.h"
#include "d3dkmthk.h"
#include "wine/list.h"

#include "dcomp_private.h"
#include "libernt/dwmframe.h"

#define MAX_CLOCK_OBJECTS 32
#define MAX_CLOCK_TARGETS 256
#define CLOCK_IDLE_TICKS  8

DWORD_PTR NTAPI NtUserCallOneParam(DWORD_PTR Param, DWORD Routine);

typedef struct { UINT64 startTime, targetTime, framePeriod; } FRAME_STATS;
typedef struct { UINT presentCount, refreshCount, virtualRefreshCount; UINT64 time; } SHOWN_STATS;
typedef struct { LUID displayAdapterLuid, renderAdapterLuid; UINT vidPnSourceId, vidPnTargetId, uniqueId; } TARGET_ID;
typedef struct { UINT outstandingPresents; UINT64 presentTime, vblankDuration; SHOWN_STATS presentedStats, completedStats; } TARGET_STATS;

struct clock_waiter
{
    struct list entry;
    HANDLE event;
};

/* clock_lock protects the waiters and clock_running; only the clock thread uses the adapter */
static SRWLOCK clock_lock = SRWLOCK_INIT;
static struct list clock_waiters = LIST_INIT(clock_waiters);
static BOOL clock_running;
static LONG clock_boosts;

static NTSTATUS clock_query(DWM_FRAME_RECORD *record)
{
    DWM_DCOMP_EXCHANGE request;

    memset(&request, 0, sizeof(request));
    request.StructSize = sizeof(request);
    request.Op = DWM_DCOMP_OP_FRAME_QUERY;
    request.Buffer = (ULONG_PTR)record;
    request.BufferBytes = sizeof(*record);
    return (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&request, DWM_ROUTINE_DCOMP);
}

static NTSTATUS clock_query_frame(UINT64 id, DWM_FRAME_RECORD *record)
{
    memset(record, 0, sizeof(*record));
    record->Query = DWM_FRAME_QUERY_RECORD;
    record->Id = id;
    return clock_query(record);
}

/* The frame whose picture is on the screen; the record stays empty before the first one */
void dcomp_clock_last_frame(LONGLONG *shown, LONGLONG *period)
{
    DWM_FRAME_RECORD record;

    *shown = *period = 0;
    memset(&record, 0, sizeof(record));
    record.Query = DWM_FRAME_QUERY_COMPLETED;
    if (clock_query(&record) < 0 || clock_query_frame(record.Id, &record) < 0)
        return;
    *shown = record.TargetTime;
    *period = record.Period;
}

struct clock_display
{
    D3DKMT_HANDLE adapter;
    D3DDDI_VIDEO_PRESENT_SOURCE_ID source;
    WCHAR name[CCHDEVICENAME];
};

static void clock_close_display(struct clock_display *display)
{
    D3DKMT_CLOSEADAPTER close;

    if (!display->adapter)
        return;
    close.hAdapter = display->adapter;
    D3DKMTCloseAdapter(&close);
    display->adapter = 0;
}

static void clock_wait_refresh(struct clock_display *display)
{
    D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME open;
    D3DKMT_WAITFORVERTICALBLANKEVENT wait;
    const POINT origin = {0, 0};
    MONITORINFOEXW monitor;
    DEVMODEW mode;

    memset(&monitor, 0, sizeof(monitor));
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&monitor);
    if (display->adapter && lstrcmpW(display->name, monitor.szDevice))
        clock_close_display(display);
    if (!display->adapter)
    {
        memset(&open, 0, sizeof(open));
        lstrcpynW(open.DeviceName, monitor.szDevice, ARRAY_SIZE(open.DeviceName));
        if (D3DKMTOpenAdapterFromGdiDisplayName(&open) >= 0)
        {
            display->adapter = open.hAdapter;
            display->source = open.VidPnSourceId;
            lstrcpynW(display->name, monitor.szDevice, ARRAY_SIZE(display->name));
        }
    }
    if (display->adapter)
    {
        memset(&wait, 0, sizeof(wait));
        wait.hAdapter = display->adapter;
        wait.VidPnSourceId = display->source;
        if (D3DKMTWaitForVerticalBlankEvent(&wait) >= 0)
            return;
        clock_close_display(display);
    }
    /* A display without a vertical blank still has a compositor that ticks */
    memset(&mode, 0, sizeof(mode));
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode) || mode.dmDisplayFrequency < 20)
        mode.dmDisplayFrequency = 60;
    Sleep(max(1000 / mode.dmDisplayFrequency, 1));
}

static DWORD WINAPI clock_thread(void *module)
{
    struct clock_display display = {0};
    struct clock_waiter *waiter;
    UINT idle = 0;

    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    while (idle < CLOCK_IDLE_TICKS)
    {
        clock_wait_refresh(&display);
        AcquireSRWLockExclusive(&clock_lock);
        assert(clock_running);
        if (list_empty(&clock_waiters))
            ++idle;
        else
            idle = 0;
        LIST_FOR_EACH_ENTRY(waiter, &clock_waiters, struct clock_waiter, entry)
            SetEvent(waiter->event);
        if (idle == CLOCK_IDLE_TICKS)
            clock_running = FALSE;
        ReleaseSRWLockExclusive(&clock_lock);
    }
    clock_close_display(&display);
    FreeLibraryAndExitThread(module, 0);
}

static BOOL clock_add_waiter(struct clock_waiter *waiter)
{
    HMODULE module;
    HANDLE thread;
    BOOL running;

    AcquireSRWLockExclusive(&clock_lock);
    if (!clock_running &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (const WCHAR *)clock_thread, &module))
    {
        thread = CreateThread(NULL, 0, clock_thread, module, 0, NULL);
        if (thread)
        {
            clock_running = TRUE;
            CloseHandle(thread);
        }
        else
        {
            FreeLibrary(module);
        }
    }
    if ((running = clock_running))
        list_add_tail(&clock_waiters, &waiter->entry);
    ReleaseSRWLockExclusive(&clock_lock);
    return running;
}

DWORD WINAPI DCompositionWaitForCompositorClock(UINT count, const HANDLE *handles, DWORD timeout)
{
    HANDLE objects[MAX_CLOCK_OBJECTS + 1];
    struct clock_waiter waiter;
    LARGE_INTEGER due;
    NTSTATUS status;

    if (count > MAX_CLOCK_OBJECTS || (count && !handles))
        return STATUS_INVALID_PARAMETER;
    if (count)
        memcpy(objects, handles, count * sizeof(*handles));
    status = NtCreateEvent(&waiter.event, EVENT_ALL_ACCESS, NULL, SynchronizationEvent, FALSE);
    if (status < 0)
        return status;
    if (!clock_add_waiter(&waiter))
    {
        NtClose(waiter.event);
        return STATUS_NO_MEMORY;
    }
    objects[count] = waiter.event;
    due.QuadPart = -(LONGLONG)timeout * 10000;
    status = NtWaitForMultipleObjects(count + 1, objects, TRUE, TRUE, timeout == INFINITE ? NULL : &due);
    AcquireSRWLockExclusive(&clock_lock);
    list_remove(&waiter.entry);
    ReleaseSRWLockExclusive(&clock_lock);
    NtClose(waiter.event);
    return status;
}

/* TODO: a display with a variable refresh rate is not sped up; the others always run at their full rate */
HRESULT WINAPI DCompositionBoostCompositorClock(BOOL enable)
{
    LONG boosts;

    if (enable)
    {
        InterlockedIncrement(&clock_boosts);
        return S_OK;
    }
    do
    {
        boosts = ReadAcquire(&clock_boosts);
        assert(boosts >= 0);
        if (!boosts)
            return E_FAIL;
    } while (InterlockedCompareExchange(&clock_boosts, boosts - 1, boosts) != boosts);
    return S_OK;
}

HRESULT WINAPI DCompositionGetFrameId(int type, UINT64 *id)
{
    DWM_FRAME_RECORD record;
    NTSTATUS status;

    if (!id || type < DWM_FRAME_QUERY_CREATED || type > DWM_FRAME_QUERY_COMPLETED)
        return E_INVALIDARG;
    memset(&record, 0, sizeof(record));
    record.Query = type;
    if ((status = clock_query(&record)) < 0)
        return HRESULT_FROM_NT(status);
    *id = record.Id;
    return S_OK;
}

static UINT clock_targets(TARGET_ID *targets)
{
    DISPLAYCONFIG_PATH_INFO *paths;
    DISPLAYCONFIG_MODE_INFO *modes;
    UINT32 path_count, mode_count, i;
    UINT count = 0;

    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS)
        return 0;
    paths = calloc(path_count + 1, sizeof(*paths));
    modes = calloc(mode_count + 1, sizeof(*modes));
    if (paths && modes &&
        QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes, NULL) == ERROR_SUCCESS)
    {
        for (i = 0; i < path_count && count < MAX_CLOCK_TARGETS; ++i, ++count)
        {
            targets[count].displayAdapterLuid = paths[i].sourceInfo.adapterId;
            targets[count].renderAdapterLuid = paths[i].sourceInfo.adapterId;
            targets[count].vidPnSourceId = paths[i].sourceInfo.id;
            targets[count].vidPnTargetId = paths[i].targetInfo.id;
            targets[count].uniqueId = count + 1;
        }
    }
    free(paths);
    free(modes);
    return count;
}

HRESULT WINAPI DCompositionGetStatistics(UINT64 id, FRAME_STATS *stats, UINT target_count, TARGET_ID *targets, UINT *actual)
{
    TARGET_ID *all;
    DWM_FRAME_RECORD record;
    NTSTATUS status;
    UINT count;

    if (!stats || (target_count && !targets))
        return E_INVALIDARG;
    if ((status = clock_query_frame(id, &record)) < 0)
        return HRESULT_FROM_NT(status);
    if (!(all = calloc(MAX_CLOCK_TARGETS, sizeof(*all))))
        return E_OUTOFMEMORY;
    count = clock_targets(all);
    if (target_count)
        memcpy(targets, all, min(count, target_count) * sizeof(*all));
    free(all);
    stats->startTime = record.StartTime;
    stats->targetTime = record.TargetTime;
    stats->framePeriod = record.Period;
    if (actual)
        *actual = count;
    return S_OK;
}

HRESULT WINAPI DCompositionGetTargetStatistics(UINT64 id, const TARGET_ID *target, TARGET_STATS *stats)
{
    TARGET_ID *all;
    DWM_FRAME_RECORD record;
    NTSTATUS status;
    UINT count, i;

    if (!target)
        return E_INVALIDARG;
    if (!stats)
        return HRESULT_FROM_NT(STATUS_ACCESS_VIOLATION);
    if ((status = clock_query_frame(id, &record)) < 0)
        return HRESULT_FROM_NT(status);
    if (!(all = calloc(MAX_CLOCK_TARGETS, sizeof(*all))))
        return E_OUTOFMEMORY;
    count = clock_targets(all);
    for (i = 0; i < count && memcmp(&all[i], target, sizeof(*target)); ++i)
        ;
    free(all);
    if (i == count)
        return HRESULT_FROM_NT(STATUS_NOT_FOUND);
    memset(stats, 0, sizeof(*stats));
    stats->outstandingPresents = record.Outstanding;
    stats->presentTime = record.PresentTime;
    stats->vblankDuration = record.Period;
    stats->presentedStats.presentCount = record.Presents;
    stats->presentedStats.refreshCount = stats->presentedStats.virtualRefreshCount = record.Refreshes;
    stats->presentedStats.time = record.TargetTime;
    if (!record.Outstanding && record.PresentTime)
        stats->completedStats = stats->presentedStats;
    return S_OK;
}
