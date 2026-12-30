/*
 * PROJECT:     LiberNT Desktop Window Manager
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Collects the changed parts of the desktop
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

#include <libernt/dwmframe.h>

static __inline ULONGLONG
DwmDamageArea(_In_ const DWM_DAMAGE_PART *Part)
{
    ASSERT(Part->Left < Part->Right);
    ASSERT(Part->Top < Part->Bottom);
    return (ULONGLONG)((LONGLONG)Part->Right - Part->Left) * (ULONGLONG)((LONGLONG)Part->Bottom - Part->Top);
}

static __inline DWM_DAMAGE_PART
DwmDamageUnion(_In_ const DWM_DAMAGE_PART *A, _In_ const DWM_DAMAGE_PART *B)
{
    DWM_DAMAGE_PART Union;

    Union.Left = min(A->Left, B->Left);
    Union.Top = min(A->Top, B->Top);
    Union.Right = max(A->Right, B->Right);
    Union.Bottom = max(A->Bottom, B->Bottom);
    Union.Flags = A->Flags | B->Flags;
    return Union;
}

/* The pixels of the union that are in neither part */
static __inline ULONGLONG
DwmDamageWaste(_In_ const DWM_DAMAGE_PART *A, _In_ const DWM_DAMAGE_PART *B)
{
    DWM_DAMAGE_PART Union = DwmDamageUnion(A, B), Common;
    ULONGLONG Sum = DwmDamageArea(A) + DwmDamageArea(B);

    Common.Left = max(A->Left, B->Left);
    Common.Top = max(A->Top, B->Top);
    Common.Right = min(A->Right, B->Right);
    Common.Bottom = min(A->Bottom, B->Bottom);
    if (Common.Left < Common.Right && Common.Top < Common.Bottom)
        Sum -= DwmDamageArea(&Common);
    return DwmDamageArea(&Union) - Sum;
}

/* Parts join when that adds no other pixel, or when the list is full: then the two that add the fewest. */
static __inline BOOL
DwmDamageAdd(_Inout_ DWM_DAMAGE_LIST *List, _In_ LONG Left, _In_ LONG Top, _In_ LONG Right, _In_ LONG Bottom, _In_ ULONG Flags)
{
    DWM_DAMAGE_PART New = {Left, Top, Right, Bottom, Flags};
    ULONGLONG Waste, Least;
    ULONG Index, Best;

    ASSERT(List->Count <= DWM_MAX_DAMAGE_PARTS);
    if (Left >= Right || Top >= Bottom)
        return FALSE;
    for (;;)
    {
        Best = MAXULONG;
        Least = ~0ULL;
        for (Index = 0; Index < List->Count; ++Index)
        {
            const DWM_DAMAGE_PART *Part = &List->Parts[Index];

            Waste = DwmDamageWaste(Part, &New);
            if (Waste != 0 && List->Count < DWM_MAX_DAMAGE_PARTS)
                continue;
            if (Part->Flags != New.Flags && List->Count < DWM_MAX_DAMAGE_PARTS)
                continue;
            if (Best == MAXULONG || Waste < Least)
            {
                Best = Index;
                Least = Waste;
            }
        }
        if (Best == MAXULONG)
            break;
        New = DwmDamageUnion(&List->Parts[Best], &New);
        List->Parts[Best] = List->Parts[--List->Count];
    }
    ASSERT(List->Count < DWM_MAX_DAMAGE_PARTS);
    List->Parts[List->Count++] = New;
    return TRUE;
}
