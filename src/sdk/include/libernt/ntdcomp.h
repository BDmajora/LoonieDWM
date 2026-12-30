/*
 * PROJECT:     LiberNT DirectComposition
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Native composition channel entry points
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif193@gmail.com>
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

LONG NTAPI NtDCompositionCreateConnection(BOOL ConnectionFlag, HANDLE Event, HANDLE *Connection);
LONG NTAPI NtDCompositionDestroyConnection(HANDLE Connection);
LONG NTAPI NtDCompositionCreateChannel(UINT *Channel, UINT *SectionSize, PVOID *SectionBase);
LONG NTAPI NtDCompositionDestroyChannel(UINT Channel);
LONG NTAPI NtDCompositionProcessChannelBatchBuffer(UINT Channel, UINT ByteCount, UINT *CommandCount, BOOLEAN *State);
LONG NTAPI NtDCompositionCommitChannel(UINT Channel, UINT *CommitId, BOOLEAN *State, ULONG Flags, HANDLE Synchronization, const VOID *Commands, const UINT *Resources, UINT ResourceCount);
struct _OBJECT_ATTRIBUTES;
LONG NTAPI NtCreateCompositionSurfaceHandle(struct _OBJECT_ATTRIBUTES *ObjectAttributes, ACCESS_MASK DesiredAccess, HANDLE *Handle);

/* Producer protocol values observed on Windows 11 build 26100. The external
 * buffer address occupies 64 bits in the command stream. */
typedef enum _DCOMP_COMMAND
{
    DCompCommandExternalBuffer = 0,
    DCompCommandCreateResource = 2,
    DCompCommandReleaseResource = 4,
    DCompCommandSetIntegerProperty = 11,
    DCompCommandSetFloatProperty = 12,
    DCompCommandAddVisualChild = 20,
    DCompCommandRemoveVisualChild = 23,
    DCompCommandSetReferenceProperty = 0x1001,
    DCompCommandSetTargetWindow = 0x1002,
    DCompCommandSetSurfaceToken = 0x1003,
    DCompCommandSetFloatArray = 0x1004,
    DCompCommandSetAnimation = 0x1005,
    DCompCommandSetSharedHandle = 0x1006,
    DCompCommandSetInputSink = 0x1007,
    DCompCommandSetParameters = 0x1008,
    DCompCommandSetList = 0x1009
} DCOMP_COMMAND;

/* Rights to a composition surface handle, as in dcomptypes.h */
#ifndef COMPOSITIONOBJECT_READ
#define COMPOSITIONOBJECT_READ        0x0001L
#define COMPOSITIONOBJECT_WRITE       0x0002L
#endif

#define DCOMP_RESOURCE_VISUAL         181u
#define DCOMP_RESOURCE_HWND_TARGET    0x1001u
#define DCOMP_RESOURCE_SURFACE        0x1002u
#define DCOMP_RESOURCE_RECTANGLE_CLIP 0x1003u
#define DCOMP_RESOURCE_TRANSFORM_2D   0x1004u
#define DCOMP_RESOURCE_TRANSFORM_3D   0x1005u
#define DCOMP_RESOURCE_EFFECT_GROUP   0x1006u
#define DCOMP_RESOURCE_ANIMATION      0x1007u
#define DCOMP_RESOURCE_SHARED_TARGET  0x1008u
#define DCOMP_RESOURCE_FILTER_EFFECT  0x1009u
#define DCOMP_RESOURCE_VIRTUAL_SURFACE 0x100Au

#define DCOMP_REF_VISUAL_CONTENT      1u
#define DCOMP_REF_VISUAL_CLIP         2u
#define DCOMP_REF_VISUAL_TRANSFORM    3u
#define DCOMP_REF_VISUAL_EFFECT       4u
#define DCOMP_REF_VISUAL_TRANSFORM_PARENT 5u
#define DCOMP_REF_TARGET_ROOT         10u
#define DCOMP_REF_EFFECT_TRANSFORM3D  20u

