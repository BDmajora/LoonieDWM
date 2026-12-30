/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The list of changed parts holds every changed pixel, and no other while it has room
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <ntifs.h>
#include <windef.h>
#include <hostrt.h>
#include <libernt/dwmdamage.h>

#define SIDE 32

static UCHAR Changed[SIDE][SIDE], Listed[SIDE][SIDE];

static void Fill(UCHAR (*Map)[SIDE], const DWM_DAMAGE_PART *Part)
{
    LONG X, Y;

    for (Y = Part->Top; Y < Part->Bottom; ++Y)
        for (X = Part->Left; X < Part->Right; ++X)
            Map[Y][X] |= 1 | (UCHAR)(Part->Flags << 1);
}

static ULONG Extra(const DWM_DAMAGE_LIST *List)
{
    ULONG X, Y, Index, Count = 0;

    memset(Listed, 0, sizeof(Listed));
    for (Index = 0; Index < List->Count; ++Index)
        Fill(Listed, &List->Parts[Index]);
    for (Y = 0; Y < SIDE; ++Y)
        for (X = 0; X < SIDE; ++X)
        {
            HOST_CHECK((Changed[Y][X] & ~Listed[Y][X]) == 0);
            Count += Listed[Y][X] != 0 && Changed[Y][X] == 0;
        }
    return Count;
}

int main(void)
{
    static DWM_DAMAGE_LIST List;
    ULONG Seed = 1, Round, Index, Spread = 0;
    DWM_DAMAGE_PART Part;

    HOST_CHECK(!DwmDamageAdd(&List, 5, 5, 5, 9, 0));
    HOST_CHECK(!DwmDamageAdd(&List, 5, 9, 8, 5, 0));
    HOST_CHECK(List.Count == 0);

    /* A game on each monitor and a window between them */
    HOST_CHECK(DwmDamageAdd(&List, 0, 0, 1024, 768, 0));
    HOST_CHECK(DwmDamageAdd(&List, 2048, 0, 3072, 768, 0));
    HOST_CHECK(DwmDamageAdd(&List, 1200, 100, 1300, 200, DWM_DAMAGE_SHADOW));
    HOST_CHECK(List.Count == 3);
    HOST_CHECK(List.Parts[0].Flags == 0);
    HOST_CHECK(List.Parts[1].Flags == 0);
    HOST_CHECK(List.Parts[2].Flags == DWM_DAMAGE_SHADOW);
    /* The same part again, one inside and one beside it need no more room */
    HOST_CHECK(DwmDamageAdd(&List, 0, 0, 1024, 768, 0));
    HOST_CHECK(DwmDamageAdd(&List, 10, 10, 20, 20, 0));
    HOST_CHECK(DwmDamageAdd(&List, 0, 768, 1024, 800, 0));
    HOST_CHECK(List.Count == 3);

    List.Count = 0;
    HOST_CHECK(DwmDamageAdd(&List, MINLONG, MINLONG, MAXLONG, MAXLONG, 0));
    HOST_CHECK(DwmDamageAdd(&List, 0, 0, 1, 1, 0));
    HOST_CHECK(List.Count == 1);

    for (Round = 0; Round < 2000; ++Round)
    {
        List.Count = 0;
        memset(Changed, 0, sizeof(Changed));
        for (Index = 0; Index < 2 * DWM_MAX_DAMAGE_PARTS; ++Index)
        {
            Seed = Seed * 1103515245 + 12345;
            Part.Left = (Seed >> 8) % (SIDE - 6);
            Part.Top = (Seed >> 14) % (SIDE - 6);
            Part.Right = Part.Left + 1 + (Seed >> 20) % 6;
            Part.Bottom = Part.Top + 1 + (Seed >> 24) % 6;
            Part.Flags = (Seed >> 28) & 1;
            Fill(Changed, &Part);
            HOST_CHECK(DwmDamageAdd(&List, Part.Left, Part.Top, Part.Right, Part.Bottom, Part.Flags));
            HOST_CHECK(List.Count != 0);
            HOST_CHECK(List.Count <= DWM_MAX_DAMAGE_PARTS);
            if (Index < DWM_MAX_DAMAGE_PARTS)
                HOST_CHECK(Extra(&List) == 0);
            else
                Spread += Extra(&List) != 0;
        }
    }
    HOST_CHECK(Spread != 0);
    return HOST_CHECK_DONE();
}
