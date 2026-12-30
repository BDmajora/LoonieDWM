/*
 * PROJECT:     LiberNT Win32k subsystem
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The frames of the compositor and when they were shown
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

NTSTATUS IntFrameClockBegin(_In_ const DWM_FRAME_RECORD *Frame);
VOID IntFrameClockPresented(VOID);
NTSTATUS IntFrameClockQuery(_Inout_ PDWM_FRAME_RECORD Frame);