#define DCOMP_FARR_EFFECT_PARAMS      5u
#define DCOMP_FARR_VISUAL_CLIP_RECT   6u
#define DCOMP_FARR_VISUAL_TRANSFORM   7u

/* Numbered parameters, each sent on its own so that an animated neighbour keeps its value */
#define DCOMP_MAX_PARAMETERS          16384u
#define DCOMP_MAX_LIST                4096u

#define DCOMP_PARAM_VISUAL_OPACITY_MODE 0u
#define DCOMP_PARAM_VISUAL_BACK_FACE  1u
#define DCOMP_PARAM_VISUAL_DEPTH_MODE 2u
#define DCOMP_PARAM_VISUAL_COUNT      3u

#define DCOMP_PARAM_CLIP_RECT         0u /* left, top, right, bottom */
#define DCOMP_PARAM_CLIP_RADII        4u /* x and y of each corner */
#define DCOMP_PARAM_CLIP_COUNT        12u

/* The first parameter of a transform is its kind; a group lists its members */
#define DCOMP_PARAM_TRANSFORM_KIND    0u
#define DCOMP_PARAM_TRANSFORM_VALUES  1u
#define DCOMP_PARAM_TRANSFORM_COUNT   17u

#define DCOMP_TRANSFORM_MATRIX        1u /* 3 rows of 2 */
#define DCOMP_TRANSFORM_TRANSLATE     2u /* x, y */
#define DCOMP_TRANSFORM_SCALE         3u /* x, y, center x, y */
#define DCOMP_TRANSFORM_ROTATE        4u /* angle, center x, y */
#define DCOMP_TRANSFORM_SKEW          5u /* angle x, y, center x, y */
#define DCOMP_TRANSFORM_GROUP         6u
#define DCOMP_TRANSFORM_MATRIX_3D     7u /* 4 rows of 4 */
#define DCOMP_TRANSFORM_TRANSLATE_3D  8u /* x, y, z */
#define DCOMP_TRANSFORM_SCALE_3D      9u /* x, y, z, center x, y, z */
#define DCOMP_TRANSFORM_ROTATE_3D     10u /* angle, axis x, y, z, center x, y, z */
#define DCOMP_TRANSFORM_GROUP_3D      11u

/* A virtual surface lists the surfaces of its tiles. Each has a border of texels that repeat its neighbours. */
#define DCOMP_VIRTUAL_TILE            512u
#define DCOMP_VIRTUAL_BORDER          1u
#define DCOMP_PARAM_VIRTUAL_SIZE      0u /* width, height */
#define DCOMP_PARAM_VIRTUAL_DRAWN     2u /* the number of rectangles, 0 for all */
#define DCOMP_PARAM_VIRTUAL_CELLS     3u /* column and row of each tile, then left, top, right, bottom of each rectangle */
#define DCOMP_VIRTUAL_MAX_DRAWN       1024u

/* The first parameter of a filter effect is its kind. Its list holds the inputs, 0 for the visual that has the
 * effect, and ends before the first one that was never set. */
#define DCOMP_PARAM_FILTER_KIND       0u
#define DCOMP_PARAM_FILTER_VALUES     1u

#define DCOMP_FILTER_BLUR             1u  /* deviation, border */
#define DCOMP_FILTER_BRIGHTNESS       2u  /* white point, black point */
#define DCOMP_FILTER_COLOR_MATRIX     3u  /* 5 rows of 4, alpha mode, clamp */
#define DCOMP_FILTER_SHADOW           4u  /* deviation, color */
#define DCOMP_FILTER_HUE              5u  /* angle */
#define DCOMP_FILTER_SATURATION       6u  /* ratio */
#define DCOMP_FILTER_TURBULENCE       7u  /* offset, frequency, size, octaves, seed, noise, stitchable */
#define DCOMP_FILTER_LINEAR           8u  /* intercept, slope, disable of each channel, clamp */
#define DCOMP_FILTER_TABLE            9u  /* disable of each channel, clamp, value count of each channel, values */
#define DCOMP_FILTER_COMPOSITE        10u /* mode */
#define DCOMP_FILTER_BLEND            11u /* mode */
#define DCOMP_FILTER_ARITHMETIC       12u /* 4 coefficients, clamp */
#define DCOMP_FILTER_AFFINE           13u /* 3 rows of 2, interpolation, border, sharpness */

#define DCOMP_FILTER_TABLE_COUNTS     5u
#define DCOMP_FILTER_TABLE_VALUES     9u
#define DCOMP_FILTER_MAX_TABLE        1024u
#define DCOMP_FILTER_MAX_INPUTS       64u

#define DCOMP_EFFECT_MODE_NONE        0u
#define DCOMP_EFFECT_MODE_BLUR        1u
#define DCOMP_EFFECT_MODE_BACKDROP    2u

#define DCOMP_ANIM_MAX_SEGMENTS       16u
#define DCOMP_ANIM_SEG_CUBIC          0u
#define DCOMP_ANIM_SEG_SINUSOIDAL     1u
#define DCOMP_ANIM_SEG_REPEAT         2u

#define DCOMP_ANIM_PROP_OFFSET_X      1u
#define DCOMP_ANIM_PROP_OFFSET_Y      2u
#define DCOMP_ANIM_PROP_OFFSET_Z      3u
#define DCOMP_ANIM_PROP_OPACITY       26u
#define DCOMP_ANIM_PROP_EFFECT_OPACITY 160u
#define DCOMP_ANIM_PROP_PARAMETER     0x1000u

typedef struct _DCOMP_ANIM_SEGMENT
{
    UINT Type;
    float BeginOffset;
    float Param0;
    float Param1;
    float Param2;
    float Param3;
} DCOMP_ANIM_SEGMENT;

/* Compositor commands have a byte length, an opcode and a resource identifier.
 * These values belong to the consumer protocol, not the producer commands. */
typedef enum _DCOMP_MIL_COMMAND
{
    DCompMilCreateResource = 37,
    DCompMilReleaseResource = 38,
    DCompMilChannelDescription = 42,
    DCompMilResourceNotificationId = 297,
    DCompMilVisualForceLowColor = 377,
    DCompMilVisualInsertChild = 378,
    DCompMilVisualProtection = 379,
    DCompMilVisualRemoveAllChildren = 380,
    DCompMilVisualResampleMode = 382,
    DCompMilVisualContextOverrides = 388,
    DCompMilVisualHeatMap = 392,
    DCompMilVisualOffset = 394,
    DCompMilVisualOpacity = 395,
    DCompMilVisualOptions = 396,
    DCompMilVisualRedrawRegion = 398,
    DCompMilVisualRelativeOffset = 399,
    DCompMilVisualRelativeSize = 400,
    DCompMilVisualRenderOptions = 401,
    DCompMilVisualSize = 403,
    DCompMilVisualVisible = 407,
    DCompMilSetReference = 0x1001,
    DCompMilSetTargetWindow = 0x1002,
    DCompMilSetSurfaceToken = 0x1003,
    DCompMilSetFloatArray = 0x1004,
    DCompMilSetAnimation = 0x1005,
    DCompMilSetSharedToken = 0x1006,
    DCompMilSetInputSink = 0x1007,
    DCompMilSetParameters = 0x1008,
    DCompMilSetList = 0x1009
} DCOMP_MIL_COMMAND;

typedef struct _DCOMP_EXTERNAL_BUFFER
{
    UINT Command;
    UINT Reserved;
    ULONGLONG Address;
    UINT ByteCount;
    UINT Padding;
} DCOMP_EXTERNAL_BUFFER;

#ifdef __cplusplus
}
#endif
