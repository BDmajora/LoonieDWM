/*
 * PROJECT:     LiberNT DirectComposition
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Client DirectComposition runtime backed by kernel NtDComposition channels
 * COPYRIGHT:   Copyright 2020 Nikolay Sivov for CodeWeavers
 *              Copyright 2026 Ahmed Arif <arif.ing@outlook.com>
 *              Copyright 2026 Earzu Chan <contact@earzuchan.me>
 */

#include <stdarg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define COBJMACROS
#include <ntstatus.h>
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "objidl.h"
#include "dxgi.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dcomp);

#ifdef __LIBERNT__

#include "dcomp_private.h"
#include "libernt/dwmframe.h"
#include "libernt/dxgi_dcomp.h"
#include "libernt/d3d11guard.h"
#include "libernt/dcompsurface.h"
#include "libernt/ntdcomp.h"
#include "wine/list.h"
#include <float.h>
#include "d3d11.h"
#include "d2d1_1.h"

DWORD_PTR NTAPI NtUserCallOneParam(DWORD_PTR Param, DWORD Routine);

static const GUID IID_IDCompositionDevice_local =
    {0xc37ea93a, 0xe7aa, 0x450d, {0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04, 0x07, 0xf3}};
static const GUID IID_IDCompositionDevice2_local =
    {0x75f6468d, 0x1b8e, 0x447c, {0x9b, 0xc6, 0x75, 0xfe, 0xa8, 0x0b, 0x5b, 0x25}};
static const GUID IID_IDCompositionDevice3_local =
    {0x0987cb06, 0xf916, 0x48bf, {0x8d, 0x35, 0xce, 0x76, 0x41, 0x78, 0x1b, 0xd9}};
static const GUID IID_IDCompositionDesktopDevice_local =
    {0x5f4633fe, 0x1e08, 0x4cb8, {0x8c, 0x75, 0xce, 0x24, 0x33, 0x3f, 0x56, 0x02}};
static const GUID IID_IDCompositionTarget_local =
    {0xeacdd04c, 0x117e, 0x4e17, {0x88, 0xf4, 0xd1, 0xb1, 0x2b, 0x0e, 0x3d, 0x89}};
static const GUID IID_IDCompositionVisual_local =
    {0x4d93059d, 0x097b, 0x4651, {0x9a, 0x60, 0xf0, 0xf2, 0x51, 0x16, 0xe2, 0xf3}};
static const GUID IID_IDCompositionVisual2_local =
    {0xe8de1639, 0x4331, 0x4b26, {0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85}};
static const GUID IID_IDCompositionVisualDebug_local =
    {0xfed2b808, 0x5eb4, 0x43a0, {0xae, 0xa3, 0x35, 0xf6, 0x52, 0x80, 0xf9, 0x1b}};
static const GUID IID_IDCompositionVisual3_local =
    {0x2775f462, 0xb6c1, 0x4015, {0xb0, 0xbe, 0xb3, 0xe7, 0xd6, 0xa4, 0x97, 0x6d}};
static const GUID IID_IDCompositionVirtualSurface_local =
    {0xae471c51, 0x5f53, 0x4a24, {0x8d, 0x3e, 0xd0, 0xc3, 0x9c, 0x30, 0xb3, 0xf0}};
static const GUID IID_IDCompositionSurface_local =
    {0xbb8a4953, 0x2c99, 0x4f5a, {0x96, 0xf5, 0x48, 0x19, 0x02, 0x7f, 0xa3, 0xac}};
static const GUID IID_IDCompositionClip_local =
    {0x64ac3703, 0x9d3f, 0x45ec, {0xa1, 0x09, 0x7c, 0xac, 0x0e, 0x7a, 0x13, 0xa7}};
static const GUID IID_IDCompositionRectangleClip_local =
    {0x9842ad7d, 0xd9cf, 0x4908, {0xae, 0xd7, 0x48, 0xb5, 0x1d, 0xa5, 0xe7, 0xc2}};
static const GUID IID_IDCompositionEffect_local =
    {0xec81b08f, 0xbfcb, 0x4e8d, {0xb1, 0x93, 0xa9, 0x15, 0x58, 0x79, 0x99, 0xe8}};
static const GUID IID_IDCompositionEffectGroup_local =
    {0xa7929a74, 0xe6b2, 0x4bd6, {0x8b, 0x95, 0x40, 0x40, 0x11, 0x9c, 0xa3, 0x4d}};
static const GUID IID_IDCompositionTransform3D_local =
    {0x71185722, 0x246b, 0x41f2, {0xaa, 0xd1, 0x04, 0x43, 0xf7, 0xf4, 0xbf, 0xc2}};
static const GUID IID_IDCompositionTransform_local =
    {0xfd55faa7, 0x37e0, 0x4c20, {0x95, 0xd2, 0x9b, 0xe4, 0x5b, 0xc3, 0x3f, 0x55}};
static const GUID IID_IDCompositionTranslateTransform_local =
    {0x06791122, 0xc6f0, 0x417d, {0x83, 0x23, 0x26, 0x9e, 0x98, 0x7f, 0x59, 0x54}};
static const GUID IID_IDCompositionScaleTransform_local =
    {0x71fde914, 0x40ef, 0x45ef, {0xbd, 0x51, 0x68, 0xb0, 0x37, 0xc3, 0x39, 0xf9}};
static const GUID IID_IDCompositionRotateTransform_local =
    {0x641ed83c, 0xae96, 0x46c5, {0x90, 0xdc, 0x32, 0x77, 0x4c, 0xc5, 0xc6, 0xd5}};
static const GUID IID_IDCompositionSkewTransform_local =
    {0xe57aa735, 0xdcdb, 0x4c72, {0x9c, 0x61, 0x05, 0x91, 0xf5, 0x88, 0x89, 0xee}};
static const GUID IID_IDCompositionMatrixTransform_local =
    {0x16cdff07, 0xc503, 0x419c, {0x83, 0xf2, 0x09, 0x65, 0xc7, 0xaf, 0x1f, 0xa6}};
static const GUID IID_IDCompositionMatrixTransform3D_local =
    {0x4b3363f0, 0x643b, 0x41b7, {0xb6, 0xe0, 0xcc, 0xf2, 0x2d, 0x34, 0x46, 0x7c}};
static const GUID IID_IDCompositionTranslateTransform3D_local =
    {0x91636d4b, 0x9ba1, 0x4532, {0xaa, 0xf7, 0xe3, 0x34, 0x49, 0x94, 0xd7, 0x88}};
static const GUID IID_IDCompositionScaleTransform3D_local =
    {0x2a9e9ead, 0x364b, 0x4b15, {0xa7, 0xc4, 0xa1, 0x99, 0x7f, 0x78, 0xb3, 0x89}};
static const GUID IID_IDCompositionRotateTransform3D_local =
    {0xd8f5b23f, 0xd429, 0x4a91, {0xb5, 0x5a, 0xd2, 0xf4, 0x5f, 0xd7, 0x5b, 0x18}};
static const GUID IID_IDCompositionVisualPartner_local =
    {0x2c4eef28, 0x1bc0, 0x4736, {0xb7, 0xdd, 0xb6, 0x26, 0x92, 0xf9, 0xbd, 0x67}};
static const GUID IID_IDCompositionSurfaceFactory_local =
    {0xe334bc12, 0x3937, 0x4e02, {0x85, 0xeb, 0xfc, 0xf4, 0xeb, 0x30, 0xd2, 0xc8}};
static const GUID IID_IDCompositionDesktopDevicePartner6_local =
    {0xd14b6158, 0xc3fa, 0x4bce, {0x9c, 0x1f, 0xb6, 0x1d, 0x86, 0x65, 0xea, 0xb0}};
static const GUID IID_IDCompositionDeviceInternal2_local =
    {0x6b556968, 0x2d25, 0x11e2, {0x99, 0xf6, 0x8b, 0xc3, 0x60, 0x88, 0x70, 0x9b}};
static const GUID IID_IDCompositionAnimation_local =
    {0xcbfd91d9, 0x51b2, 0x45e4, {0xb3, 0xde, 0xd1, 0x9c, 0xcf, 0xb8, 0x63, 0xc5}};

#define DCOMP_CLIP_UNBOUNDED 16777216.0f
#define DCOMP_SECTION_BYTES (64u * 1024u)
#define DCOMP_VIRTUAL_MAX_SIZE (1u << 24)

#ifndef DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED
#define DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED ((HRESULT)0x88980800L)
#endif
#ifndef DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED
#define DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED  ((HRESULT)0x88980801L)
#endif
#ifndef DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED
#define DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED ((HRESULT)0x88980802L)
#endif

static UINT float_to_bits(float v)
{
    UINT bits;
    memcpy(&bits, &v, sizeof(bits));
    return bits;
}

static BOOL is_finite_float(float v)
{
    return (float_to_bits(v) & 0x7f800000u) != 0x7f800000u;
}

typedef struct IDCompositionDeviceInternal2
{
    const struct IDCompositionDeviceInternal2Vtbl *lpVtbl;
} IDCompositionDeviceInternal2;

typedef struct IDCompositionSurfaceFactory
{
    const struct IDCompositionSurfaceFactoryVtbl *lpVtbl;
} IDCompositionSurfaceFactory;

struct dcomp_device
{
    IDCompositionDevice IDCompositionDevice_iface;
    IDCompositionDevice3 IDCompositionDevice3_iface;
    IDCompositionDesktopDevice IDCompositionDesktopDevice_iface;
    IDCompositionDeviceInternal2 IDCompositionDeviceInternal2_iface;
    LONG refcount;
    IUnknown *rendering_device;
    CRITICAL_SECTION lock;
    UINT channel_id;
    UINT section_size;
    BYTE *section_base;
    UINT batch_used;
    UINT next_resource_id;
    UINT last_commit_id;
    UINT confirmed_commit_id;
    HANDLE commit_event;
    struct list targets;
    struct list surfaces;
    struct list anim_bindings;
    struct list dropped_tiles; /* of virtual surfaces, shown until the next commit */
};

struct dcomp_anim_binding
{
    struct list entry;
    UINT target_res_id;
    UINT target_prop;
    UINT anim_res_id;
};

struct dcomp_animation
{
    IDCompositionAnimation IDCompositionAnimation_iface;
    LONG refcount;
    struct dcomp_device *device;
    ULONGLONG begin_ns;
    ULONGLONG end_ns;
    BOOL has_end;
    float end_value;
    UINT seg_count;
    double last_offset;
    DCOMP_ANIM_SEGMENT segments[DCOMP_ANIM_MAX_SEGMENTS];
};

struct dcomp_rectangle_clip
{
    IDCompositionRectangleClip IDCompositionRectangleClip_iface;
    LONG refcount;
    struct dcomp_device *device;
    UINT res_id;
};

/* Every transform, 2D or 3D, starts with its interface so that one set of methods serves them all */
struct dcomp_transform
{
    const void *vtbl;
    LONG refcount;
    UINT kind; /* DCOMP_TRANSFORM_* */
    struct dcomp_device *device;
    UINT res_id;
    struct dcomp_transform **members;
    UINT member_count;
};

struct dcomp_effect_group
{
    IDCompositionEffectGroup IDCompositionEffectGroup_iface;
    LONG refcount;
    struct dcomp_device *device;
    UINT res_id;
    struct dcomp_transform *transform3d;
};

/* The buffers a surface had before it was resized, until the compositor has let go of them */
struct dcomp_retired_buffer
{
    struct list entry;
    ID3D11Texture2D *texture;
    HANDLE release_event;
};

struct dcomp_surface
{
    IDCompositionSurface IDCompositionSurface_iface;
    ILiberNTCompositionSurface ILiberNTCompositionSurface_iface;
    struct list retired;
    LONG refcount;
    struct dcomp_device *device;
    struct list entry;
    UINT res_id;
    ULONGLONG surface_token;
    UINT width;
    UINT height;
    DXGI_FORMAT format;
    DXGI_ALPHA_MODE alpha_mode;
    LUID adapter_luid;
    ID3D11Device *d3d_device;
    ID3D11DeviceContext *d3d_context;
    ID3D11Texture2D *textures[2];
    ULONG shared_handles[2];
    HANDLE release_events[2];
    UINT back_index;
    BOOL has_published;
    BOOL dirty;
    ID2D1Device *d2d_device;
    ID2D1DeviceContext *d2d_context;
    BOOL drawing;
    BOOL suspended;
    BOOL d2d_drawing;
};

struct dcomp_virtual_tile
{
    struct list entry;
    const struct dcomp_virtual_surface *owner;
    UINT column;
    UINT row;
    struct dcomp_surface *surface;
};

struct dcomp_virtual_surface
{
    IDCompositionVirtualSurface IDCompositionVirtualSurface_iface;
    LONG refcount;
    struct dcomp_device *device;
    IUnknown *rendering_device;
    UINT res_id;
    UINT width;
    UINT height;
    DXGI_FORMAT format;
    DXGI_ALPHA_MODE alpha_mode;
    struct list tiles;
    struct dcomp_surface *scratch; /* what the caller draws on */
    HRGN drawn;                    /* of a surface without alpha, which shows nothing elsewhere */
    RECT update;
    BOOL drawing;
    BOOL suspended;
};

/* What a composition surface handle or a window shows */
struct dcomp_wrapped_surface
{
    IUnknown IUnknown_iface;
    LONG refcount;
    struct dcomp_device *device;
    UINT res_id;
    ULONG thumbnail_id;
};

struct dcomp_visual
{
    IDCompositionVisual IDCompositionVisual_iface;
    LONG refcount;
    struct dcomp_device *device;
    UINT res_id;
    UINT content_surface_res_id;
    struct dcomp_target *target;
    IUnknown *content;
    struct dcomp_visual *parent;
    struct list entry;
    struct list children;
    struct dcomp_rectangle_clip *clip_object;
    struct dcomp_transform *transform_object;
    struct dcomp_effect_group *effect_object;
    struct dcomp_transform *effect_transform_object;
    IUnknown *filter_effect_object;
    BOOL wheel_attached;
    BOOL drag_attached;
};

struct dcomp_target
{
    IDCompositionTarget IDCompositionTarget_iface;
    LONG refcount;
    struct dcomp_device *device;
    struct list entry;
    UINT res_id;
    ULONG binding_id;
    IDCompositionVisual *root;
    HWND window;
    BOOL topmost;
};

/* The setters of translate, scale, rotate and skew transforms, as many as the longest of them has */
struct dcomp_transform_values_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *iface);
    ULONG (STDMETHODCALLTYPE *Release)(void *iface);
    struct
    {
        HRESULT (STDMETHODCALLTYPE *animate)(void *iface, IDCompositionAnimation *animation);
        HRESULT (STDMETHODCALLTYPE *set)(void *iface, float value);
    } values[7];
};

static const IDCompositionDeviceVtbl dcomp_device_vtbl;
static const IDCompositionDevice3Vtbl dcomp_device3_vtbl;
struct dcomp_device_partner_vtbl
{
    IDCompositionDesktopDeviceVtbl desktop;
    HRESULT (STDMETHODCALLTYPE *CreateSharedResource)(IDCompositionDesktopDevice *iface, REFIID iid, void **out);
    HRESULT (STDMETHODCALLTYPE *OpenSharedResourceHandle)(IDCompositionDesktopDevice *iface, IUnknown *resource, void **out);
    HRESULT (STDMETHODCALLTYPE *OpenSharedResource)(IDCompositionDesktopDevice *iface, HANDLE handle, REFIID iid, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateAnimationTrigger)(IDCompositionDesktopDevice *iface, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateGradientSurface)(IDCompositionDesktopDevice *iface, UINT width, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, UINT extend, IDCompositionSurface **out, UINT *offset);
    HRESULT (STDMETHODCALLTYPE *EnableWhitePixelOptimization)(IDCompositionDesktopDevice *iface, BOOL enable);
    HRESULT (STDMETHODCALLTYPE *OfferSurfaceResources)(IDCompositionDesktopDevice *iface);
    HRESULT (STDMETHODCALLTYPE *ReclaimSurfaceResources)(IDCompositionDesktopDevice *iface, BOOL *discarded);
    HRESULT (STDMETHODCALLTYPE *DisableD2DStatePreservation)(IDCompositionDesktopDevice *iface);
    HRESULT (STDMETHODCALLTYPE *Flush)(IDCompositionDesktopDevice *iface);
    HRESULT (STDMETHODCALLTYPE *CreateSurfaceFromVisualSnapshot)(IDCompositionDesktopDevice *iface, IUnknown *visual, UINT width, UINT height, BOOLEAN flag, void *matrix, IUnknown **out);
    HRESULT (STDMETHODCALLTYPE *CreateInteraction)(IDCompositionDesktopDevice *iface, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateTouchInteractionConfiguration)(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateTouchpadInteractionConfiguration)(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out);
    HRESULT (STDMETHODCALLTYPE *CreatePenInteractionConfiguration)(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateMouseInteractionConfiguration)(IDCompositionDesktopDevice *iface, UINT type, void **out);
    HRESULT (STDMETHODCALLTYPE *OpenSharedResourceWithOption)(IDCompositionDesktopDevice *iface, HANDLE handle, BOOL option, REFIID iid, void **out);
    HRESULT (STDMETHODCALLTYPE *CreateDesktopTree)(IDCompositionDesktopDevice *iface, LUID adapter, void **out);
    HRESULT (STDMETHODCALLTYPE *GetCurrentBatchID)(IDCompositionDesktopDevice *iface, ULONG *id);
    HRESULT (STDMETHODCALLTYPE *GetLastConfirmedBatchId)(IDCompositionDesktopDevice *iface, ULONG *id);
};

struct IDCompositionDeviceInternal2Vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDCompositionDeviceInternal2 *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDCompositionDeviceInternal2 *iface);
    ULONG (STDMETHODCALLTYPE *Release)(IDCompositionDeviceInternal2 *iface);
    HRESULT (STDMETHODCALLTYPE *HintSize)(IDCompositionDeviceInternal2 *iface, UINT width, UINT height);
    HRESULT (STDMETHODCALLTYPE *HintTiles)(IDCompositionDeviceInternal2 *iface, const RECT *tiles, UINT count);
    HRESULT (STDMETHODCALLTYPE *SetCommitCompletionEvent)(IDCompositionDeviceInternal2 *iface, HANDLE event);
    HRESULT (STDMETHODCALLTYPE *TelemetrySetApplicationId)(IDCompositionDeviceInternal2 *iface, USHORT length, const WCHAR *id);
    HRESULT (STDMETHODCALLTYPE *GetCurrentBatchId)(IDCompositionDeviceInternal2 *iface, ULONG *id);
    HRESULT (STDMETHODCALLTYPE *GetFrameIdFromBatchId)(IDCompositionDeviceInternal2 *iface, ULONG id, ULONGLONG *frame);
    HRESULT (STDMETHODCALLTYPE *CreateCaptureController)(IDCompositionDeviceInternal2 *iface, void **out);
};

static const struct dcomp_device_partner_vtbl dcomp_desktop_device_vtbl;
static const struct IDCompositionDeviceInternal2Vtbl dcomp_internal_vtbl;
static const IDCompositionTargetVtbl dcomp_target_vtbl;
static const IDCompositionVisualVtbl dcomp_visual_vtbl;
static const IDCompositionSurfaceVtbl dcomp_surface_vtbl;
static const IDCompositionVirtualSurfaceVtbl dcomp_virtual_surface_vtbl;
static const IUnknownVtbl dcomp_wrapped_surface_vtbl;
static const IDCompositionRectangleClipVtbl dcomp_rectangle_clip_vtbl;
static const struct dcomp_transform_values_vtbl dcomp_transform_values_vtbl;
static const IDCompositionMatrixTransformVtbl dcomp_matrix_transform_vtbl;
static const IDCompositionMatrixTransform3DVtbl dcomp_matrix_transform3d_vtbl;
static const struct dcomp_transform_values_vtbl dcomp_transform_group_vtbl;
static const IDCompositionEffectGroupVtbl dcomp_effect_group_vtbl;
static const IDCompositionAnimationVtbl dcomp_animation_vtbl;


static inline struct dcomp_device *impl_from_IDCompositionDevice(IDCompositionDevice *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_device, IDCompositionDevice_iface);
}

static inline struct dcomp_device *impl_from_IDCompositionDevice3(IDCompositionDevice3 *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_device, IDCompositionDevice3_iface);
}

static inline struct dcomp_device *impl_from_IDCompositionDesktopDevice(IDCompositionDesktopDevice *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_device, IDCompositionDesktopDevice_iface);
}

static inline struct dcomp_target *impl_from_IDCompositionTarget(IDCompositionTarget *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_target, IDCompositionTarget_iface);
}

static inline struct dcomp_visual *impl_from_IDCompositionVisual(IDCompositionVisual *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_visual, IDCompositionVisual_iface);
}

static inline struct dcomp_surface *impl_from_IDCompositionSurface(IDCompositionSurface *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_surface, IDCompositionSurface_iface);
}

static inline struct dcomp_rectangle_clip *impl_from_IDCompositionRectangleClip(IDCompositionRectangleClip *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_rectangle_clip, IDCompositionRectangleClip_iface);
}

static inline struct dcomp_effect_group *impl_from_IDCompositionEffectGroup(IDCompositionEffectGroup *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_effect_group, IDCompositionEffectGroup_iface);
}

static inline struct dcomp_animation *impl_from_IDCompositionAnimation(IDCompositionAnimation *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_animation, IDCompositionAnimation_iface);
}

static struct dcomp_transform *dcomp_transform_from_unknown(void *iface)
{
    const void *vtbl;

    if (!iface)
        return NULL;
    vtbl = *(const void *const *)iface;
    if (vtbl == &dcomp_transform_values_vtbl || vtbl == &dcomp_transform_group_vtbl ||
        vtbl == &dcomp_matrix_transform_vtbl || vtbl == &dcomp_matrix_transform3d_vtbl)
        return (struct dcomp_transform *)iface;
    return NULL;
}

static BOOL dcomp_transform_is_3d(const struct dcomp_transform *tr)
{
    return tr->kind >= DCOMP_TRANSFORM_MATRIX_3D;
}

static HRESULT dcomp_channel_flush_locked(struct dcomp_device *device)
{
    UINT count = 0;
    BOOLEAN state = FALSE;
    LONG status;

    if (!device->channel_id || !device->batch_used)
        return S_OK;
    status = NtDCompositionProcessChannelBatchBuffer(device->channel_id, device->batch_used, &count, &state);
    device->batch_used = 0;
    return status >= 0 ? S_OK : HRESULT_FROM_NT(status);
}

static HRESULT dcomp_channel_write_locked(struct dcomp_device *device, const void *cmd, UINT bytes)
{
    HRESULT hr;

    if (!device->channel_id || !device->section_base)
        return S_OK;
    if (bytes > device->section_size)
        return E_OUTOFMEMORY;
    if (device->batch_used + bytes > device->section_size)
    {
        hr = dcomp_channel_flush_locked(device);
        if (FAILED(hr))
            return hr;
    }
    memcpy(device->section_base + device->batch_used, cmd, bytes);
    device->batch_used += bytes;
    return S_OK;
}

static HRESULT dcomp_channel_write(struct dcomp_device *device, const void *cmd, UINT bytes)
{
    HRESULT hr;

    EnterCriticalSection(&device->lock);
    hr = dcomp_channel_write_locked(device, cmd, bytes);
    LeaveCriticalSection(&device->lock);
    return hr;
}

HRESULT dcomp_channel_create_resource(struct dcomp_device *device, UINT type, UINT *out_id)
{
    UINT cmd[4];
    HRESULT hr;

    EnterCriticalSection(&device->lock);
    *out_id = ++device->next_resource_id;
    cmd[0] = DCompCommandCreateResource;
    cmd[1] = *out_id;
    cmd[2] = type;
    cmd[3] = 0;
    hr = dcomp_channel_write_locked(device, cmd, sizeof(cmd));
    LeaveCriticalSection(&device->lock);
    return hr;
}

static void dcomp_channel_release_raw(struct dcomp_device *device, UINT res_id)
{
    UINT cmd[2];

    if (!res_id)
        return;
    cmd[0] = DCompCommandReleaseResource;
    cmd[1] = res_id;
    (void)dcomp_channel_write(device, cmd, sizeof(cmd));
}

static void dcomp_channel_unbind_animation_range(struct dcomp_device *device, UINT target_res_id,
        UINT prop_min, UINT prop_max)
{
    struct dcomp_anim_binding *cur, *next;
    struct list unbound;

    if (!target_res_id)
        return;
    list_init(&unbound);
    EnterCriticalSection(&device->lock);
    LIST_FOR_EACH_ENTRY_SAFE(cur, next, &device->anim_bindings, struct dcomp_anim_binding, entry)
    {
        if (cur->target_res_id == target_res_id &&
            cur->target_prop >= prop_min && cur->target_prop <= prop_max)
        {
            list_remove(&cur->entry);
            list_add_tail(&unbound, &cur->entry);
        }
    }
    LeaveCriticalSection(&device->lock);
    LIST_FOR_EACH_ENTRY_SAFE(cur, next, &unbound, struct dcomp_anim_binding, entry)
    {
        dcomp_channel_release_raw(device, cur->anim_res_id);
        free(cur);
    }
}

void dcomp_channel_release_resource(struct dcomp_device *device, UINT res_id)
{
    if (!res_id)
        return;
    dcomp_channel_unbind_animation_range(device, res_id, 0, ~0u);
    dcomp_channel_release_raw(device, res_id);
}

static HRESULT dcomp_channel_set_token(struct dcomp_device *device, UINT res_id, ULONGLONG token)
{
    UINT cmd[4] = {DCompCommandSetSurfaceToken, res_id, (UINT)token, (UINT)(token >> 32)};
    return dcomp_channel_write(device, cmd, sizeof(cmd));
}

static HRESULT dcomp_channel_set_float(struct dcomp_device *device, UINT res_id, UINT prop, float val)
{
    UINT cmd[4] = {DCompCommandSetFloatProperty, res_id, prop, float_to_bits(val)};
    return dcomp_channel_write(device, cmd, sizeof(cmd));
}

static HRESULT dcomp_channel_set_int(struct dcomp_device *device, UINT res_id, UINT prop, ULONGLONG val)
{
    UINT cmd[6];
    cmd[0] = DCompCommandSetIntegerProperty;
    cmd[1] = res_id;
    cmd[2] = prop;
    cmd[3] = 0;
    memcpy(&cmd[4], &val, sizeof(val));
    return dcomp_channel_write(device, cmd, sizeof(cmd));
}

static HRESULT dcomp_channel_set_ref(struct dcomp_device *device, UINT res_id, UINT prop, UINT target_id)
{
    UINT cmd[4] = {DCompCommandSetReferenceProperty, res_id, prop, target_id};
    return dcomp_channel_write(device, cmd, sizeof(cmd));
}

static HRESULT dcomp_channel_set_float_array(struct dcomp_device *device, UINT res_id, UINT prop,
        UINT count, const float *values)
{
    UINT cmd[20];
    UINT i;

    if (count > 16)
        return E_INVALIDARG;
    cmd[0] = DCompCommandSetFloatArray;
    cmd[1] = res_id;
    cmd[2] = prop;
    cmd[3] = count;
    for (i = 0; i < count; ++i)
        cmd[4 + i] = float_to_bits(values[i]);
    return dcomp_channel_write(device, cmd, (4 + count) * sizeof(UINT));
}

HRESULT dcomp_channel_set_parameters(struct dcomp_device *device, UINT res_id, UINT first,
        UINT count, const void *values)
{
    UINT inline_cmd[4 + 32], *cmd = inline_cmd;
    HRESULT hr;

    if (!count || count > DCOMP_MAX_PARAMETERS)
        return E_INVALIDARG;
    if (count > ARRAYSIZE(inline_cmd) - 4 && !(cmd = malloc((4 + count) * sizeof(*cmd))))
        return E_OUTOFMEMORY;
    dcomp_channel_unbind_animation_range(device, res_id, DCOMP_ANIM_PROP_PARAMETER + first,
            DCOMP_ANIM_PROP_PARAMETER + first + count - 1);
    cmd[0] = DCompCommandSetParameters;
    cmd[1] = res_id;
    cmd[2] = first;
    cmd[3] = count;
    memcpy(&cmd[4], values, count * sizeof(*cmd));
    hr = dcomp_channel_write(device, cmd, (4 + count) * sizeof(*cmd));
    if (cmd != inline_cmd)
        free(cmd);
    return hr;
}

static HRESULT dcomp_channel_set_parameter(struct dcomp_device *device, UINT res_id, UINT index, UINT value)
{
    return dcomp_channel_set_parameters(device, res_id, index, 1, &value);
}

HRESULT dcomp_channel_set_finite(struct dcomp_device *device, UINT res_id, UINT index, UINT count,
        const float *values)
{
    UINT i;

    for (i = 0; i < count; ++i)
        if (!is_finite_float(values[i]))
            return E_INVALIDARG;
    return dcomp_channel_set_parameters(device, res_id, index, count, values);
}

HRESULT dcomp_channel_set_list(struct dcomp_device *device, UINT res_id, UINT count, const UINT *ids)
{
    UINT *cmd;
    HRESULT hr;

    if (count > DCOMP_MAX_LIST)
        return E_INVALIDARG;
    if (!(cmd = malloc((3 + count) * sizeof(*cmd))))
        return E_OUTOFMEMORY;
    cmd[0] = DCompCommandSetList;
    cmd[1] = res_id;
    cmd[2] = count;
    if (count)
        memcpy(&cmd[3], ids, count * sizeof(*ids));
    hr = dcomp_channel_write(device, cmd, (3 + count) * sizeof(*cmd));
    free(cmd);
    return hr;
}

HRESULT dcomp_channel_bind_animation(struct dcomp_device *device, UINT target_res_id,
        UINT target_prop, IDCompositionAnimation *animation)
{
    struct dcomp_animation *anim;
    struct dcomp_anim_binding *binding = NULL, *cur;
    UINT anim_res_id = 0;
    BYTE buf[40 + DCOMP_ANIM_MAX_SEGMENTS * sizeof(DCOMP_ANIM_SEGMENT)];
    UINT *cmd = (UINT *)buf;
    HRESULT hr;

    if (!animation)
        return E_INVALIDARG;
    if (animation->lpVtbl != &dcomp_animation_vtbl)
        return E_INVALIDARG;
    anim = impl_from_IDCompositionAnimation(animation);
    if (anim->device != device || anim->seg_count == 0)
        return E_INVALIDARG;

    EnterCriticalSection(&device->lock);
    LIST_FOR_EACH_ENTRY(cur, &device->anim_bindings, struct dcomp_anim_binding, entry)
    {
        if (cur->target_res_id == target_res_id && cur->target_prop == target_prop)
        {
            binding = cur;
            anim_res_id = cur->anim_res_id;
            break;
        }
    }
    LeaveCriticalSection(&device->lock);

    if (!anim_res_id)
    {
        binding = calloc(1, sizeof(*binding));
        if (!binding)
            return E_OUTOFMEMORY;
        hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_ANIMATION, &anim_res_id);
        if (FAILED(hr))
        {
            free(binding);
            return hr;
        }
        binding->target_res_id = target_res_id;
        binding->target_prop = target_prop;
        binding->anim_res_id = anim_res_id;
        EnterCriticalSection(&device->lock);
        list_add_tail(&device->anim_bindings, &binding->entry);
        LeaveCriticalSection(&device->lock);
    }

    cmd[0] = DCompCommandSetAnimation;
    cmd[1] = anim_res_id;
    cmd[2] = target_res_id;
    cmd[3] = target_prop;
    cmd[4] = (UINT)(anim->begin_ns & 0xffffffffu);
    cmd[5] = (UINT)(anim->begin_ns >> 32);
    cmd[6] = (UINT)(anim->end_ns & 0xffffffffu);
    cmd[7] = (UINT)(anim->end_ns >> 32);
    cmd[8] = anim->has_end ? 1u : 0u;
    cmd[9] = anim->seg_count;
    memcpy(buf + 40, anim->segments, anim->seg_count * sizeof(DCOMP_ANIM_SEGMENT));
    return dcomp_channel_write(device, buf, 40 + anim->seg_count * sizeof(DCOMP_ANIM_SEGMENT));
}

/* ==================== IDCompositionAnimation ==================== */

static HRESULT STDMETHODCALLTYPE dcomp_animation_QueryInterface(IDCompositionAnimation *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionAnimation_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_animation_AddRef(IDCompositionAnimation *iface)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    return InterlockedIncrement(&anim->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_animation_Release(IDCompositionAnimation *iface)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    ULONG refcount = InterlockedDecrement(&anim->refcount);

    if (!refcount)
    {
        dcomp_device_release(anim->device);
        free(anim);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_Reset(IDCompositionAnimation *iface)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);

    anim->begin_ns = 0;
    anim->end_ns = 0;
    anim->has_end = FALSE;
    anim->end_value = 0.0f;
    anim->seg_count = 0;
    anim->last_offset = -1.0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_SetAbsoluteBeginTime(IDCompositionAnimation *iface,
        LARGE_INTEGER time)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    LARGE_INTEGER now, freq;

    if (time.QuadPart <= 0)
    {
        anim->begin_ns = 0;
        return S_OK;
    }
    if (QueryPerformanceCounter(&now) && QueryPerformanceFrequency(&freq) && freq.QuadPart > 0 &&
        time.QuadPart > now.QuadPart)
    {
        double delta = (double)(time.QuadPart - now.QuadPart) / (double)freq.QuadPart;
        anim->begin_ns = (ULONGLONG)(delta * 1e9);
    }
    else
    {
        anim->begin_ns = 0;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_AddCubic(IDCompositionAnimation *iface,
        double offset, float c0, float c1, float c2, float c3)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    DCOMP_ANIM_SEGMENT *seg;

    if (offset < 0.0 || offset <= anim->last_offset || anim->has_end ||
        !is_finite_float(c0) || !is_finite_float(c1) || !is_finite_float(c2) || !is_finite_float(c3))
        return E_INVALIDARG;
    if (anim->seg_count >= DCOMP_ANIM_MAX_SEGMENTS)
        return E_OUTOFMEMORY;

    seg = &anim->segments[anim->seg_count++];
    seg->Type = DCOMP_ANIM_SEG_CUBIC;
    seg->BeginOffset = (float)offset;
    seg->Param0 = c0;
    seg->Param1 = c1;
    seg->Param2 = c2;
    seg->Param3 = c3;
    anim->last_offset = offset;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_AddSinusoidal(IDCompositionAnimation *iface,
        double offset, float bias, float amplitude, float frequency, float phase)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    DCOMP_ANIM_SEGMENT *seg;

    if (offset < 0.0 || offset <= anim->last_offset || anim->has_end ||
        !is_finite_float(bias) || !is_finite_float(amplitude) ||
        !is_finite_float(frequency) || !is_finite_float(phase))
        return E_INVALIDARG;
    if (anim->seg_count >= DCOMP_ANIM_MAX_SEGMENTS)
        return E_OUTOFMEMORY;

    seg = &anim->segments[anim->seg_count++];
    seg->Type = DCOMP_ANIM_SEG_SINUSOIDAL;
    seg->BeginOffset = (float)offset;
    seg->Param0 = bias;
    seg->Param1 = amplitude;
    seg->Param2 = frequency;
    seg->Param3 = phase;
    anim->last_offset = offset;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_AddRepeat(IDCompositionAnimation *iface,
        double offset, double duration)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    DCOMP_ANIM_SEGMENT *seg;

    if (offset <= 0.0 || duration <= 0.0 || duration > offset || offset <= anim->last_offset || anim->has_end)
        return E_INVALIDARG;
    if (anim->seg_count >= DCOMP_ANIM_MAX_SEGMENTS)
        return E_OUTOFMEMORY;

    seg = &anim->segments[anim->seg_count++];
    seg->Type = DCOMP_ANIM_SEG_REPEAT;
    seg->BeginOffset = (float)offset;
    seg->Param0 = (float)duration;
    seg->Param1 = seg->Param2 = seg->Param3 = 0.0f;
    anim->last_offset = offset;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_animation_End(IDCompositionAnimation *iface,
        double offset, float value)
{
    struct dcomp_animation *anim = impl_from_IDCompositionAnimation(iface);
    DCOMP_ANIM_SEGMENT *seg;

    if (offset < 0.0 || offset <= anim->last_offset || anim->has_end || !is_finite_float(value))
        return E_INVALIDARG;
    if (anim->seg_count >= DCOMP_ANIM_MAX_SEGMENTS)
        return E_OUTOFMEMORY;

    seg = &anim->segments[anim->seg_count++];
    seg->Type = DCOMP_ANIM_SEG_CUBIC;
    seg->BeginOffset = (float)offset;
    seg->Param0 = value;
    seg->Param1 = seg->Param2 = seg->Param3 = 0.0f;
    anim->end_ns = (ULONGLONG)(offset * 1e9);
    anim->has_end = TRUE;
    anim->end_value = value;
    anim->last_offset = offset;
    return S_OK;
}

static const IDCompositionAnimationVtbl dcomp_animation_vtbl =
{
    dcomp_animation_QueryInterface,
    dcomp_animation_AddRef,
    dcomp_animation_Release,
    dcomp_animation_Reset,
    dcomp_animation_SetAbsoluteBeginTime,
    dcomp_animation_AddCubic,
    dcomp_animation_AddSinusoidal,
    dcomp_animation_AddRepeat,
    dcomp_animation_End,
};

/* ==================== IDCompositionRectangleClip ==================== */

static HRESULT STDMETHODCALLTYPE dcomp_rectangle_clip_QueryInterface(IDCompositionRectangleClip *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionClip_local) ||
        IsEqualGUID(iid, &IID_IDCompositionRectangleClip_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_rectangle_clip_AddRef(IDCompositionRectangleClip *iface)
{
    struct dcomp_rectangle_clip *clip = impl_from_IDCompositionRectangleClip(iface);
    return InterlockedIncrement(&clip->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_rectangle_clip_Release(IDCompositionRectangleClip *iface)
{
    struct dcomp_rectangle_clip *clip = impl_from_IDCompositionRectangleClip(iface);
    ULONG refcount = InterlockedDecrement(&clip->refcount);

    if (!refcount)
    {
        dcomp_channel_release_resource(clip->device, clip->res_id);
        dcomp_device_release(clip->device);
        free(clip);
    }
    return refcount;
}

#define DCOMP_CLIP_SETTER(name, index, minimum) \
    static HRESULT STDMETHODCALLTYPE dcomp_rectangle_clip_Set##name##Animation( \
            IDCompositionRectangleClip *iface, IDCompositionAnimation *animation) \
    { \
        struct dcomp_rectangle_clip *clip = impl_from_IDCompositionRectangleClip(iface); \
        return dcomp_channel_bind_animation(clip->device, clip->res_id, DCOMP_ANIM_PROP_PARAMETER + (index), animation); \
    } \
    static HRESULT STDMETHODCALLTYPE dcomp_rectangle_clip_Set##name( \
            IDCompositionRectangleClip *iface, float value) \
    { \
        struct dcomp_rectangle_clip *clip = impl_from_IDCompositionRectangleClip(iface); \
        if (value < (minimum)) return E_INVALIDARG; \
        return dcomp_channel_set_finite(clip->device, clip->res_id, index, 1, &value); \
    }

DCOMP_CLIP_SETTER(Left, DCOMP_PARAM_CLIP_RECT + 0, -FLT_MAX)
DCOMP_CLIP_SETTER(Top, DCOMP_PARAM_CLIP_RECT + 1, -FLT_MAX)
DCOMP_CLIP_SETTER(Right, DCOMP_PARAM_CLIP_RECT + 2, -FLT_MAX)
DCOMP_CLIP_SETTER(Bottom, DCOMP_PARAM_CLIP_RECT + 3, -FLT_MAX)
DCOMP_CLIP_SETTER(TopLeftRadiusX, DCOMP_PARAM_CLIP_RADII + 0, 0.0f)
DCOMP_CLIP_SETTER(TopLeftRadiusY, DCOMP_PARAM_CLIP_RADII + 1, 0.0f)
DCOMP_CLIP_SETTER(TopRightRadiusX, DCOMP_PARAM_CLIP_RADII + 2, 0.0f)
DCOMP_CLIP_SETTER(TopRightRadiusY, DCOMP_PARAM_CLIP_RADII + 3, 0.0f)
DCOMP_CLIP_SETTER(BottomLeftRadiusX, DCOMP_PARAM_CLIP_RADII + 4, 0.0f)
DCOMP_CLIP_SETTER(BottomLeftRadiusY, DCOMP_PARAM_CLIP_RADII + 5, 0.0f)
DCOMP_CLIP_SETTER(BottomRightRadiusX, DCOMP_PARAM_CLIP_RADII + 6, 0.0f)
DCOMP_CLIP_SETTER(BottomRightRadiusY, DCOMP_PARAM_CLIP_RADII + 7, 0.0f)

static const IDCompositionRectangleClipVtbl dcomp_rectangle_clip_vtbl =
{
    dcomp_rectangle_clip_QueryInterface,
    dcomp_rectangle_clip_AddRef,
    dcomp_rectangle_clip_Release,
    dcomp_rectangle_clip_SetLeftAnimation,
    dcomp_rectangle_clip_SetLeft,
    dcomp_rectangle_clip_SetTopAnimation,
    dcomp_rectangle_clip_SetTop,
    dcomp_rectangle_clip_SetRightAnimation,
    dcomp_rectangle_clip_SetRight,
    dcomp_rectangle_clip_SetBottomAnimation,
    dcomp_rectangle_clip_SetBottom,
    dcomp_rectangle_clip_SetTopLeftRadiusXAnimation,
    dcomp_rectangle_clip_SetTopLeftRadiusX,
    dcomp_rectangle_clip_SetTopLeftRadiusYAnimation,
    dcomp_rectangle_clip_SetTopLeftRadiusY,
    dcomp_rectangle_clip_SetTopRightRadiusXAnimation,
    dcomp_rectangle_clip_SetTopRightRadiusX,
    dcomp_rectangle_clip_SetTopRightRadiusYAnimation,
    dcomp_rectangle_clip_SetTopRightRadiusY,
    dcomp_rectangle_clip_SetBottomLeftRadiusXAnimation,
    dcomp_rectangle_clip_SetBottomLeftRadiusX,
    dcomp_rectangle_clip_SetBottomLeftRadiusYAnimation,
    dcomp_rectangle_clip_SetBottomLeftRadiusY,
    dcomp_rectangle_clip_SetBottomRightRadiusXAnimation,
    dcomp_rectangle_clip_SetBottomRightRadiusX,
    dcomp_rectangle_clip_SetBottomRightRadiusYAnimation,
    dcomp_rectangle_clip_SetBottomRightRadiusY,
};

/* ==================== Transforms (2D & 3D) ==================== */

static const struct
{
    const GUID *iid;
    UINT value_count;
    float defaults[16];
}
dcomp_transform_kinds[] =
{
    [DCOMP_TRANSFORM_MATRIX] = {&IID_IDCompositionMatrixTransform_local, 6, {1.0f, 0.0f, 0.0f, 1.0f}},
    [DCOMP_TRANSFORM_TRANSLATE] = {&IID_IDCompositionTranslateTransform_local, 2},
    [DCOMP_TRANSFORM_SCALE] = {&IID_IDCompositionScaleTransform_local, 4, {1.0f, 1.0f}},
    [DCOMP_TRANSFORM_ROTATE] = {&IID_IDCompositionRotateTransform_local, 3},
    [DCOMP_TRANSFORM_SKEW] = {&IID_IDCompositionSkewTransform_local, 4},
    [DCOMP_TRANSFORM_GROUP] = {&IID_IDCompositionTransform_local, 0},
    [DCOMP_TRANSFORM_MATRIX_3D] = {&IID_IDCompositionMatrixTransform3D_local, 16,
            {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}},
    [DCOMP_TRANSFORM_TRANSLATE_3D] = {&IID_IDCompositionTranslateTransform3D_local, 3},
    [DCOMP_TRANSFORM_SCALE_3D] = {&IID_IDCompositionScaleTransform3D_local, 6, {1.0f, 1.0f, 1.0f}},
    [DCOMP_TRANSFORM_ROTATE_3D] = {&IID_IDCompositionRotateTransform3D_local, 7, {0.0f, 0.0f, 0.0f, 1.0f}},
    [DCOMP_TRANSFORM_GROUP_3D] = {&IID_IDCompositionTransform3D_local, 0},
};

static ULONG dcomp_transform_addref(struct dcomp_transform *tr)
{
    return InterlockedIncrement(&tr->refcount);
}

static ULONG dcomp_transform_release(struct dcomp_transform *tr)
{
    ULONG refcount = InterlockedDecrement(&tr->refcount);

    if (!refcount)
    {
        UINT i;

        dcomp_channel_release_resource(tr->device, tr->res_id);
        for (i = 0; i < tr->member_count; ++i)
            dcomp_transform_release(tr->members[i]);
        free(tr->members);
        dcomp_device_release(tr->device);
        free(tr);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_tr_QueryInterface(void *iface, REFIID iid, void **out)
{
    struct dcomp_transform *tr = iface;

    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!IsEqualGUID(iid, &IID_IUnknown) && !IsEqualGUID(iid, &IID_IDCompositionEffect_local) &&
        !IsEqualGUID(iid, &IID_IDCompositionTransform3D_local) &&
        !IsEqualGUID(iid, dcomp_transform_kinds[tr->kind].iid) &&
        (dcomp_transform_is_3d(tr) || !IsEqualGUID(iid, &IID_IDCompositionTransform_local)))
        return E_NOINTERFACE;
    dcomp_transform_addref(tr);
    *out = tr;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE dcomp_tr_AddRef(void *iface)
{
    return dcomp_transform_addref(iface);
}

static ULONG STDMETHODCALLTYPE dcomp_tr_Release(void *iface)
{
    return dcomp_transform_release(iface);
}

static HRESULT dcomp_transform_animate(struct dcomp_transform *tr, UINT index, IDCompositionAnimation *animation)
{
    return dcomp_channel_bind_animation(tr->device, tr->res_id,
            DCOMP_ANIM_PROP_PARAMETER + DCOMP_PARAM_TRANSFORM_VALUES + index, animation);
}

static HRESULT dcomp_transform_set(struct dcomp_transform *tr, UINT index, UINT count, const float *values)
{
    return dcomp_channel_set_finite(tr->device, tr->res_id, DCOMP_PARAM_TRANSFORM_VALUES + index, count, values);
}

#define DCOMP_TRANSFORM_VALUE(index) \
    static HRESULT STDMETHODCALLTYPE dcomp_tr_animate_##index(void *iface, IDCompositionAnimation *animation) \
    { \
        return dcomp_transform_animate(iface, index, animation); \
    } \
    static HRESULT STDMETHODCALLTYPE dcomp_tr_set_##index(void *iface, float value) \
    { \
        return dcomp_transform_set(iface, index, 1, &value); \
    }

DCOMP_TRANSFORM_VALUE(0)
DCOMP_TRANSFORM_VALUE(1)
DCOMP_TRANSFORM_VALUE(2)
DCOMP_TRANSFORM_VALUE(3)
DCOMP_TRANSFORM_VALUE(4)
DCOMP_TRANSFORM_VALUE(5)
DCOMP_TRANSFORM_VALUE(6)

static const struct dcomp_transform_values_vtbl dcomp_transform_values_vtbl =
{
    dcomp_tr_QueryInterface,
    dcomp_tr_AddRef,
    dcomp_tr_Release,
    {
        {dcomp_tr_animate_0, dcomp_tr_set_0},
        {dcomp_tr_animate_1, dcomp_tr_set_1},
        {dcomp_tr_animate_2, dcomp_tr_set_2},
        {dcomp_tr_animate_3, dcomp_tr_set_3},
        {dcomp_tr_animate_4, dcomp_tr_set_4},
        {dcomp_tr_animate_5, dcomp_tr_set_5},
        {dcomp_tr_animate_6, dcomp_tr_set_6},
    }
};

static const struct dcomp_transform_values_vtbl dcomp_transform_group_vtbl =
{
    dcomp_tr_QueryInterface,
    dcomp_tr_AddRef,
    dcomp_tr_Release,
};

static HRESULT STDMETHODCALLTYPE dcomp_matrix_SetMatrix(IDCompositionMatrixTransform *iface, const void *matrix)
{
    return matrix ? dcomp_transform_set((struct dcomp_transform *)iface, 0, 6, matrix) : E_INVALIDARG;
}

static HRESULT STDMETHODCALLTYPE dcomp_matrix_SetElementAnim(IDCompositionMatrixTransform *iface,
        int row, int col, IDCompositionAnimation *anim)
{
    if (row < 0 || row > 2 || col < 0 || col > 1)
        return E_INVALIDARG;
    return dcomp_transform_animate((struct dcomp_transform *)iface, row * 2 + col, anim);
}

static HRESULT STDMETHODCALLTYPE dcomp_matrix_SetElement(IDCompositionMatrixTransform *iface,
        int row, int col, float value)
{
    if (row < 0 || row > 2 || col < 0 || col > 1)
        return E_INVALIDARG;
    return dcomp_transform_set((struct dcomp_transform *)iface, row * 2 + col, 1, &value);
}

static const IDCompositionMatrixTransformVtbl dcomp_matrix_transform_vtbl =
{
    (void *)dcomp_tr_QueryInterface,
    (void *)dcomp_tr_AddRef,
    (void *)dcomp_tr_Release,
    dcomp_matrix_SetMatrix,
    dcomp_matrix_SetElementAnim,
    dcomp_matrix_SetElement,
};

static HRESULT STDMETHODCALLTYPE dcomp_matrix3d_SetMatrix(IDCompositionMatrixTransform3D *iface, const void *matrix)
{
    return matrix ? dcomp_transform_set((struct dcomp_transform *)iface, 0, 16, matrix) : E_INVALIDARG;
}

static HRESULT STDMETHODCALLTYPE dcomp_matrix3d_SetElementAnim(IDCompositionMatrixTransform3D *iface,
        int row, int col, IDCompositionAnimation *anim)
{
    if (row < 0 || row > 3 || col < 0 || col > 3)
        return E_INVALIDARG;
    return dcomp_transform_animate((struct dcomp_transform *)iface, row * 4 + col, anim);
}

static HRESULT STDMETHODCALLTYPE dcomp_matrix3d_SetElement(IDCompositionMatrixTransform3D *iface,
        int row, int col, float value)
{
    if (row < 0 || row > 3 || col < 0 || col > 3)
        return E_INVALIDARG;
    return dcomp_transform_set((struct dcomp_transform *)iface, row * 4 + col, 1, &value);
}

static const IDCompositionMatrixTransform3DVtbl dcomp_matrix_transform3d_vtbl =
{
    (void *)dcomp_tr_QueryInterface,
    (void *)dcomp_tr_AddRef,
    (void *)dcomp_tr_Release,
    dcomp_matrix3d_SetMatrix,
    dcomp_matrix3d_SetElementAnim,
    dcomp_matrix3d_SetElement,
};

static HRESULT dcomp_create_transform(struct dcomp_device *device, UINT kind, void **out)
{
    struct dcomp_transform *tr;
    UINT values[DCOMP_PARAM_TRANSFORM_COUNT];
    HRESULT hr;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!(tr = calloc(1, sizeof(*tr))))
        return E_OUTOFMEMORY;

    tr->refcount = 1;
    tr->kind = kind;
    tr->device = device;
    dcomp_device_addref(device);
    switch (kind)
    {
        case DCOMP_TRANSFORM_MATRIX: tr->vtbl = &dcomp_matrix_transform_vtbl; break;
        case DCOMP_TRANSFORM_MATRIX_3D: tr->vtbl = &dcomp_matrix_transform3d_vtbl; break;
        case DCOMP_TRANSFORM_GROUP:
        case DCOMP_TRANSFORM_GROUP_3D: tr->vtbl = &dcomp_transform_group_vtbl; break;
        default: tr->vtbl = &dcomp_transform_values_vtbl; break;
    }

    values[DCOMP_PARAM_TRANSFORM_KIND] = kind;
    memcpy(&values[DCOMP_PARAM_TRANSFORM_VALUES], dcomp_transform_kinds[kind].defaults,
            sizeof(dcomp_transform_kinds[kind].defaults));
    hr = dcomp_channel_create_resource(device,
            dcomp_transform_is_3d(tr) ? DCOMP_RESOURCE_TRANSFORM_3D : DCOMP_RESOURCE_TRANSFORM_2D, &tr->res_id);
    if (SUCCEEDED(hr))
        hr = dcomp_channel_set_parameters(device, tr->res_id, 0,
                DCOMP_PARAM_TRANSFORM_VALUES + dcomp_transform_kinds[kind].value_count, values);
    if (FAILED(hr))
    {
        dcomp_transform_release(tr);
        return hr;
    }
    *out = tr;
    return S_OK;
}

/* The members stay alive and later changes to them show through the group */
static HRESULT dcomp_create_transform_group(struct dcomp_device *device, UINT kind, void *const *transforms,
        UINT count, void **out)
{
    struct dcomp_transform *group;
    UINT *ids;
    HRESULT hr;
    UINT i;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!transforms || count > DCOMP_MAX_LIST)
        return E_INVALIDARG;
    for (i = 0; i < count; ++i)
    {
        struct dcomp_transform *member = dcomp_transform_from_unknown(transforms[i]);

        if (!member || member->device != device || (kind == DCOMP_TRANSFORM_GROUP && dcomp_transform_is_3d(member)))
            return E_INVALIDARG;
    }
    if (FAILED(hr = dcomp_create_transform(device, kind, (void **)&group)))
        return hr;
    ids = calloc(count + 1, sizeof(*ids));
    group->members = calloc(count + 1, sizeof(*group->members));
    if (!ids || !group->members)
    {
        free(ids);
        dcomp_transform_release(group);
        return E_OUTOFMEMORY;
    }
    for (i = 0; i < count; ++i)
    {
        group->members[i] = transforms[i];
        dcomp_transform_addref(group->members[i]);
        ids[i] = group->members[i]->res_id;
    }
    group->member_count = count;
    hr = dcomp_channel_set_list(device, group->res_id, count, ids);
    free(ids);
    if (FAILED(hr))
    {
        dcomp_transform_release(group);
        return hr;
    }
    *out = group;
    return S_OK;
}

/* ==================== IDCompositionEffectGroup ==================== */

static HRESULT STDMETHODCALLTYPE dcomp_effect_group_QueryInterface(IDCompositionEffectGroup *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionEffect_local) ||
        IsEqualGUID(iid, &IID_IDCompositionEffectGroup_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_effect_group_AddRef(IDCompositionEffectGroup *iface)
{
    struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup(iface);
    return InterlockedIncrement(&eff->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_effect_group_Release(IDCompositionEffectGroup *iface)
{
    struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup(iface);
    ULONG refcount = InterlockedDecrement(&eff->refcount);

    if (!refcount)
    {
        if (eff->transform3d)
            dcomp_transform_release(eff->transform3d);
        dcomp_channel_release_resource(eff->device, eff->res_id);
        dcomp_device_release(eff->device);
        free(eff);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_effect_group_SetOpacityAnimation(IDCompositionEffectGroup *iface,
        IDCompositionAnimation *anim)
{
    struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup(iface);
    return dcomp_channel_bind_animation(eff->device, eff->res_id, DCOMP_ANIM_PROP_EFFECT_OPACITY, anim);
}

static HRESULT STDMETHODCALLTYPE dcomp_effect_group_SetOpacity(IDCompositionEffectGroup *iface, float opacity)
{
    struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup(iface);
    float params[8] = {0};

    if (!is_finite_float(opacity))
        return E_INVALIDARG;
    if (opacity < 0.0f) opacity = 0.0f;
    if (opacity > 1.0f) opacity = 1.0f;
    dcomp_channel_unbind_animation_range(eff->device, eff->res_id,
            DCOMP_ANIM_PROP_EFFECT_OPACITY, DCOMP_ANIM_PROP_EFFECT_OPACITY);
    params[0] = opacity;
    params[7] = 1.0f;
    return dcomp_channel_set_float_array(eff->device, eff->res_id, DCOMP_FARR_EFFECT_PARAMS, 8, params);
}

static HRESULT STDMETHODCALLTYPE dcomp_effect_group_SetTransform3D(IDCompositionEffectGroup *iface,
        IDCompositionTransform3D *transform)
{
    struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup(iface);
    struct dcomp_transform *tr = dcomp_transform_from_unknown(transform);

    if (transform && (!tr || tr->device != eff->device))
        return E_INVALIDARG;
    if (tr)
        dcomp_transform_addref(tr);
    if (eff->transform3d)
        dcomp_transform_release(eff->transform3d);
    eff->transform3d = tr;
    return dcomp_channel_set_ref(eff->device, eff->res_id, DCOMP_REF_EFFECT_TRANSFORM3D, tr ? tr->res_id : 0);
}

static const IDCompositionEffectGroupVtbl dcomp_effect_group_vtbl =
{
    dcomp_effect_group_QueryInterface,
    dcomp_effect_group_AddRef,
    dcomp_effect_group_Release,
    dcomp_effect_group_SetOpacityAnimation,
    dcomp_effect_group_SetOpacity,
    dcomp_effect_group_SetTransform3D,
};

/* ==================== IDCompositionSurface ==================== */

static HRESULT dcomp_surface_publish(struct dcomp_surface *surface)
{
    DWM_DCOMP_EXCHANGE req;
    UINT idx;
    NTSTATUS status;

    if (!surface->dirty || surface->drawing || !surface->surface_token)
        return S_OK;

    idx = surface->back_index;
    ID3D11DeviceContext_Flush(surface->d3d_context);

    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Op = DWM_DCOMP_OP_SURFACE_PUBLISH;
    req.SurfaceToken = surface->surface_token;
    req.AdapterLuid = surface->adapter_luid;
    req.GlobalShare = surface->shared_handles[idx];
    req.Info.Magic = DWM_DX_SURFACE_INFO_MAGIC;
    req.Info.Version = DWM_DX_SURFACE_INFO_VERSION_GPU;
    req.Info.Width = surface->width;
    req.Info.Height = surface->height;
    req.Info.Format = surface->format;
    req.Flags = DWM_DCOMP_SURFACE_RETAINED;
    if (surface->alpha_mode == DXGI_ALPHA_MODE_PREMULTIPLIED)
        req.Flags |= DWM_DCOMP_SURFACE_PREMULTIPLIED;
    else if (surface->alpha_mode == DXGI_ALPHA_MODE_STRAIGHT)
        req.Flags |= DWM_DCOMP_SURFACE_STRAIGHT_ALPHA;
    req.ReadyEvent = (ULONGLONG)(ULONG_PTR)surface->release_events[idx];

    ResetEvent(surface->release_events[idx]);
    status = (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
    if (status < 0)
    {
        SetEvent(surface->release_events[idx]);
        return HRESULT_FROM_NT(status);
    }

    surface->dirty = FALSE;
    surface->has_published = TRUE;
    surface->back_index = 1 - idx;
    return S_OK;
}

/* Frees the buffers that are released, or all of them once a time to wait for each is over */
static void dcomp_surface_free_retired(struct dcomp_surface *surface, DWORD timeout)
{
    struct dcomp_retired_buffer *buffer, *next;

    LIST_FOR_EACH_ENTRY_SAFE(buffer, next, &surface->retired, struct dcomp_retired_buffer, entry)
    {
        if (WaitForSingleObject(buffer->release_event, timeout) != WAIT_OBJECT_0 && !timeout)
            continue;
        list_remove(&buffer->entry);
        ID3D11Texture2D_Release(buffer->texture);
        CloseHandle(buffer->release_event);
        free(buffer);
    }
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_QueryInterface(IDCompositionSurface *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_ILiberNTCompositionSurface))
    {
        iface->lpVtbl->AddRef(iface);
        *out = &impl_from_IDCompositionSurface(iface)->ILiberNTCompositionSurface_iface;
        return S_OK;
    }
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionSurface_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_surface_AddRef(IDCompositionSurface *iface)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    return InterlockedIncrement(&surface->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_surface_Release(IDCompositionSurface *iface)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    ULONG refcount = InterlockedDecrement(&surface->refcount);

    if (!refcount)
    {
        UINT i;

        EnterCriticalSection(&surface->device->lock);
        list_remove(&surface->entry);
        LeaveCriticalSection(&surface->device->lock);

        if (surface->surface_token)
        {
            DWM_DCOMP_EXCHANGE req;
            memset(&req, 0, sizeof(req));
            req.StructSize = sizeof(req);
            req.Op = DWM_DCOMP_OP_SURFACE_DESTROY;
            req.SurfaceToken = surface->surface_token;
            NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
            for (i = 0; i < 2; ++i)
                if (surface->release_events[i])
                    WaitForSingleObject(surface->release_events[i], 2000);
        }
        dcomp_channel_release_resource(surface->device, surface->res_id);
        if (surface->d2d_context)
        {
            if (surface->d2d_drawing)
            {
                ID2D1DeviceContext_PopAxisAlignedClip(surface->d2d_context);
                ID2D1DeviceContext_EndDraw(surface->d2d_context, NULL, NULL);
            }
            ID2D1DeviceContext_SetTarget(surface->d2d_context, NULL);
            ID2D1DeviceContext_Release(surface->d2d_context);
        }
        if (surface->d2d_device)
            ID2D1Device_Release(surface->d2d_device);
        for (i = 0; i < 2; ++i)
        {
            if (surface->textures[i])
                ID3D11Texture2D_Release(surface->textures[i]);
            if (surface->release_events[i])
                CloseHandle(surface->release_events[i]);
        }
        dcomp_surface_free_retired(surface, 2000);
        if (surface->d3d_context)
            ID3D11DeviceContext_Release(surface->d3d_context);
        if (surface->d3d_device)
            ID3D11Device_Release(surface->d3d_device);
        dcomp_device_release(surface->device);
        free(surface);
    }
    return refcount;
}

static HRESULT dcomp_surface_begin_d2d_draw(struct dcomp_surface *surface, ID3D11Texture2D *tex,
        const RECT *rect, REFIID iid, void **out)
{
    D2D1_MATRIX_3X2_F identity = {{{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}}};
    D2D1_BITMAP_PROPERTIES1 bitmap_desc;
    IDXGISurface *dxgi_surface;
    ID2D1Bitmap1 *bitmap;
    D2D1_RECT_F clip;
    HRESULT hr;

    if (!surface->d2d_context && FAILED(hr = ID2D1Device_CreateDeviceContext(surface->d2d_device,
            D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &surface->d2d_context)))
        return hr;
    if (FAILED(hr = ID2D1DeviceContext_QueryInterface(surface->d2d_context, iid, out)))
        return hr;

    if (FAILED(hr = ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface, (void **)&dxgi_surface)))
        goto fail;
    bitmap_desc.pixelFormat.format = surface->format;
    bitmap_desc.pixelFormat.alphaMode = surface->alpha_mode == DXGI_ALPHA_MODE_IGNORE
            ? D2D1_ALPHA_MODE_IGNORE : D2D1_ALPHA_MODE_PREMULTIPLIED;
    bitmap_desc.dpiX = 96.0f;
    bitmap_desc.dpiY = 96.0f;
    bitmap_desc.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    bitmap_desc.colorContext = NULL;
    hr = ID2D1DeviceContext_CreateBitmapFromDxgiSurface(surface->d2d_context, dxgi_surface,
            &bitmap_desc, &bitmap);
    IDXGISurface_Release(dxgi_surface);
    if (FAILED(hr))
        goto fail;

    ID2D1DeviceContext_SetTarget(surface->d2d_context, (ID2D1Image *)bitmap);
    ID2D1Bitmap1_Release(bitmap);
    ID2D1DeviceContext_SetDpi(surface->d2d_context, 96.0f, 96.0f);
    ID2D1DeviceContext_SetTransform(surface->d2d_context, &identity);
    ID2D1DeviceContext_BeginDraw(surface->d2d_context);
    clip.left = (float)rect->left;
    clip.top = (float)rect->top;
    clip.right = (float)rect->right;
    clip.bottom = (float)rect->bottom;
    ID2D1DeviceContext_PushAxisAlignedClip(surface->d2d_context, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
    surface->d2d_drawing = TRUE;
    return S_OK;

fail:
    IUnknown_Release((IUnknown *)*out);
    *out = NULL;
    return hr;
}

/* The caller may have left a guard rectangle on the texture. It is for what the caller draws, not for the copies here. */
struct dcomp_guard
{
    ILiberNTGuardedDevice *device;
    BOOL active;
    RECT rect;
};

static void dcomp_guard_lift(struct dcomp_guard *guard, struct dcomp_surface *surface, ID3D11Texture2D *tex)
{
    guard->active = FALSE;
    if (FAILED(ID3D11Device_QueryInterface(surface->d3d_device, &IID_ILiberNTGuardedDevice, (void **)&guard->device)))
        guard->device = NULL;
    if (guard->device)
    {
        guard->active = guard->device->lpVtbl->GetGuardRect(guard->device, tex, &guard->rect) == S_OK;
        if (guard->active)
            guard->device->lpVtbl->SetGuardRect(guard->device, tex, NULL);
    }
}

static void dcomp_guard_restore(struct dcomp_guard *guard, ID3D11Texture2D *tex)
{
    if (!guard->device)
        return;
    if (guard->active)
        guard->device->lpVtbl->SetGuardRect(guard->device, tex, &guard->rect);
    guard->device->lpVtbl->Release(guard->device);
}

static void dcomp_surface_copy(struct dcomp_surface *surface, ID3D11Texture2D *tex, UINT x, UINT y,
        ID3D11Texture2D *source, const D3D11_BOX *box)
{
    struct dcomp_guard guard;

    dcomp_guard_lift(&guard, surface, tex);
    if (box)
        ID3D11DeviceContext_CopySubresourceRegion(surface->d3d_context, (ID3D11Resource *)tex, 0, x, y, 0,
                (ID3D11Resource *)source, 0, box);
    else
        ID3D11DeviceContext_CopyResource(surface->d3d_context, (ID3D11Resource *)tex, (ID3D11Resource *)source);
    dcomp_guard_restore(&guard, tex);
}

static void dcomp_surface_copy_front(struct dcomp_surface *surface, ID3D11Texture2D *tex)
{
    dcomp_surface_copy(surface, tex, 0, 0, surface->textures[1 - surface->back_index], NULL);
}

/* The texture that holds what was drawn last, NULL before the first draw */
static ID3D11Texture2D *dcomp_surface_latest(struct dcomp_surface *surface)
{
    if (surface->dirty)
        return surface->textures[surface->back_index];
    return surface->has_published ? surface->textures[1 - surface->back_index] : NULL;
}

/* The texture to change next, which holds what was drawn last */
static ID3D11Texture2D *dcomp_surface_edit(struct dcomp_surface *surface)
{
    ID3D11Texture2D *back = surface->textures[surface->back_index];

    if (!surface->dirty)
    {
        WaitForSingleObject(surface->release_events[surface->back_index], 5000);
        if (surface->has_published)
            dcomp_surface_copy_front(surface, back);
        surface->dirty = TRUE;
    }
    return back;
}

/* A texture of its own with a part of another */
static HRESULT dcomp_surface_snapshot(struct dcomp_surface *surface, ID3D11Texture2D *source, const RECT *rect,
        ID3D11Texture2D **out)
{
    const D3D11_BOX box = {rect->left, rect->top, 0, rect->right, rect->bottom, 1};
    D3D11_TEXTURE2D_DESC desc;
    HRESULT hr;

    memset(&desc, 0, sizeof(desc));
    desc.Width = rect->right - rect->left;
    desc.Height = rect->bottom - rect->top;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = surface->format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(hr = ID3D11Device_CreateTexture2D(surface->d3d_device, &desc, NULL, out)))
        return hr;
    ID3D11DeviceContext_CopySubresourceRegion(surface->d3d_context, (ID3D11Resource *)*out, 0, 0, 0, 0,
            (ID3D11Resource *)source, 0, &box);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_BeginDraw(IDCompositionSurface *iface,
        const RECT *update_rect, REFIID iid, void **update_object, POINT *update_offset)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    ID3D11Texture2D *tex;
    RECT rect;
    HRESULT hr;

    if (!update_object || !update_offset)
        return E_INVALIDARG;
    *update_object = NULL;
    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;

    if (update_rect)
    {
        rect = *update_rect;
        if (rect.left < 0 || rect.top < 0 || rect.left >= rect.right || rect.top >= rect.bottom ||
            rect.right > (LONG)surface->width || rect.bottom > (LONG)surface->height)
            return E_INVALIDARG;
    }
    else
    {
        SetRect(&rect, 0, 0, surface->width, surface->height);
    }

    dcomp_surface_free_retired(surface, 0);
    WaitForSingleObject(surface->release_events[surface->back_index], 5000);
    tex = surface->textures[surface->back_index];
    if (surface->has_published && !surface->dirty &&
        (rect.left > 0 || rect.top > 0 || rect.right < (LONG)surface->width || rect.bottom < (LONG)surface->height))
    {
        dcomp_surface_copy_front(surface, tex);
    }

    hr = ID3D11Texture2D_QueryInterface(tex, iid, update_object);
    if (FAILED(hr) && surface->d2d_device)
        hr = dcomp_surface_begin_d2d_draw(surface, tex, &rect, iid, update_object);
    if (FAILED(hr))
        return hr;

    update_offset->x = rect.left;
    update_offset->y = rect.top;
    surface->drawing = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_EndDraw(IDCompositionSurface *iface)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    HRESULT hr = S_OK;

    if (!surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED;
    if (surface->d2d_drawing)
    {
        ID2D1DeviceContext_PopAxisAlignedClip(surface->d2d_context);
        hr = ID2D1DeviceContext_EndDraw(surface->d2d_context, NULL, NULL);
        ID2D1DeviceContext_SetTarget(surface->d2d_context, NULL);
        surface->d2d_drawing = FALSE;
    }
    surface->drawing = FALSE;
    surface->suspended = FALSE;
    surface->dirty = TRUE;
    return hr;
}

static HRESULT dcomp_suspend_draw(BOOL drawing, BOOL *suspended)
{
    if (!drawing)
        return DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED;
    if (*suspended)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    *suspended = TRUE;
    return S_OK;
}

static HRESULT dcomp_resume_draw(BOOL drawing, BOOL *suspended)
{
    if (!drawing)
        return DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED;
    *suspended = FALSE;
    return S_OK;
}

/* Finds what moves where. S_FALSE when nothing does. */
static HRESULT dcomp_scroll_areas(UINT width, UINT height, const RECT *scroll_rect, const RECT *clip_rect,
        int offset_x, int offset_y, RECT *source, RECT *target)
{
    RECT whole = {0, 0, width, height};

    *source = scroll_rect ? *scroll_rect : whole;
    if (source->left < 0 || source->top < 0 || source->left >= source->right || source->top >= source->bottom ||
        source->right > whole.right || source->bottom > whole.bottom)
        return E_INVALIDARG;
    if (abs(offset_x) >= whole.right || abs(offset_y) >= whole.bottom || (!offset_x && !offset_y))
        return S_FALSE;
    *target = *source;
    OffsetRect(target, offset_x, offset_y);
    if (!IntersectRect(target, target, &whole) || (clip_rect && !IntersectRect(target, target, clip_rect)))
        return S_FALSE;
    *source = *target;
    OffsetRect(source, -offset_x, -offset_y);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_SuspendDraw(IDCompositionSurface *iface)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    return dcomp_suspend_draw(surface->drawing, &surface->suspended);
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_ResumeDraw(IDCompositionSurface *iface)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    return dcomp_resume_draw(surface->drawing, &surface->suspended);
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_Scroll(IDCompositionSurface *iface,
        const RECT *scroll_rect, const RECT *clip_rect, int offset_x, int offset_y)
{
    struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);
    ID3D11Texture2D *latest, *moved, *back;
    RECT source, target;
    D3D11_BOX box;
    HRESULT hr;

    TRACE("iface %p, scroll %s, clip %s, offset %d,%d.\n", iface, wine_dbgstr_rect(scroll_rect),
            wine_dbgstr_rect(clip_rect), offset_x, offset_y);

    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (!(latest = dcomp_surface_latest(surface)))
        return E_INVALIDARG;
    if ((hr = dcomp_scroll_areas(surface->width, surface->height, scroll_rect, clip_rect, offset_x, offset_y,
            &source, &target)) != S_OK)
        return SUCCEEDED(hr) ? S_OK : hr;
    if (FAILED(hr = dcomp_surface_snapshot(surface, latest, &source, &moved)))
        return hr;
    back = dcomp_surface_edit(surface);
    box.left = box.top = box.front = 0;
    box.right = source.right - source.left;
    box.bottom = source.bottom - source.top;
    box.back = 1;
    dcomp_surface_copy(surface, back, target.left, target.top, moved, &box);
    ID3D11Texture2D_Release(moved);
    return S_OK;
}

static const IDCompositionSurfaceVtbl dcomp_surface_vtbl =
{
    dcomp_surface_QueryInterface,
    dcomp_surface_AddRef,
    dcomp_surface_Release,
    dcomp_surface_BeginDraw,
    dcomp_surface_EndDraw,
    dcomp_surface_SuspendDraw,
    dcomp_surface_ResumeDraw,
    dcomp_surface_Scroll,
};

static HRESULT dcomp_surface_get_d3d_device(struct dcomp_surface *surface, IUnknown *rendering_device)
{
    D2D1_BITMAP_PROPERTIES1 bitmap_desc;
    ID2D1DeviceContext *context;
    IDXGISurface *dxgi_surface;
    ID2D1Bitmap1 *bitmap;
    D2D1_SIZE_U size;
    HRESULT hr;

    if (!rendering_device)
        return E_INVALIDARG;
    if (SUCCEEDED(IUnknown_QueryInterface(rendering_device, &IID_ID3D11Device,
            (void **)&surface->d3d_device)))
        return S_OK;
    if (FAILED(hr = IUnknown_QueryInterface(rendering_device, &IID_ID2D1Device,
            (void **)&surface->d2d_device)))
        return hr;

    if (FAILED(hr = ID2D1Device_CreateDeviceContext(surface->d2d_device,
            D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context)))
        return hr;
    size.width = 1;
    size.height = 1;
    bitmap_desc.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bitmap_desc.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bitmap_desc.dpiX = 96.0f;
    bitmap_desc.dpiY = 96.0f;
    bitmap_desc.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    bitmap_desc.colorContext = NULL;
    hr = ID2D1DeviceContext_CreateBitmap(context, size, NULL, 0, &bitmap_desc, &bitmap);
    ID2D1DeviceContext_Release(context);
    if (FAILED(hr))
        return hr;
    hr = ID2D1Bitmap1_GetSurface(bitmap, &dxgi_surface);
    ID2D1Bitmap1_Release(bitmap);
    if (FAILED(hr))
        return hr;
    hr = IDXGISurface_GetDevice(dxgi_surface, &IID_ID3D11Device, (void **)&surface->d3d_device);
    IDXGISurface_Release(dxgi_surface);
    return hr;
}

static HRESULT dcomp_surface_create_buffers(struct dcomp_surface *surface, UINT width, UINT height,
        ID3D11Texture2D *textures[2], ULONG shared_handles[2], HANDLE release_events[2])
{
    D3D11_TEXTURE2D_DESC desc;
    IDXGIResource *resource;
    HANDLE shared;
    HRESULT hr;
    UINT i;

    memset(&desc, 0, sizeof(desc));
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = surface->format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    /* Only a surface of this format hands out a DC */
    if (surface->format == DXGI_FORMAT_B8G8R8A8_UNORM)
        desc.MiscFlags |= D3D11_RESOURCE_MISC_GDI_COMPATIBLE;

    for (i = 0; i < 2; ++i)
    {
        if (FAILED(hr = ID3D11Device_CreateTexture2D(surface->d3d_device, &desc, NULL, &textures[i])))
            goto fail;
        if (FAILED(hr = ID3D11Texture2D_QueryInterface(textures[i], &IID_IDXGIResource, (void **)&resource)))
            goto fail;
        shared = NULL;
        hr = IDXGIResource_GetSharedHandle(resource, &shared);
        IDXGIResource_Release(resource);
        if (SUCCEEDED(hr) && !shared)
            hr = E_FAIL;
        if (FAILED(hr))
            goto fail;
        shared_handles[i] = (ULONG)(ULONG_PTR)shared;
        if (!(release_events[i] = CreateEventW(NULL, TRUE, TRUE, NULL)))
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            goto fail;
        }
    }
    return S_OK;

fail:
    for (i = 0; i < 2; ++i)
    {
        if (textures[i])
            ID3D11Texture2D_Release(textures[i]);
        if (release_events[i])
            CloseHandle(release_events[i]);
        textures[i] = NULL;
        release_events[i] = NULL;
    }
    return hr;
}

static HRESULT dcomp_surface_clear(struct dcomp_surface *surface, ID3D11Texture2D *texture)
{
    static const float transparent[4];
    ID3D11RenderTargetView *view;
    struct dcomp_guard guard;
    HRESULT hr;

    if (FAILED(hr = ID3D11Device_CreateRenderTargetView(surface->d3d_device, (ID3D11Resource *)texture, NULL, &view)))
        return hr;
    dcomp_guard_lift(&guard, surface, texture);
    ID3D11DeviceContext_ClearRenderTargetView(surface->d3d_context, view, transparent);
    dcomp_guard_restore(&guard, texture);
    ID3D11RenderTargetView_Release(view);
    return S_OK;
}

static inline struct dcomp_surface *impl_from_ILiberNTCompositionSurface(ILiberNTCompositionSurface *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_surface, ILiberNTCompositionSurface_iface);
}

static HRESULT STDMETHODCALLTYPE dcomp_private_surface_QueryInterface(ILiberNTCompositionSurface *iface, REFIID iid,
        void **out)
{
    return dcomp_surface_QueryInterface(&impl_from_ILiberNTCompositionSurface(iface)->IDCompositionSurface_iface, iid, out);
}

static ULONG STDMETHODCALLTYPE dcomp_private_surface_AddRef(ILiberNTCompositionSurface *iface)
{
    return dcomp_surface_AddRef(&impl_from_ILiberNTCompositionSurface(iface)->IDCompositionSurface_iface);
}

static ULONG STDMETHODCALLTYPE dcomp_private_surface_Release(ILiberNTCompositionSurface *iface)
{
    return dcomp_surface_Release(&impl_from_ILiberNTCompositionSurface(iface)->IDCompositionSurface_iface);
}

static HRESULT STDMETHODCALLTYPE dcomp_private_surface_Resize(ILiberNTCompositionSurface *iface, UINT width, UINT height)
{
    struct dcomp_surface *surface = impl_from_ILiberNTCompositionSurface(iface);
    struct dcomp_retired_buffer *retired[2] = {NULL, NULL};
    ID3D11Texture2D *textures[2] = {NULL, NULL};
    HANDLE release_events[2] = {NULL, NULL};
    ULONG shared_handles[2];
    HRESULT hr;
    UINT i;

    TRACE("iface %p, width %u, height %u.\n", iface, width, height);

    if (!width || !height)
        return E_INVALIDARG;
    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (!(retired[0] = calloc(1, sizeof(*retired[0]))) || !(retired[1] = calloc(1, sizeof(*retired[1]))))
        hr = E_OUTOFMEMORY;
    else if (SUCCEEDED(hr = dcomp_surface_create_buffers(surface, width, height, textures, shared_handles, release_events)))
        hr = dcomp_surface_clear(surface, textures[0]);
    if (FAILED(hr))
    {
        for (i = 0; i < 2; ++i)
        {
            free(retired[i]);
            if (textures[i])
                ID3D11Texture2D_Release(textures[i]);
            if (release_events[i])
                CloseHandle(release_events[i]);
        }
        return hr;
    }

    EnterCriticalSection(&surface->device->lock);
    surface->dirty = surface->dirty || surface->has_published;
    for (i = 0; i < 2; ++i)
    {
        retired[i]->texture = surface->textures[i];
        retired[i]->release_event = surface->release_events[i];
        list_add_tail(&surface->retired, &retired[i]->entry);
        surface->textures[i] = textures[i];
        surface->shared_handles[i] = shared_handles[i];
        surface->release_events[i] = release_events[i];
    }
    surface->back_index = 0;
    surface->has_published = FALSE;
    surface->width = width;
    surface->height = height;
    LeaveCriticalSection(&surface->device->lock);
    return S_OK;
}

static const ILiberNTCompositionSurfaceVtbl dcomp_private_surface_vtbl =
{
    dcomp_private_surface_QueryInterface,
    dcomp_private_surface_AddRef,
    dcomp_private_surface_Release,
    dcomp_private_surface_Resize,
};

static HRESULT dcomp_surface_create(struct dcomp_device *device, IUnknown *rendering_device, UINT width, UINT height,
        DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionSurface **out)
{
    DWM_DCOMP_EXCHANGE req;
    DXGI_ADAPTER_DESC adapter_desc;
    struct dcomp_surface *surface;
    IDXGIDevice *dxgi_device;
    IDXGIAdapter *adapter;
    UINT cmd[4];
    NTSTATUS status;
    HRESULT hr;

    if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        return E_INVALIDARG;
    if (!(surface = calloc(1, sizeof(*surface))))
        return E_OUTOFMEMORY;
    surface->IDCompositionSurface_iface.lpVtbl = &dcomp_surface_vtbl;
    surface->ILiberNTCompositionSurface_iface.lpVtbl = &dcomp_private_surface_vtbl;
    list_init(&surface->retired);
    surface->refcount = 1;
    surface->device = device;
    dcomp_device_addref(device);
    list_init(&surface->entry);
    surface->width = width;
    surface->height = height;
    surface->format = format;
    surface->alpha_mode = alpha_mode;

    EnterCriticalSection(&device->lock);
    list_add_tail(&device->surfaces, &surface->entry);
    LeaveCriticalSection(&device->lock);

    if (FAILED(hr = dcomp_surface_get_d3d_device(surface, rendering_device)))
        goto fail;
    ID3D11Device_GetImmediateContext(surface->d3d_device, &surface->d3d_context);

    if (FAILED(hr = ID3D11Device_QueryInterface(surface->d3d_device, &IID_IDXGIDevice, (void **)&dxgi_device)))
        goto fail;
    hr = IDXGIDevice_GetAdapter(dxgi_device, &adapter);
    IDXGIDevice_Release(dxgi_device);
    if (FAILED(hr))
        goto fail;
    hr = IDXGIAdapter_GetDesc(adapter, &adapter_desc);
    IDXGIAdapter_Release(adapter);
    if (FAILED(hr))
        goto fail;
    surface->adapter_luid = adapter_desc.AdapterLuid;

    if (FAILED(hr = dcomp_surface_create_buffers(surface, width, height, surface->textures, surface->shared_handles,
            surface->release_events)))
    {
        goto fail;
    }

    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Op = DWM_DCOMP_OP_SURFACE_CREATE;
    status = (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
    if (status < 0)
    {
        hr = HRESULT_FROM_NT(status);
        goto fail;
    }
    surface->surface_token = req.SurfaceToken;

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_SURFACE, &surface->res_id);
    if (FAILED(hr))
        goto fail;
    cmd[0] = DCompCommandSetSurfaceToken;
    cmd[1] = surface->res_id;
    cmd[2] = (UINT)(surface->surface_token & 0xffffffffu);
    cmd[3] = (UINT)(surface->surface_token >> 32);
    hr = dcomp_channel_write(device, cmd, sizeof(cmd));
    if (FAILED(hr))
        goto fail;

    *out = &surface->IDCompositionSurface_iface;
    return S_OK;

fail:
    dcomp_surface_Release(&surface->IDCompositionSurface_iface);
    return hr;
}

/* ==================== IDCompositionVisual ==================== */

/* ==================== IDCompositionVirtualSurface ==================== */

static inline struct dcomp_virtual_surface *impl_from_IDCompositionVirtualSurface(IDCompositionVirtualSurface *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_virtual_surface, IDCompositionVirtualSurface_iface);
}

static void dcomp_virtual_tile_interior(const struct dcomp_virtual_tile *tile, RECT *rect)
{
    SetRect(rect, tile->column * DCOMP_VIRTUAL_TILE, tile->row * DCOMP_VIRTUAL_TILE,
            (tile->column + 1) * DCOMP_VIRTUAL_TILE, (tile->row + 1) * DCOMP_VIRTUAL_TILE);
}

/* With the border that repeats the texels of the neighbours */
static void dcomp_virtual_tile_extent(const struct dcomp_virtual_tile *tile, RECT *rect)
{
    dcomp_virtual_tile_interior(tile, rect);
    InflateRect(rect, DCOMP_VIRTUAL_BORDER, DCOMP_VIRTUAL_BORDER);
}

/* Copies a part of the surface, the texels at source_x, source_y, to a tile */
static void dcomp_virtual_tile_write(struct dcomp_virtual_tile *tile, ID3D11Texture2D *back, const RECT *part,
        ID3D11Texture2D *source, int source_x, int source_y)
{
    D3D11_BOX box;
    RECT extent;

    dcomp_virtual_tile_extent(tile, &extent);
    box.left = source_x;
    box.top = source_y;
    box.front = 0;
    box.right = source_x + part->right - part->left;
    box.bottom = source_y + part->bottom - part->top;
    box.back = 1;
    dcomp_surface_copy(tile->surface, back, part->left - extent.left, part->top - extent.top, source, &box);
}

static void dcomp_virtual_free_tiles(struct list *tiles)
{
    struct dcomp_virtual_tile *tile, *next;

    LIST_FOR_EACH_ENTRY_SAFE(tile, next, tiles, struct dcomp_virtual_tile, entry)
    {
        list_remove(&tile->entry);
        dcomp_surface_Release(&tile->surface->IDCompositionSurface_iface);
        free(tile);
    }
}

/* The compositor shows the tile until the next commit takes it from the surface */
static void dcomp_virtual_drop_tile(struct dcomp_virtual_surface *surface, struct dcomp_virtual_tile *tile)
{
    list_remove(&tile->entry);
    EnterCriticalSection(&surface->device->lock);
    list_add_tail(&surface->device->dropped_tiles, &tile->entry);
    LeaveCriticalSection(&surface->device->lock);
}

static HRESULT dcomp_virtual_add_tile(struct dcomp_virtual_surface *surface, UINT column, UINT row)
{
    const UINT extent = DCOMP_VIRTUAL_TILE + 2 * DCOMP_VIRTUAL_BORDER;
    struct dcomp_virtual_tile *tile, *other;
    IDCompositionSurface *created;
    ID3D11Texture2D *latest;
    RECT whole, part;
    HRESULT hr;

    LIST_FOR_EACH_ENTRY(tile, &surface->tiles, struct dcomp_virtual_tile, entry)
        if (tile->column == column && tile->row == row)
            return S_OK;
    if (list_count(&surface->tiles) >= DCOMP_MAX_LIST || !(tile = calloc(1, sizeof(*tile))))
        return E_OUTOFMEMORY;
    if (FAILED(hr = dcomp_surface_create(surface->device, surface->rendering_device, extent, extent, surface->format,
            surface->drawn ? DXGI_ALPHA_MODE_IGNORE : DXGI_ALPHA_MODE_PREMULTIPLIED, &created)))
    {
        free(tile);
        return hr;
    }
    tile->owner = surface;
    tile->column = column;
    tile->row = row;
    tile->surface = impl_from_IDCompositionSurface(created);
    if (FAILED(hr = dcomp_surface_clear(tile->surface, tile->surface->textures[0])))
    {
        dcomp_surface_Release(created);
        free(tile);
        return hr;
    }
    tile->surface->dirty = TRUE;
    dcomp_virtual_tile_extent(tile, &whole);
    LIST_FOR_EACH_ENTRY(other, &surface->tiles, struct dcomp_virtual_tile, entry)
    {
        RECT interior, extent;

        dcomp_virtual_tile_interior(other, &interior);
        dcomp_virtual_tile_extent(other, &extent);
        if (IntersectRect(&part, &whole, &interior) && (latest = dcomp_surface_latest(other->surface)))
            dcomp_virtual_tile_write(tile, tile->surface->textures[0], &part, latest, part.left - extent.left,
                    part.top - extent.top);
    }
    list_add_tail(&surface->tiles, &tile->entry);
    return S_OK;
}

/* Tells the compositor the size, the tiles and, without alpha, what was drawn */
static HRESULT dcomp_virtual_update(struct dcomp_virtual_surface *surface)
{
    UINT count = list_count(&surface->tiles), areas = 0, used = 0, index;
    struct dcomp_virtual_tile *tile;
    RGNDATA *region = NULL;
    const RECT *rects = NULL;
    UINT *ids, *values;
    HRESULT hr;
    RECT box;

    if (surface->drawn && count)
    {
        DWORD size = GetRegionData(surface->drawn, 0, NULL);

        if (!size || !(region = malloc(size)) || !GetRegionData(surface->drawn, size, region))
        {
            free(region);
            return E_OUTOFMEMORY;
        }
        areas = region->rdh.nCount;
        rects = (const RECT *)region->Buffer;
        if (areas > DCOMP_VIRTUAL_MAX_DRAWN)
        {
            box = region->rdh.rcBound;
            rects = &box;
            areas = 1;
        }
    }
    ids = malloc((count + 1) * sizeof(*ids));
    values = malloc((DCOMP_PARAM_VIRTUAL_CELLS + 2 * count + 4 * areas) * sizeof(*values));
    if (!ids || !values)
    {
        free(ids);
        free(values);
        free(region);
        return E_OUTOFMEMORY;
    }
    values[used++] = surface->width;
    values[used++] = surface->height;
    values[used++] = areas;
    index = 0;
    LIST_FOR_EACH_ENTRY(tile, &surface->tiles, struct dcomp_virtual_tile, entry)
    {
        ids[index++] = tile->surface->res_id;
        values[used++] = tile->column;
        values[used++] = tile->row;
    }
    for (index = 0; index < areas; ++index)
    {
        values[used++] = rects[index].left;
        values[used++] = rects[index].top;
        values[used++] = rects[index].right;
        values[used++] = rects[index].bottom;
    }
    hr = dcomp_channel_set_list(surface->device, surface->res_id, count, ids);
    /* A command has to fit in the channel's section */
    for (index = 0; SUCCEEDED(hr) && index < used; index += 8192)
        hr = dcomp_channel_set_parameters(surface->device, surface->res_id, index, min(used - index, 8192u), &values[index]);
    free(ids);
    free(values);
    free(region);
    return hr;
}

/* Has a texture ready of at least this size, with what the surface shows in the rectangle at its origin */
static HRESULT dcomp_virtual_read(struct dcomp_virtual_surface *surface, const RECT *rect)
{
    UINT width = rect->right - rect->left, height = rect->bottom - rect->top;
    struct dcomp_virtual_tile *tile;
    IDCompositionSurface *created;
    ID3D11Texture2D *latest;
    RECT interior, extent;
    D3D11_BOX box;
    HRESULT hr;

    if (surface->scratch && (surface->scratch->width < width || surface->scratch->height < height))
    {
        dcomp_surface_Release(&surface->scratch->IDCompositionSurface_iface);
        surface->scratch = NULL;
    }
    if (!surface->scratch)
    {
        if (FAILED(hr = dcomp_surface_create(surface->device, surface->rendering_device, width, height, surface->format,
                surface->alpha_mode, &created)))
            return hr;
        surface->scratch = impl_from_IDCompositionSurface(created);
        /* A commit does not publish it */
        EnterCriticalSection(&surface->device->lock);
        list_remove(&surface->scratch->entry);
        list_init(&surface->scratch->entry);
        LeaveCriticalSection(&surface->device->lock);
    }
    if (FAILED(hr = dcomp_surface_clear(surface->scratch, surface->scratch->textures[0])))
        return hr;
    LIST_FOR_EACH_ENTRY(tile, &surface->tiles, struct dcomp_virtual_tile, entry)
    {
        dcomp_virtual_tile_interior(tile, &interior);
        dcomp_virtual_tile_extent(tile, &extent);
        if (!IntersectRect(&interior, &interior, rect) || !(latest = dcomp_surface_latest(tile->surface)))
            continue;
        box.left = interior.left - extent.left;
        box.top = interior.top - extent.top;
        box.front = 0;
        box.right = interior.right - extent.left;
        box.bottom = interior.bottom - extent.top;
        box.back = 1;
        dcomp_surface_copy(surface->scratch, surface->scratch->textures[0], interior.left - rect->left,
                interior.top - rect->top, latest, &box);
    }
    return S_OK;
}

/* Puts the origin of that texture at the rectangle */
static HRESULT dcomp_virtual_write(struct dcomp_virtual_surface *surface, const RECT *rect)
{
    struct dcomp_virtual_tile *tile;
    LONG column, row;
    HRESULT hr;

    for (row = rect->top / DCOMP_VIRTUAL_TILE; row <= (rect->bottom - 1) / (LONG)DCOMP_VIRTUAL_TILE; ++row)
        for (column = rect->left / DCOMP_VIRTUAL_TILE; column <= (rect->right - 1) / (LONG)DCOMP_VIRTUAL_TILE; ++column)
            if (FAILED(hr = dcomp_virtual_add_tile(surface, column, row)))
                return hr;
    LIST_FOR_EACH_ENTRY(tile, &surface->tiles, struct dcomp_virtual_tile, entry)
    {
        RECT part;

        dcomp_virtual_tile_extent(tile, &part);
        if (IntersectRect(&part, &part, rect))
            dcomp_virtual_tile_write(tile, dcomp_surface_edit(tile->surface), &part, surface->scratch->textures[0],
                    part.left - rect->left, part.top - rect->top);
    }
    return dcomp_virtual_update(surface);
}

/* Drops everything outside the rectangles */
static HRESULT dcomp_virtual_keep(struct dcomp_virtual_surface *surface, const RECT *rects, UINT count)
{
    const RECT whole = {0, 0, surface->width, surface->height};
    struct dcomp_virtual_tile *tile, *next;
    ID3D11Texture2D *before, *back;
    HRESULT hr;
    UINT i;

    if (surface->drawn)
    {
        HRGN kept = CreateRectRgn(0, 0, 0, 0), one = CreateRectRgn(0, 0, 0, 0);

        for (i = 0; i < count; ++i)
        {
            SetRectRgn(one, rects[i].left, rects[i].top, rects[i].right, rects[i].bottom);
            CombineRgn(kept, kept, one, RGN_OR);
        }
        if (CombineRgn(surface->drawn, surface->drawn, kept, RGN_AND) == NULLREGION)
            count = 0;
        DeleteObject(one);
        DeleteObject(kept);
    }
    LIST_FOR_EACH_ENTRY_SAFE(tile, next, &surface->tiles, struct dcomp_virtual_tile, entry)
    {
        BOOL shown = FALSE, covered = FALSE;
        RECT interior, extent, shown_extent, part;

        dcomp_virtual_tile_interior(tile, &interior);
        dcomp_virtual_tile_extent(tile, &extent);
        IntersectRect(&shown_extent, &extent, &whole);
        for (i = 0; i < count; ++i)
        {
            shown |= IntersectRect(&part, &rects[i], &interior);
            covered |= IntersectRect(&part, &rects[i], &shown_extent) && EqualRect(&part, &shown_extent);
        }
        if (!shown)
        {
            dcomp_virtual_drop_tile(surface, tile);
            continue;
        }
        if (covered || !(before = dcomp_surface_latest(tile->surface)))
            continue;
        SetRect(&part, 0, 0, extent.right - extent.left, extent.bottom - extent.top);
        if (FAILED(hr = dcomp_surface_snapshot(tile->surface, before, &part, &before)))
            return hr;
        back = dcomp_surface_edit(tile->surface);
        hr = dcomp_surface_clear(tile->surface, back);
        for (i = 0; SUCCEEDED(hr) && i < count; ++i)
            if (IntersectRect(&part, &rects[i], &extent))
                dcomp_virtual_tile_write(tile, back, &part, before, part.left - extent.left, part.top - extent.top);
        ID3D11Texture2D_Release(before);
        if (FAILED(hr))
            return hr;
    }
    return dcomp_virtual_update(surface);
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_QueryInterface(IDCompositionVirtualSurface *iface, REFIID iid,
        void **out)
{
    if (!out)
        return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionSurface_local) ||
        IsEqualGUID(iid, &IID_IDCompositionVirtualSurface_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_virtual_surface_AddRef(IDCompositionVirtualSurface *iface)
{
    return InterlockedIncrement(&impl_from_IDCompositionVirtualSurface(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_virtual_surface_Release(IDCompositionVirtualSurface *iface)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    ULONG refcount = InterlockedDecrement(&surface->refcount);

    if (!refcount)
    {
        struct dcomp_virtual_tile *tile, *next;

        EnterCriticalSection(&surface->device->lock);
        LIST_FOR_EACH_ENTRY_SAFE(tile, next, &surface->device->dropped_tiles, struct dcomp_virtual_tile, entry)
        {
            if (tile->owner != surface)
                continue;
            list_remove(&tile->entry);
            list_add_tail(&surface->tiles, &tile->entry);
        }
        LeaveCriticalSection(&surface->device->lock);
        dcomp_channel_release_resource(surface->device, surface->res_id);
        if (surface->scratch)
            dcomp_surface_Release(&surface->scratch->IDCompositionSurface_iface);
        dcomp_virtual_free_tiles(&surface->tiles);
        if (surface->drawn)
            DeleteObject(surface->drawn);
        if (surface->rendering_device)
            IUnknown_Release(surface->rendering_device);
        dcomp_device_release(surface->device);
        free(surface);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_BeginDraw(IDCompositionVirtualSurface *iface,
        const RECT *update_rect, REFIID iid, void **update_object, POINT *update_offset)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    RECT rect = {0, 0, surface->width, surface->height}, local;
    HRESULT hr;

    TRACE("iface %p, rect %s, iid %s.\n", iface, wine_dbgstr_rect(update_rect), debugstr_guid(iid));

    if (!update_object || !update_offset)
        return E_INVALIDARG;
    *update_object = NULL;
    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (update_rect)
        rect = *update_rect;
    if (rect.left < 0 || rect.top < 0 || rect.left >= rect.right || rect.top >= rect.bottom ||
        rect.right > (LONG)surface->width || rect.bottom > (LONG)surface->height)
        return E_INVALIDARG;

    if (FAILED(hr = dcomp_virtual_read(surface, &rect)))
        return hr;
    SetRect(&local, 0, 0, rect.right - rect.left, rect.bottom - rect.top);
    if (FAILED(hr = dcomp_surface_BeginDraw(&surface->scratch->IDCompositionSurface_iface, &local, iid, update_object,
            update_offset)))
        return hr;
    surface->update = rect;
    surface->drawing = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_EndDraw(IDCompositionVirtualSurface *iface)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    HRESULT hr, written;

    if (!surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_NOT_BEING_RENDERED;
    hr = dcomp_surface_EndDraw(&surface->scratch->IDCompositionSurface_iface);
    surface->drawing = surface->suspended = FALSE;
    if (surface->drawn)
    {
        HRGN update = CreateRectRgnIndirect(&surface->update);

        CombineRgn(surface->drawn, surface->drawn, update, RGN_OR);
        DeleteObject(update);
    }
    written = dcomp_virtual_write(surface, &surface->update);
    return FAILED(hr) ? hr : written;
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_SuspendDraw(IDCompositionVirtualSurface *iface)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    return dcomp_suspend_draw(surface->drawing, &surface->suspended);
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_ResumeDraw(IDCompositionVirtualSurface *iface)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    return dcomp_resume_draw(surface->drawing, &surface->suspended);
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_Scroll(IDCompositionVirtualSurface *iface,
        const RECT *scroll_rect, const RECT *clip_rect, int offset_x, int offset_y)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    RECT source, target;
    HRESULT hr;

    TRACE("iface %p, scroll %s, clip %s, offset %d,%d.\n", iface, wine_dbgstr_rect(scroll_rect),
            wine_dbgstr_rect(clip_rect), offset_x, offset_y);

    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (list_empty(&surface->tiles))
        return E_INVALIDARG;
    if ((hr = dcomp_scroll_areas(surface->width, surface->height, scroll_rect, clip_rect, offset_x, offset_y,
            &source, &target)) != S_OK)
        return SUCCEEDED(hr) ? S_OK : hr;
    if (FAILED(hr = dcomp_virtual_read(surface, &source)))
        return hr;
    if (surface->drawn)
    {
        HRGN moved = CreateRectRgnIndirect(&source), covered = CreateRectRgnIndirect(&target);

        CombineRgn(moved, moved, surface->drawn, RGN_AND);
        OffsetRgn(moved, offset_x, offset_y);
        CombineRgn(surface->drawn, surface->drawn, covered, RGN_DIFF);
        CombineRgn(surface->drawn, surface->drawn, moved, RGN_OR);
        DeleteObject(moved);
        DeleteObject(covered);
    }
    return dcomp_virtual_write(surface, &target);
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_Resize(IDCompositionVirtualSurface *iface, UINT width, UINT height)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    RECT kept = {0, 0, width, height};

    TRACE("iface %p, width %u, height %u.\n", iface, width, height);

    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (width > DCOMP_VIRTUAL_MAX_SIZE || height > DCOMP_VIRTUAL_MAX_SIZE)
        return E_INVALIDARG;
    if (width >= surface->width && height >= surface->height)
    {
        surface->width = width;
        surface->height = height;
        return dcomp_virtual_update(surface);
    }
    {
        HRESULT hr = dcomp_virtual_keep(surface, &kept, 1);

        surface->width = width;
        surface->height = height;
        return SUCCEEDED(hr) ? dcomp_virtual_update(surface) : hr;
    }
}

static HRESULT STDMETHODCALLTYPE dcomp_virtual_surface_Trim(IDCompositionVirtualSurface *iface, const RECT *rects, UINT count)
{
    struct dcomp_virtual_surface *surface = impl_from_IDCompositionVirtualSurface(iface);
    UINT i;

    TRACE("iface %p, rects %p, count %u.\n", iface, rects, count);

    if (surface->drawing)
        return DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED;
    if (count && !rects)
        return E_INVALIDARG;
    for (i = 0; i < count; ++i)
        if (rects[i].left > rects[i].right || rects[i].top > rects[i].bottom)
            return E_INVALIDARG;
    return dcomp_virtual_keep(surface, rects, count);
}

static const IDCompositionVirtualSurfaceVtbl dcomp_virtual_surface_vtbl =
{
    dcomp_virtual_surface_QueryInterface,
    dcomp_virtual_surface_AddRef,
    dcomp_virtual_surface_Release,
    dcomp_virtual_surface_BeginDraw,
    dcomp_virtual_surface_EndDraw,
    dcomp_virtual_surface_SuspendDraw,
    dcomp_virtual_surface_ResumeDraw,
    dcomp_virtual_surface_Scroll,
    dcomp_virtual_surface_Resize,
    dcomp_virtual_surface_Trim,
};

static HRESULT dcomp_virtual_surface_create(struct dcomp_device *device, IUnknown *rendering_device, UINT width,
        UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionVirtualSurface **out)
{
    struct dcomp_virtual_surface *surface;
    HRESULT hr;

    TRACE("device %p, width %u, height %u, format %#x, alpha_mode %#x, out %p.\n", device, width, height, format,
            alpha_mode, out);

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (width > DCOMP_VIRTUAL_MAX_SIZE || height > DCOMP_VIRTUAL_MAX_SIZE ||
        (format != DXGI_FORMAT_B8G8R8A8_UNORM && format != DXGI_FORMAT_R8G8B8A8_UNORM &&
         format != DXGI_FORMAT_R16G16B16A16_FLOAT) ||
        (alpha_mode != DXGI_ALPHA_MODE_PREMULTIPLIED && alpha_mode != DXGI_ALPHA_MODE_IGNORE &&
         alpha_mode != DXGI_ALPHA_MODE_UNSPECIFIED))
        return E_INVALIDARG;
    if (!(surface = calloc(1, sizeof(*surface))))
        return E_OUTOFMEMORY;
    surface->IDCompositionVirtualSurface_iface.lpVtbl = &dcomp_virtual_surface_vtbl;
    surface->refcount = 1;
    surface->device = device;
    dcomp_device_addref(device);
    if ((surface->rendering_device = rendering_device))
        IUnknown_AddRef(rendering_device);
    surface->width = width;
    surface->height = height;
    surface->format = format;
    surface->alpha_mode = alpha_mode;
    list_init(&surface->tiles);
    if (alpha_mode != DXGI_ALPHA_MODE_PREMULTIPLIED && !(surface->drawn = CreateRectRgn(0, 0, 0, 0)))
        hr = E_OUTOFMEMORY;
    else if (SUCCEEDED(hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_VIRTUAL_SURFACE, &surface->res_id)))
        hr = dcomp_virtual_update(surface);
    if (FAILED(hr))
    {
        dcomp_virtual_surface_Release(&surface->IDCompositionVirtualSurface_iface);
        return hr;
    }
    *out = &surface->IDCompositionVirtualSurface_iface;
    return S_OK;
}

/* ==================== surfaces of handles and windows ==================== */

static inline struct dcomp_wrapped_surface *impl_from_wrapped_surface(IUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_wrapped_surface, IUnknown_iface);
}

static void dcomp_thumbnail_unregister(ULONG id)
{
    DWM_THUMBNAIL_REQUEST req;

    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Action = DWM_THUMBNAIL_UNREGISTER;
    req.Id = id;
    NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_THUMBNAIL);
}

static HRESULT STDMETHODCALLTYPE dcomp_wrapped_surface_QueryInterface(IUnknown *iface, REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown))
    {
        IUnknown_AddRef(iface);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_wrapped_surface_AddRef(IUnknown *iface)
{
    return InterlockedIncrement(&impl_from_wrapped_surface(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_wrapped_surface_Release(IUnknown *iface)
{
    struct dcomp_wrapped_surface *surface = impl_from_wrapped_surface(iface);
    ULONG refcount = InterlockedDecrement(&surface->refcount);

    if (!refcount)
    {
        dcomp_channel_release_resource(surface->device, surface->res_id);
        if (surface->thumbnail_id)
            dcomp_thumbnail_unregister(surface->thumbnail_id);
        dcomp_device_release(surface->device);
        free(surface);
    }
    return refcount;
}

static const IUnknownVtbl dcomp_wrapped_surface_vtbl =
{
    dcomp_wrapped_surface_QueryInterface,
    dcomp_wrapped_surface_AddRef,
    dcomp_wrapped_surface_Release,
};

static HRESULT dcomp_wrapped_surface_create(struct dcomp_device *device, struct dcomp_wrapped_surface **out)
{
    struct dcomp_wrapped_surface *surface;
    HRESULT hr;

    if (!(surface = calloc(1, sizeof(*surface))))
        return E_OUTOFMEMORY;
    surface->IUnknown_iface.lpVtbl = &dcomp_wrapped_surface_vtbl;
    surface->refcount = 1;
    surface->device = device;
    dcomp_device_addref(device);
    if (FAILED(hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_SURFACE, &surface->res_id)))
    {
        IUnknown_Release(&surface->IUnknown_iface);
        return hr;
    }
    *out = surface;
    return S_OK;
}

/* FALSE when the object is no surface. The resource is 0 for one of another device. */
BOOL dcomp_surface_resource(struct dcomp_device *device, IUnknown *object, UINT *res_id)
{
    IDCompositionSurface *iface;

    *res_id = 0;
    if (object->lpVtbl == &dcomp_wrapped_surface_vtbl)
    {
        struct dcomp_wrapped_surface *surface = impl_from_wrapped_surface(object);

        if (surface->device == device)
            *res_id = surface->res_id;
        return TRUE;
    }
    if (FAILED(IUnknown_QueryInterface(object, &IID_IDCompositionSurface_local, (void **)&iface)))
        return FALSE;
    if (iface->lpVtbl == &dcomp_surface_vtbl)
    {
        struct dcomp_surface *surface = impl_from_IDCompositionSurface(iface);

        if (surface->device == device)
            *res_id = surface->res_id;
    }
    else if (iface->lpVtbl == (const IDCompositionSurfaceVtbl *)&dcomp_virtual_surface_vtbl)
    {
        struct dcomp_virtual_surface *surface =
                impl_from_IDCompositionVirtualSurface((IDCompositionVirtualSurface *)iface);

        if (surface->device == device)
            *res_id = surface->res_id;
    }
    iface->lpVtbl->Release(iface);
    return TRUE;
}

static void dcomp_visual_set_clip_obj(struct dcomp_visual *visual, struct dcomp_rectangle_clip *clip)
{
    if (clip)
        InterlockedIncrement(&clip->refcount);
    if (visual->clip_object)
        dcomp_rectangle_clip_Release(&visual->clip_object->IDCompositionRectangleClip_iface);
    visual->clip_object = clip;
}

static void dcomp_visual_set_transform_obj(struct dcomp_visual *visual, struct dcomp_transform *tr)
{
    if (tr)
        dcomp_transform_addref(tr);
    if (visual->transform_object)
        dcomp_transform_release(visual->transform_object);
    visual->transform_object = tr;
}

static void dcomp_visual_set_effect_obj(struct dcomp_visual *visual, struct dcomp_effect_group *eff)
{
    if (eff)
        InterlockedIncrement(&eff->refcount);
    if (visual->effect_object)
        dcomp_effect_group_Release(&visual->effect_object->IDCompositionEffectGroup_iface);
    visual->effect_object = eff;
}

static void dcomp_visual_set_effect_transform_obj(struct dcomp_visual *visual, struct dcomp_transform *tr)
{
    if (tr)
        dcomp_transform_addref(tr);
    if (visual->effect_transform_object)
        dcomp_transform_release(visual->effect_transform_object);
    visual->effect_transform_object = tr;
}

static void dcomp_visual_set_filter_effect_obj(struct dcomp_visual *visual, IUnknown *effect)
{
    if (effect)
        IUnknown_AddRef(effect);
    if (visual->filter_effect_object)
        IUnknown_Release(visual->filter_effect_object);
    visual->filter_effect_object = effect;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_QueryInterface(IDCompositionVisual *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionVisual_local) ||
        IsEqualGUID(iid, &IID_IDCompositionVisual2_local) ||
        IsEqualGUID(iid, &IID_IDCompositionVisualDebug_local) ||
        IsEqualGUID(iid, &IID_IDCompositionVisual3_local) ||
        IsEqualGUID(iid, &IID_IDCompositionVisualPartner_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_visual_AddRef(IDCompositionVisual *iface)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return InterlockedIncrement(&visual->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_visual_Release(IDCompositionVisual *iface)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    ULONG refcount = InterlockedDecrement(&visual->refcount);

    if (!refcount)
    {
        while (!list_empty(&visual->children))
        {
            struct dcomp_visual *child = LIST_ENTRY(visual->children.next, struct dcomp_visual, entry);
            list_remove(&child->entry);
            child->parent = NULL;
            dcomp_visual_Release(&child->IDCompositionVisual_iface);
        }
        if (visual->content)
            IUnknown_Release(visual->content);
        dcomp_channel_release_resource(visual->device, visual->content_surface_res_id);
        dcomp_visual_set_clip_obj(visual, NULL);
        dcomp_visual_set_transform_obj(visual, NULL);
        dcomp_visual_set_effect_obj(visual, NULL);
        dcomp_visual_set_filter_effect_obj(visual, NULL);
        dcomp_visual_set_effect_transform_obj(visual, NULL);
        dcomp_channel_release_resource(visual->device, visual->res_id);
        dcomp_device_release(visual->device);
        free(visual);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetXAnimation(IDCompositionVisual *iface,
        IDCompositionAnimation *animation)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return dcomp_channel_bind_animation(visual->device, visual->res_id, DCOMP_ANIM_PROP_OFFSET_X, animation);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetX(IDCompositionVisual *iface, float offset)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (!is_finite_float(offset))
        return E_INVALIDARG;
    dcomp_channel_unbind_animation_range(visual->device, visual->res_id,
            DCOMP_ANIM_PROP_OFFSET_X, DCOMP_ANIM_PROP_OFFSET_X);
    return dcomp_channel_set_float(visual->device, visual->res_id, 1, offset);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetYAnimation(IDCompositionVisual *iface,
        IDCompositionAnimation *animation)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return dcomp_channel_bind_animation(visual->device, visual->res_id, DCOMP_ANIM_PROP_OFFSET_Y, animation);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetY(IDCompositionVisual *iface, float offset)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (!is_finite_float(offset))
        return E_INVALIDARG;
    dcomp_channel_unbind_animation_range(visual->device, visual->res_id,
            DCOMP_ANIM_PROP_OFFSET_Y, DCOMP_ANIM_PROP_OFFSET_Y);
    return dcomp_channel_set_float(visual->device, visual->res_id, 2, offset);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransformObject(IDCompositionVisual *iface,
        IDCompositionTransform *transform)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    struct dcomp_transform *tr = dcomp_transform_from_unknown(transform);

    if (transform && (!tr || tr->device != visual->device || dcomp_transform_is_3d(tr)))
        return E_INVALIDARG;
    dcomp_visual_set_transform_obj(visual, tr);
    (void)dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 0, NULL);
    return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, tr ? tr->res_id : 0);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransform(IDCompositionVisual *iface, const void *matrix)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    const float *values = matrix;
    UINT i;

    if (!matrix)
    {
        dcomp_visual_set_transform_obj(visual, NULL);
        (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, 0);
        return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 0, NULL);
    }
    for (i = 0; i < 6; ++i)
        if (!is_finite_float(values[i]))
            return E_INVALIDARG;
    dcomp_visual_set_transform_obj(visual, NULL);
    (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, 0);
    return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 6, values);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransformParent(IDCompositionVisual *iface,
        IDCompositionVisual *parent)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    struct dcomp_visual *above = NULL;

    if (parent)
    {
        if (parent->lpVtbl != &dcomp_visual_vtbl)
            return E_INVALIDARG;
        above = impl_from_IDCompositionVisual(parent);
        if (above->device != visual->device)
            return E_INVALIDARG;
    }
    return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM_PARENT,
            above ? above->res_id : 0);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetEffect(IDCompositionVisual *iface,
        IDCompositionEffect *effect)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    UINT filter_id;

    if (!effect)
    {
        dcomp_visual_set_filter_effect_obj(visual, NULL);
        dcomp_visual_set_effect_obj(visual, NULL);
        dcomp_visual_set_effect_transform_obj(visual, NULL);
        return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_EFFECT, 0);
    }
    if (((IDCompositionEffectGroup *)effect)->lpVtbl == &dcomp_effect_group_vtbl)
    {
        struct dcomp_effect_group *eff = impl_from_IDCompositionEffectGroup((IDCompositionEffectGroup *)effect);
        if (eff->device != visual->device)
            return E_INVALIDARG;
        dcomp_visual_set_filter_effect_obj(visual, NULL);
        dcomp_visual_set_effect_transform_obj(visual, NULL);
        dcomp_visual_set_effect_obj(visual, eff);
        return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_EFFECT, eff->res_id);
    }
    {
        struct dcomp_transform *tr = dcomp_transform_from_unknown(effect);
        if (tr && tr->device == visual->device)
        {
            dcomp_visual_set_filter_effect_obj(visual, NULL);
            dcomp_visual_set_effect_obj(visual, NULL);
            dcomp_visual_set_effect_transform_obj(visual, tr);
            return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_EFFECT, tr->res_id);
        }
    }
    if (dcomp_filter_effect_resource(visual->device, (IUnknown *)effect, &filter_id) && filter_id)
    {
        dcomp_visual_set_filter_effect_obj(visual, (IUnknown *)effect);
        dcomp_visual_set_effect_obj(visual, NULL);
        dcomp_visual_set_effect_transform_obj(visual, NULL);
        return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_EFFECT, filter_id);
    }
    return E_INVALIDARG;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetBitmapInterpolationMode(IDCompositionVisual *iface, UINT mode)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (mode > 1 && mode != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_int(visual->device, visual->res_id, 8, mode == 0xffffffffu ? (ULONGLONG)-1 : mode);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetBorderMode(IDCompositionVisual *iface, UINT mode)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (mode > 1 && mode != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_int(visual->device, visual->res_id, 9, mode == 0xffffffffu ? (ULONGLONG)-1 : mode);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetClipObject(IDCompositionVisual *iface, IDCompositionClip *clip)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    struct dcomp_rectangle_clip *rclip = NULL;

    if (clip)
    {
        if (((IDCompositionRectangleClip *)clip)->lpVtbl != &dcomp_rectangle_clip_vtbl)
            return E_INVALIDARG;
        rclip = impl_from_IDCompositionRectangleClip((IDCompositionRectangleClip *)clip);
        if (rclip->device != visual->device)
            return E_INVALIDARG;
    }
    dcomp_visual_set_clip_obj(visual, rclip);
    (void)dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_CLIP_RECT, 0, NULL);
    return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_CLIP, rclip ? rclip->res_id : 0);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetClip(IDCompositionVisual *iface, const void *rect)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    const float *r = rect;
    UINT i;

    if (!rect)
    {
        dcomp_visual_set_clip_obj(visual, NULL);
        (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_CLIP, 0);
        return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_CLIP_RECT, 0, NULL);
    }
    for (i = 0; i < 4; ++i)
        if (!is_finite_float(r[i]))
            return E_INVALIDARG;
    if (r[2] < r[0] || r[3] < r[1])
        return E_INVALIDARG;
    dcomp_visual_set_clip_obj(visual, NULL);
    (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_CLIP, 0);
    return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_CLIP_RECT, 4, r);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetContent(IDCompositionVisual *iface, IUnknown *content)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    UINT surf_res_id = 0;
    HRESULT hr = S_OK;

    if (content)
    {
        IDXGIObject *dxgi_obj = NULL;

        if (dcomp_surface_resource(visual->device, content, &surf_res_id))
        {
            if (!surf_res_id)
                return E_INVALIDARG;
        }
        else if (SUCCEEDED(IUnknown_QueryInterface(content, &IID_IDXGIObject, (void **)&dxgi_obj)))
        {
            LIBERNT_DCOMP_SURFACE_TOKEN tok = {0};
            UINT size = sizeof(tok);
            UINT cmd[4];

            hr = IDXGIObject_GetPrivateData(dxgi_obj, &GUID_LiberNTDCompSurfaceToken, &size, &tok);
            IDXGIObject_Release(dxgi_obj);
            if (FAILED(hr) || !tok.SurfaceToken)
                return FAILED(hr) ? E_INVALIDARG : E_INVALIDARG;

            if (!visual->content_surface_res_id)
            {
                hr = dcomp_channel_create_resource(visual->device, DCOMP_RESOURCE_SURFACE,
                        &visual->content_surface_res_id);
                if (FAILED(hr))
                    return hr;
            }
            cmd[0] = DCompCommandSetSurfaceToken;
            cmd[1] = visual->content_surface_res_id;
            cmd[2] = (UINT)(tok.SurfaceToken & 0xffffffffu);
            cmd[3] = (UINT)(tok.SurfaceToken >> 32);
            hr = dcomp_channel_write(visual->device, cmd, sizeof(cmd));
            if (FAILED(hr))
                return hr;
            surf_res_id = visual->content_surface_res_id;
        }
        else
        {
            return E_INVALIDARG;
        }
        IUnknown_AddRef(content);
    }

    if (visual->content)
        IUnknown_Release(visual->content);
    visual->content = content;
    return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_CONTENT, surf_res_id);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_AddVisual(IDCompositionVisual *iface,
        IDCompositionVisual *visual, BOOL insert_above, IDCompositionVisual *reference_visual)
{
    struct dcomp_visual *parent = impl_from_IDCompositionVisual(iface);
    struct dcomp_visual *child, *reference = NULL;
    UINT cmd[5];
    HRESULT hr;

    if (!visual || visual->lpVtbl != &dcomp_visual_vtbl || visual == iface)
        return E_INVALIDARG;
    child = impl_from_IDCompositionVisual(visual);
    if (child->device != parent->device || child->parent || child->target)
        return E_INVALIDARG;

    if (reference_visual)
    {
        if (reference_visual->lpVtbl != &dcomp_visual_vtbl)
            return E_INVALIDARG;
        reference = impl_from_IDCompositionVisual(reference_visual);
        if (reference->parent != parent)
            return E_INVALIDARG;
    }

    cmd[0] = DCompCommandAddVisualChild;
    cmd[1] = parent->res_id;
    cmd[2] = child->res_id;
    cmd[3] = insert_above ? 1u : 0u;
    cmd[4] = reference ? reference->res_id : 0u;
    hr = dcomp_channel_write(parent->device, cmd, sizeof(cmd));
    if (FAILED(hr))
        return hr;

    visual->lpVtbl->AddRef(visual);
    child->parent = parent;
    if (reference)
    {
        if (insert_above)
            list_add_after(&reference->entry, &child->entry);
        else
            list_add_before(&reference->entry, &child->entry);
    }
    else if (insert_above)
    {
        list_add_tail(&parent->children, &child->entry);
    }
    else
    {
        list_add_head(&parent->children, &child->entry);
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_RemoveVisual(IDCompositionVisual *iface,
        IDCompositionVisual *visual)
{
    struct dcomp_visual *parent = impl_from_IDCompositionVisual(iface);
    struct dcomp_visual *child;
    UINT cmd[3];
    HRESULT hr;

    if (!visual || visual->lpVtbl != &dcomp_visual_vtbl)
        return E_INVALIDARG;
    child = impl_from_IDCompositionVisual(visual);
    if (child->parent != parent)
        return E_INVALIDARG;

    cmd[0] = DCompCommandRemoveVisualChild;
    cmd[1] = parent->res_id;
    cmd[2] = child->res_id;
    hr = dcomp_channel_write(parent->device, cmd, sizeof(cmd));
    if (FAILED(hr))
        return hr;

    list_remove(&child->entry);
    child->parent = NULL;
    visual->lpVtbl->Release(visual);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_RemoveAllVisuals(IDCompositionVisual *iface)
{
    struct dcomp_visual *parent = impl_from_IDCompositionVisual(iface);
    UINT cmd[3];

    cmd[0] = DCompCommandRemoveVisualChild;
    cmd[1] = parent->res_id;
    cmd[2] = 0;
    (void)dcomp_channel_write(parent->device, cmd, sizeof(cmd));

    while (!list_empty(&parent->children))
    {
        struct dcomp_visual *child = LIST_ENTRY(parent->children.next, struct dcomp_visual, entry);
        list_remove(&child->entry);
        child->parent = NULL;
        dcomp_visual_Release(&child->IDCompositionVisual_iface);
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetCompositeMode(IDCompositionVisual *iface, UINT mode)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (mode > 2 && mode != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_int(visual->device, visual->res_id, 10, mode == 0xffffffffu ? (ULONGLONG)-1 : mode);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOpacityMode(IDCompositionVisual *iface, UINT mode)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (mode > 1 && mode != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_parameter(visual->device, visual->res_id, DCOMP_PARAM_VISUAL_OPACITY_MODE, mode);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetBackFaceVisibility(IDCompositionVisual *iface, UINT visibility)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (visibility > 1 && visibility != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_parameter(visual->device, visual->res_id, DCOMP_PARAM_VISUAL_BACK_FACE, visibility);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_EnableHeatMap(IDCompositionVisual *iface, const void *color)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_DisableHeatMap(IDCompositionVisual *iface)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_EnableRedrawRegions(IDCompositionVisual *iface)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_DisableRedrawRegions(IDCompositionVisual *iface)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetDepthMode(IDCompositionVisual *iface, UINT mode)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (mode > 1 && mode != 0xffffffffu)
        return E_INVALIDARG;
    return dcomp_channel_set_parameter(visual->device, visual->res_id, DCOMP_PARAM_VISUAL_DEPTH_MODE, mode);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetZ(IDCompositionVisual *iface, float offset)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (!is_finite_float(offset))
        return E_INVALIDARG;
    dcomp_channel_unbind_animation_range(visual->device, visual->res_id,
            DCOMP_ANIM_PROP_OFFSET_Z, DCOMP_ANIM_PROP_OFFSET_Z);
    return dcomp_channel_set_float(visual->device, visual->res_id, 3, offset);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOffsetZAnimation(IDCompositionVisual *iface,
        IDCompositionAnimation *animation)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return dcomp_channel_bind_animation(visual->device, visual->res_id, DCOMP_ANIM_PROP_OFFSET_Z, animation);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOpacity(IDCompositionVisual *iface, float opacity)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    if (!is_finite_float(opacity) || opacity < 0.0f || opacity > 1.0f)
        return E_INVALIDARG;
    dcomp_channel_unbind_animation_range(visual->device, visual->res_id,
            DCOMP_ANIM_PROP_OPACITY, DCOMP_ANIM_PROP_OPACITY);
    return dcomp_channel_set_float(visual->device, visual->res_id, 26, opacity);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetOpacityAnimation(IDCompositionVisual *iface,
        IDCompositionAnimation *animation)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return dcomp_channel_bind_animation(visual->device, visual->res_id, DCOMP_ANIM_PROP_OPACITY, animation);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransform4x4(IDCompositionVisual *iface, const void *matrix)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    const float *values = matrix;
    UINT i;

    if (!matrix)
    {
        dcomp_visual_set_transform_obj(visual, NULL);
        (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, 0);
        return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 0, NULL);
    }
    for (i = 0; i < 16; ++i)
        if (!is_finite_float(values[i]))
            return E_INVALIDARG;
    dcomp_visual_set_transform_obj(visual, NULL);
    (void)dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, 0);
    return dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 16, values);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransform3DObject(IDCompositionVisual *iface,
        IDCompositionTransform3D *transform)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    struct dcomp_transform *tr = dcomp_transform_from_unknown(transform);

    if (transform && (!tr || tr->device != visual->device))
        return E_INVALIDARG;
    dcomp_visual_set_transform_obj(visual, tr);
    (void)dcomp_channel_set_float_array(visual->device, visual->res_id, DCOMP_FARR_VISUAL_TRANSFORM, 0, NULL);
    return dcomp_channel_set_ref(visual->device, visual->res_id, DCOMP_REF_VISUAL_TRANSFORM, tr ? tr->res_id : 0);
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetVisible(IDCompositionVisual *iface, BOOL visible)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    return dcomp_channel_set_int(visual->device, visual->res_id, 38, !!visible);
}

static HRESULT dcomp_channel_set_handle(struct dcomp_device *device, DCOMP_COMMAND command, UINT res_id, HANDLE handle);

/* FIXME: a visual is as large as its content, so these settings change nothing */
static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransformMode(IDCompositionVisual *iface, UINT mode)
{
    TRACE("iface %p, mode %u.\n", iface, mode);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetInput(IDCompositionVisual *iface, HANDLE sink)
{
    struct dcomp_visual *visual = impl_from_IDCompositionVisual(iface);
    HRESULT hr;

    TRACE("iface %p, sink %p.\n", iface, sink);

    /* A sink takes the input of one visual only */
    if (FAILED(hr = dcomp_channel_set_handle(visual->device, DCompCommandSetInputSink, visual->res_id, sink)))
        hr = hr == HRESULT_FROM_NT(STATUS_INVALID_HANDLE) ? HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE) : E_FAIL;
    return hr;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetWidth(IDCompositionVisual *iface, float width)
{
    TRACE("iface %p, width %.8e.\n", iface, width);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetHeight(IDCompositionVisual *iface, float height)
{
    TRACE("iface %p, height %.8e.\n", iface, height);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetRelativeOffsetX(IDCompositionVisual *iface, float offset)
{
    TRACE("iface %p, offset %.8e.\n", iface, offset);
    if (!offset)
        return S_OK;
    /* TODO: move the visual by a part of the size of its parent */
    FIXME("iface %p, offset %.8e stub!\n", iface, offset);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetRelativeOffsetY(IDCompositionVisual *iface, float offset)
{
    TRACE("iface %p, offset %.8e.\n", iface, offset);
    if (!offset)
        return S_OK;
    /* TODO: move the visual by a part of the size of its parent */
    FIXME("iface %p, offset %.8e stub!\n", iface, offset);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetRelativeWidth(IDCompositionVisual *iface, float width)
{
    TRACE("iface %p, width %.8e.\n", iface, width);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetRelativeHeight(IDCompositionVisual *iface, float height)
{
    TRACE("iface %p, height %.8e.\n", iface, height);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetInteraction(IDCompositionVisual *iface, IUnknown *interaction)
{
    FIXME("iface %p, interaction %p stub!\n", iface, interaction);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransparentForInput(IDCompositionVisual *iface, BOOL transparent)
{
    TRACE("iface %p, transparent %d.\n", iface, transparent);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetRasterizationScaleOverride(IDCompositionVisual *iface, float scale)
{
    FIXME("iface %p, scale %.8e stub!\n", iface, scale);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_Reserved45(IDCompositionVisual *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_Reserved46(IDCompositionVisual *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_EnablePixelSnapping(IDCompositionVisual *iface, BOOL enable)
{
    TRACE("iface %p, enable %d.\n", iface, enable);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_ProtectContents(IDCompositionVisual *iface, BOOL protect)
{
    FIXME("iface %p, protect %d stub!\n", iface, protect);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_RedirectMouseToHwnd(IDCompositionVisual *iface, HWND window, ULONG a, ULONG b)
{
    FIXME("iface %p, window %p, %#lx, %#lx stub!\n", iface, window, a, b);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_visual_SetTransformParent2(IDCompositionVisual *iface, IDCompositionVisual *visual)
{
    FIXME("iface %p, visual %p stub!\n", iface, visual);
    return E_NOTIMPL;
}

static const IDCompositionVisualVtbl dcomp_visual_vtbl =
{
    dcomp_visual_QueryInterface,
    dcomp_visual_AddRef,
    dcomp_visual_Release,
    dcomp_visual_SetOffsetXAnimation,
    dcomp_visual_SetOffsetX,
    dcomp_visual_SetOffsetYAnimation,
    dcomp_visual_SetOffsetY,
    dcomp_visual_SetTransformObject,
    dcomp_visual_SetTransform,
    dcomp_visual_SetTransformParent,
    dcomp_visual_SetEffect,
    dcomp_visual_SetBitmapInterpolationMode,
    dcomp_visual_SetBorderMode,
    dcomp_visual_SetClipObject,
    dcomp_visual_SetClip,
    dcomp_visual_SetContent,
    dcomp_visual_AddVisual,
    dcomp_visual_RemoveVisual,
    dcomp_visual_RemoveAllVisuals,
    dcomp_visual_SetCompositeMode,
    dcomp_visual_SetOpacityMode,
    dcomp_visual_SetBackFaceVisibility,
    dcomp_visual_EnableHeatMap,
    dcomp_visual_DisableHeatMap,
    dcomp_visual_EnableRedrawRegions,
    dcomp_visual_DisableRedrawRegions,
    dcomp_visual_SetDepthMode,
    dcomp_visual_SetOffsetZAnimation,
    dcomp_visual_SetOffsetZ,
    dcomp_visual_SetOpacityAnimation,
    dcomp_visual_SetOpacity,
    dcomp_visual_SetTransform3DObject,
    dcomp_visual_SetTransform4x4,
    dcomp_visual_SetVisible,
    dcomp_visual_SetTransformMode,
    dcomp_visual_SetInput,
    dcomp_visual_SetWidth,
    dcomp_visual_SetHeight,
    dcomp_visual_SetRelativeOffsetX,
    dcomp_visual_SetRelativeOffsetY,
    dcomp_visual_SetRelativeWidth,
    dcomp_visual_SetRelativeHeight,
    dcomp_visual_SetInteraction,
    dcomp_visual_SetTransparentForInput,
    dcomp_visual_SetRasterizationScaleOverride,
    dcomp_visual_Reserved45,
    dcomp_visual_Reserved46,
    dcomp_visual_EnablePixelSnapping,
    dcomp_visual_ProtectContents,
    dcomp_visual_RedirectMouseToHwnd,
    dcomp_visual_SetTransformParent2,
};

/* ==================== IDCompositionTarget ==================== */

static HRESULT STDMETHODCALLTYPE dcomp_target_QueryInterface(IDCompositionTarget *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionTarget_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_target_AddRef(IDCompositionTarget *iface)
{
    struct dcomp_target *target = impl_from_IDCompositionTarget(iface);
    return InterlockedIncrement(&target->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_target_Release(IDCompositionTarget *iface)
{
    struct dcomp_target *target = impl_from_IDCompositionTarget(iface);
    ULONG refcount = InterlockedDecrement(&target->refcount);

    if (!refcount)
    {
        EnterCriticalSection(&target->device->lock);
        list_remove(&target->entry);
        LeaveCriticalSection(&target->device->lock);

        if (target->root)
        {
            impl_from_IDCompositionVisual(target->root)->target = NULL;
            target->root->lpVtbl->Release(target->root);
        }
        dcomp_channel_release_resource(target->device, target->res_id);
        if (target->binding_id)
        {
            DWM_DCOMP_EXCHANGE req;
            memset(&req, 0, sizeof(req));
            req.StructSize = sizeof(req);
            req.Op = DWM_DCOMP_OP_UNBIND_TARGET;
            req.BindingId = target->binding_id;
            NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
        }
        dcomp_device_release(target->device);
        free(target);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_target_SetRoot(IDCompositionTarget *iface, IDCompositionVisual *root)
{
    struct dcomp_target *target = impl_from_IDCompositionTarget(iface);
    struct dcomp_visual *visual = NULL;
    IDCompositionVisual *previous;
    HRESULT hr;

    if (root)
    {
        if (root->lpVtbl != &dcomp_visual_vtbl)
            return E_INVALIDARG;
        visual = impl_from_IDCompositionVisual(root);
        if (visual->device != target->device || visual->parent ||
            (visual->target && visual->target != target))
            return E_INVALIDARG;
    }

    hr = dcomp_channel_set_ref(target->device, target->res_id, DCOMP_REF_TARGET_ROOT,
            visual ? visual->res_id : 0);
    if (FAILED(hr))
        return hr;

    if (root)
        root->lpVtbl->AddRef(root);
    previous = target->root;
    if (previous)
        impl_from_IDCompositionVisual(previous)->target = NULL;
    target->root = root;
    if (visual)
        visual->target = target;
    if (previous)
        previous->lpVtbl->Release(previous);
    return S_OK;
}

static const IDCompositionTargetVtbl dcomp_target_vtbl =
{
    dcomp_target_QueryInterface,
    dcomp_target_AddRef,
    dcomp_target_Release,
    dcomp_target_SetRoot,
};

/* ==================== IDCompositionDevice ==================== */

ULONG dcomp_device_addref(struct dcomp_device *device)
{
    return InterlockedIncrement(&device->refcount);
}

ULONG dcomp_device_release(struct dcomp_device *device)
{
    ULONG refcount = InterlockedDecrement(&device->refcount);

    if (!refcount)
    {
        struct dcomp_anim_binding *cur, *next;
        LIST_FOR_EACH_ENTRY_SAFE(cur, next, &device->anim_bindings, struct dcomp_anim_binding, entry)
        {
            list_remove(&cur->entry);
            free(cur);
        }
        if (device->commit_event)
            CloseHandle(device->commit_event);
        if (device->channel_id)
            (void)NtDCompositionDestroyChannel(device->channel_id);
        DeleteCriticalSection(&device->lock);
        if (device->rendering_device)
            IUnknown_Release(device->rendering_device);
        free(device);
    }
    return refcount;
}

static HRESULT dcomp_device_query_interface(struct dcomp_device *device, REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionDevice2_local) ||
        IsEqualGUID(iid, &IID_IDCompositionDevice3_local))
        *out = &device->IDCompositionDevice3_iface;
    else if (IsEqualGUID(iid, &IID_IDCompositionDeviceInternal2_local))
        *out = &device->IDCompositionDeviceInternal2_iface;
    else if (IsEqualGUID(iid, &IID_IDCompositionDesktopDevice_local) ||
             IsEqualGUID(iid, &IID_IDCompositionDesktopDevicePartner6_local))
        *out = &device->IDCompositionDesktopDevice_iface;
    else if (IsEqualGUID(iid, &IID_IDCompositionDevice_local))
        *out = &device->IDCompositionDevice_iface;
    else
        return E_NOINTERFACE;

    dcomp_device_addref(device);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_QueryInterface(IDCompositionDevice *iface, REFIID iid, void **out)
{
    return dcomp_device_query_interface(impl_from_IDCompositionDevice(iface), iid, out);
}

static ULONG STDMETHODCALLTYPE dcomp_device_AddRef(IDCompositionDevice *iface)
{
    return dcomp_device_addref(impl_from_IDCompositionDevice(iface));
}

static ULONG STDMETHODCALLTYPE dcomp_device_Release(IDCompositionDevice *iface)
{
    return dcomp_device_release(impl_from_IDCompositionDevice(iface));
}

static HRESULT STDMETHODCALLTYPE dcomp_device_WaitForCommitCompletion(IDCompositionDevice *iface);

static void CALLBACK dcomp_device_commit_done(PTP_CALLBACK_INSTANCE instance, void *context)
{
    struct dcomp_device *device = context;
    UINT commit_id;

    EnterCriticalSection(&device->lock);
    commit_id = device->last_commit_id;
    LeaveCriticalSection(&device->lock);

    if (FAILED(dcomp_device_WaitForCommitCompletion(&device->IDCompositionDevice_iface)))
        WARN("Commit %u was not confirmed.\n", commit_id);

    EnterCriticalSection(&device->lock);
    if ((INT)(commit_id - device->confirmed_commit_id) > 0)
        device->confirmed_commit_id = commit_id;
    if (device->commit_event)
        SetEvent(device->commit_event);
    LeaveCriticalSection(&device->lock);
    dcomp_device_release(device);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_Commit(IDCompositionDevice *iface)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    struct list dropped = LIST_INIT(dropped);
    struct dcomp_surface *surface;
    UINT commit_id = 0;
    BOOLEAN state = FALSE;
    LONG status;
    HRESULT hr;

    EnterCriticalSection(&device->lock);
    LIST_FOR_EACH_ENTRY(surface, &device->surfaces, struct dcomp_surface, entry)
    {
        if (surface->dirty && !surface->drawing)
        {
            hr = dcomp_surface_publish(surface);
            if (FAILED(hr))
            {
                LeaveCriticalSection(&device->lock);
                return hr;
            }
        }
    }

    if (!device->channel_id)
    {
        LeaveCriticalSection(&device->lock);
        return S_OK;
    }

    hr = dcomp_channel_flush_locked(device);
    if (FAILED(hr))
    {
        LeaveCriticalSection(&device->lock);
        return hr;
    }

    status = NtDCompositionCommitChannel(device->channel_id, &commit_id, &state, 1, NULL, NULL, NULL, 0);
    if (status >= 0)
    {
        list_move_tail(&dropped, &device->dropped_tiles);
        device->last_commit_id = commit_id;
        if (device->commit_event)
        {
            dcomp_device_addref(device);
            if (!TrySubmitThreadpoolCallback(dcomp_device_commit_done, device, NULL))
            {
                SetEvent(device->commit_event);
                dcomp_device_release(device);
            }
        }
    }
    LeaveCriticalSection(&device->lock);
    dcomp_virtual_free_tiles(&dropped);
    return status >= 0 ? S_OK : HRESULT_FROM_NT(status);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_WaitForCommitCompletion(IDCompositionDevice *iface)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    DWM_DCOMP_EXCHANGE req;
    UINT channel_id, commit_id;
    NTSTATUS status;

    EnterCriticalSection(&device->lock);
    channel_id = device->channel_id;
    commit_id = device->last_commit_id;
    LeaveCriticalSection(&device->lock);

    if (!channel_id || !commit_id)
        return S_OK;

    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Op = DWM_DCOMP_OP_WAIT_CHANNEL;
    req.ChannelId = channel_id;
    req.CommitId = commit_id;
    req.TimeoutMs = 5000;
    status = (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
    if (status == STATUS_DEVICE_NOT_READY)
        return S_OK;
    if (status == STATUS_TIMEOUT)
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    return status >= 0 ? S_OK : HRESULT_FROM_NT(status);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_GetFrameStatistics(IDCompositionDevice *iface, void *statistics)
{
    typedef struct
    {
        LARGE_INTEGER lastFrameTime;
        DXGI_RATIONAL currentCompositionRate;
        LARGE_INTEGER currentTime;
        LARGE_INTEGER timeFrequency;
        LARGE_INTEGER nextEstimatedFrameTime;
    } DCOMP_FRAME_STATS_LOCAL;
    DCOMP_FRAME_STATS_LOCAL *stats = statistics;
    LONGLONG shown, period;

    if (!stats)
        return E_POINTER;
    QueryPerformanceFrequency(&stats->timeFrequency);
    dcomp_clock_last_frame(&shown, &period);
    QueryPerformanceCounter(&stats->currentTime);
    if (period <= 0)
        period = stats->timeFrequency.QuadPart / 60;
    if (shown <= 0 || shown > stats->currentTime.QuadPart)
        shown = stats->currentTime.QuadPart - period;
    /* The compositor ticks while it draws nothing, and the next blank is too close for what is committed now */
    stats->lastFrameTime.QuadPart = shown + (stats->currentTime.QuadPart - shown) / period * period;
    stats->nextEstimatedFrameTime.QuadPart = stats->lastFrameTime.QuadPart + 2 * period;
    stats->currentCompositionRate.Numerator = (UINT)stats->timeFrequency.QuadPart;
    stats->currentCompositionRate.Denominator = (UINT)period;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateTargetForHwnd(IDCompositionDevice *iface,
        HWND window, BOOL topmost, IDCompositionTarget **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    struct dcomp_target *target;
    DWM_DCOMP_EXCHANGE req;
    UINT cmd[6];
    NTSTATUS status;
    HRESULT hr;

    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!IsWindow(window))
        return E_INVALIDARG;

    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Op = DWM_DCOMP_OP_BIND_TARGET;
    req.Window = (ULONGLONG)(ULONG_PTR)window;
    req.Flags = topmost ? 1u : 0u;
    status = (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
    if (status == STATUS_OBJECT_NAME_COLLISION)
        return DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED;
    if (status == STATUS_ACCESS_DENIED)
        return E_ACCESSDENIED;
    if (status == STATUS_INVALID_HANDLE)
        return E_INVALIDARG;
    if (status < 0)
        return HRESULT_FROM_NT(status);

    target = calloc(1, sizeof(*target));
    if (!target)
    {
        req.Op = DWM_DCOMP_OP_UNBIND_TARGET;
        NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_DCOMP);
        return E_OUTOFMEMORY;
    }

    target->IDCompositionTarget_iface.lpVtbl = &dcomp_target_vtbl;
    target->refcount = 1;
    target->device = device;
    target->window = window;
    target->topmost = !!topmost;
    target->binding_id = req.BindingId;
    dcomp_device_addref(device);

    EnterCriticalSection(&device->lock);
    list_add_tail(&device->targets, &target->entry);
    LeaveCriticalSection(&device->lock);

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_HWND_TARGET, &target->res_id);
    if (SUCCEEDED(hr))
    {
        ULONGLONG hwnd_val = (ULONGLONG)(ULONG_PTR)window;
        cmd[0] = DCompCommandSetTargetWindow;
        cmd[1] = target->res_id;
        cmd[2] = (UINT)(hwnd_val & 0xffffffffu);
        cmd[3] = (UINT)(hwnd_val >> 32);
        cmd[4] = target->topmost ? 1u : 0u;
        cmd[5] = target->binding_id;
        hr = dcomp_channel_write(device, cmd, sizeof(cmd));
    }
    if (FAILED(hr))
    {
        dcomp_target_Release(&target->IDCompositionTarget_iface);
        return hr;
    }

    *out = &target->IDCompositionTarget_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateVisual(IDCompositionDevice *iface, IDCompositionVisual **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    struct dcomp_visual *visual;
    HRESULT hr;

    if (!out)
        return E_POINTER;
    *out = NULL;
    visual = calloc(1, sizeof(*visual));
    if (!visual)
        return E_OUTOFMEMORY;

    visual->IDCompositionVisual_iface.lpVtbl = &dcomp_visual_vtbl;
    visual->refcount = 1;
    visual->device = device;
    dcomp_device_addref(device);
    list_init(&visual->entry);
    list_init(&visual->children);

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_VISUAL, &visual->res_id);
    if (FAILED(hr))
    {
        dcomp_visual_Release(&visual->IDCompositionVisual_iface);
        return hr;
    }

    *out = &visual->IDCompositionVisual_iface;
    return S_OK;
}

static HRESULT dcomp_channel_set_handle(struct dcomp_device *device, DCOMP_COMMAND command, UINT res_id, HANDLE handle)
{
    ULONGLONG value = (ULONG_PTR)handle;
    UINT cmd[4] = {command, res_id, (UINT)value, (UINT)(value >> 32)};
    HRESULT hr;

    EnterCriticalSection(&device->lock);
    /* The kernel reads the handle when it takes the command, so the command cannot wait for the next commit */
    if (SUCCEEDED(hr = dcomp_channel_write_locked(device, cmd, sizeof(cmd))))
        hr = dcomp_channel_flush_locked(device);
    LeaveCriticalSection(&device->lock);
    return hr;
}

static HRESULT dcomp_target_create_shared(struct dcomp_device *device, HANDLE handle, IDCompositionTarget **out)
{
    struct dcomp_target *target;
    HRESULT hr;

    if (!(target = calloc(1, sizeof(*target))))
        return E_OUTOFMEMORY;

    target->IDCompositionTarget_iface.lpVtbl = &dcomp_target_vtbl;
    target->refcount = 1;
    target->device = device;
    dcomp_device_addref(device);

    EnterCriticalSection(&device->lock);
    list_add_tail(&device->targets, &target->entry);
    LeaveCriticalSection(&device->lock);

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_SHARED_TARGET, &target->res_id);
    if (SUCCEEDED(hr))
        hr = dcomp_channel_set_handle(device, DCompCommandSetSharedHandle, target->res_id, handle);
    if (FAILED(hr))
    {
        dcomp_target_Release(&target->IDCompositionTarget_iface);
        return hr;
    }
    *out = &target->IDCompositionTarget_iface;
    return S_OK;
}

static HRESULT dcomp_visual_create_shared(struct dcomp_device *device, HANDLE handle, IDCompositionVisual **out)
{
    IDCompositionVisual *visual;
    HRESULT hr;

    if (FAILED(hr = dcomp_device_CreateVisual(&device->IDCompositionDevice_iface, &visual)))
        return hr;
    if (FAILED(hr = dcomp_channel_set_handle(device, DCompCommandSetSharedHandle, impl_from_IDCompositionVisual(visual)->res_id, handle)))
    {
        visual->lpVtbl->Release(visual);
        return hr;
    }
    *out = visual;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateSurface(IDCompositionDevice *iface,
        UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode,
        IDCompositionSurface **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!width || !height)
        return E_INVALIDARG;
    return dcomp_surface_create(device, device->rendering_device, width, height, format, alpha_mode, out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateVirtualSurface(IDCompositionDevice *iface,
        UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode,
        IDCompositionVirtualSurface **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);

    return dcomp_virtual_surface_create(device, device->rendering_device, width, height, format, alpha_mode, out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateSurfaceFromHandle(IDCompositionDevice *iface,
        HANDLE handle, IUnknown **out)
{
    struct dcomp_wrapped_surface *surface;
    HRESULT hr;

    TRACE("iface %p, handle %p, out %p.\n", iface, handle, out);

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (FAILED(hr = dcomp_wrapped_surface_create(impl_from_IDCompositionDevice(iface), &surface)))
        return hr;
    if (handle)
        hr = dcomp_channel_set_handle(surface->device, DCompCommandSetSharedHandle, surface->res_id, handle);
    if (FAILED(hr))
    {
        IUnknown_Release(&surface->IUnknown_iface);
        if (hr == HRESULT_FROM_NT(STATUS_ACCESS_DENIED))
            return E_ACCESSDENIED;
        if (hr == HRESULT_FROM_NT(STATUS_INVALID_HANDLE) || hr == HRESULT_FROM_NT(STATUS_OBJECT_TYPE_MISMATCH))
            return E_HANDLE;
        return hr;
    }
    *out = &surface->IUnknown_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateSurfaceFromHwnd(IDCompositionDevice *iface,
        HWND window, IUnknown **out)
{
    struct dcomp_wrapped_surface *surface;
    DWM_THUMBNAIL_REQUEST req;
    NTSTATUS status;
    HRESULT hr;

    TRACE("iface %p, window %p, out %p.\n", iface, window, out);

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    memset(&req, 0, sizeof(req));
    req.StructSize = sizeof(req);
    req.Action = DWM_THUMBNAIL_REGISTER_CONTENT;
    req.Source = (ULONG_PTR)window;
    status = (NTSTATUS)NtUserCallOneParam((DWORD_PTR)&req, DWM_ROUTINE_THUMBNAIL);
    if (status < 0)
        return status == STATUS_INVALID_PARAMETER ? E_INVALIDARG : HRESULT_FROM_NT(status);
    if (FAILED(hr = dcomp_wrapped_surface_create(impl_from_IDCompositionDevice(iface), &surface)))
    {
        dcomp_thumbnail_unregister(req.Id);
        return hr;
    }
    surface->thumbnail_id = req.Id;
    if (FAILED(hr = dcomp_channel_set_token(surface->device, surface->res_id, DWM_THUMBNAIL_TOKEN | req.Id)))
    {
        IUnknown_Release(&surface->IUnknown_iface);
        return hr;
    }
    *out = &surface->IUnknown_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateTranslateTransform(IDCompositionDevice *iface,
        IDCompositionTranslateTransform **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_TRANSLATE, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateScaleTransform(IDCompositionDevice *iface,
        IDCompositionScaleTransform **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_SCALE, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateRotateTransform(IDCompositionDevice *iface,
        IDCompositionRotateTransform **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_ROTATE, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateSkewTransform(IDCompositionDevice *iface,
        IDCompositionSkewTransform **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_SKEW, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateMatrixTransform(IDCompositionDevice *iface,
        IDCompositionMatrixTransform **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_MATRIX, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateTransformGroup(IDCompositionDevice *iface,
        IDCompositionTransform **transforms, UINT count, IDCompositionTransform **out)
{
    return dcomp_create_transform_group(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_GROUP,
            (void *const *)transforms, count, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateTranslateTransform3D(IDCompositionDevice *iface,
        IDCompositionTranslateTransform3D **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_TRANSLATE_3D, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateScaleTransform3D(IDCompositionDevice *iface,
        IDCompositionScaleTransform3D **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_SCALE_3D, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateRotateTransform3D(IDCompositionDevice *iface,
        IDCompositionRotateTransform3D **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_ROTATE_3D, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateMatrixTransform3D(IDCompositionDevice *iface,
        IDCompositionMatrixTransform3D **out)
{
    return dcomp_create_transform(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_MATRIX_3D, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateTransform3DGroup(IDCompositionDevice *iface,
        IDCompositionTransform3D **transforms, UINT count, IDCompositionTransform3D **out)
{
    return dcomp_create_transform_group(impl_from_IDCompositionDevice(iface), DCOMP_TRANSFORM_GROUP_3D,
            (void *const *)transforms, count, (void **)out);
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateEffectGroup(IDCompositionDevice *iface,
        IDCompositionEffectGroup **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    struct dcomp_effect_group *eff;
    HRESULT hr;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    eff = calloc(1, sizeof(*eff));
    if (!eff)
        return E_OUTOFMEMORY;
    eff->IDCompositionEffectGroup_iface.lpVtbl = &dcomp_effect_group_vtbl;
    eff->refcount = 1;
    eff->device = device;
    dcomp_device_addref(device);

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_EFFECT_GROUP, &eff->res_id);
    if (FAILED(hr))
    {
        dcomp_effect_group_Release(&eff->IDCompositionEffectGroup_iface);
        return hr;
    }
    *out = &eff->IDCompositionEffectGroup_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateRectangleClip(IDCompositionDevice *iface,
        IDCompositionRectangleClip **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    static const float unbounded[DCOMP_PARAM_CLIP_COUNT] =
            {-DCOMP_CLIP_UNBOUNDED, -DCOMP_CLIP_UNBOUNDED, DCOMP_CLIP_UNBOUNDED, DCOMP_CLIP_UNBOUNDED};
    struct dcomp_rectangle_clip *clip;
    HRESULT hr;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    clip = calloc(1, sizeof(*clip));
    if (!clip)
        return E_OUTOFMEMORY;

    clip->IDCompositionRectangleClip_iface.lpVtbl = &dcomp_rectangle_clip_vtbl;
    clip->refcount = 1;
    clip->device = device;
    dcomp_device_addref(device);

    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_RECTANGLE_CLIP, &clip->res_id);
    if (SUCCEEDED(hr))
        hr = dcomp_channel_set_parameters(device, clip->res_id, 0, DCOMP_PARAM_CLIP_COUNT, unbounded);
    if (FAILED(hr))
    {
        dcomp_rectangle_clip_Release(&clip->IDCompositionRectangleClip_iface);
        return hr;
    }
    *out = &clip->IDCompositionRectangleClip_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CreateAnimation(IDCompositionDevice *iface,
        IDCompositionAnimation **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDevice(iface);
    struct dcomp_animation *anim;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    anim = calloc(1, sizeof(*anim));
    if (!anim)
        return E_OUTOFMEMORY;
    anim->IDCompositionAnimation_iface.lpVtbl = &dcomp_animation_vtbl;
    anim->refcount = 1;
    anim->device = device;
    anim->last_offset = -1.0;
    dcomp_device_addref(device);
    *out = &anim->IDCompositionAnimation_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_device_CheckDeviceState(IDCompositionDevice *iface, BOOL *valid)
{
    if (!valid)
        return E_POINTER;
    *valid = TRUE;
    return S_OK;
}

static const IDCompositionDeviceVtbl dcomp_device_vtbl =
{
    dcomp_device_QueryInterface,
    dcomp_device_AddRef,
    dcomp_device_Release,
    dcomp_device_Commit,
    dcomp_device_WaitForCommitCompletion,
    dcomp_device_GetFrameStatistics,
    dcomp_device_CreateTargetForHwnd,
    dcomp_device_CreateVisual,
    dcomp_device_CreateSurface,
    dcomp_device_CreateVirtualSurface,
    dcomp_device_CreateSurfaceFromHandle,
    dcomp_device_CreateSurfaceFromHwnd,
    dcomp_device_CreateTranslateTransform,
    dcomp_device_CreateScaleTransform,
    dcomp_device_CreateRotateTransform,
    dcomp_device_CreateSkewTransform,
    dcomp_device_CreateMatrixTransform,
    dcomp_device_CreateTransformGroup,
    dcomp_device_CreateTranslateTransform3D,
    dcomp_device_CreateScaleTransform3D,
    dcomp_device_CreateRotateTransform3D,
    dcomp_device_CreateMatrixTransform3D,
    dcomp_device_CreateTransform3DGroup,
    dcomp_device_CreateEffectGroup,
    dcomp_device_CreateRectangleClip,
    dcomp_device_CreateAnimation,
    dcomp_device_CheckDeviceState,
};

/* ==================== IDCompositionSurfaceFactory ==================== */

struct IDCompositionSurfaceFactoryVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDCompositionSurfaceFactory *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDCompositionSurfaceFactory *iface);
    ULONG (STDMETHODCALLTYPE *Release)(IDCompositionSurfaceFactory *iface);
    HRESULT (STDMETHODCALLTYPE *CreateSurface)(IDCompositionSurfaceFactory *iface, UINT width, UINT height,
            DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionSurface **out);
    HRESULT (STDMETHODCALLTYPE *CreateVirtualSurface)(IDCompositionSurfaceFactory *iface, UINT width, UINT height,
            DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionVirtualSurface **out);
};

struct dcomp_surface_factory
{
    IDCompositionSurfaceFactory IDCompositionSurfaceFactory_iface;
    LONG refcount;
    struct dcomp_device *device;
    IUnknown *rendering_device;
};

static inline struct dcomp_surface_factory *impl_from_IDCompositionSurfaceFactory(IDCompositionSurfaceFactory *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_surface_factory, IDCompositionSurfaceFactory_iface);
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_factory_QueryInterface(IDCompositionSurfaceFactory *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionSurfaceFactory_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_surface_factory_AddRef(IDCompositionSurfaceFactory *iface)
{
    return InterlockedIncrement(&impl_from_IDCompositionSurfaceFactory(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE dcomp_surface_factory_Release(IDCompositionSurfaceFactory *iface)
{
    struct dcomp_surface_factory *factory = impl_from_IDCompositionSurfaceFactory(iface);
    ULONG refcount = InterlockedDecrement(&factory->refcount);

    if (!refcount)
    {
        IUnknown_Release(factory->rendering_device);
        dcomp_device_release(factory->device);
        free(factory);
    }
    return refcount;
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_factory_CreateSurface(IDCompositionSurfaceFactory *iface,
        UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionSurface **out)
{
    struct dcomp_surface_factory *factory = impl_from_IDCompositionSurfaceFactory(iface);

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!width || !height)
        return E_INVALIDARG;
    return dcomp_surface_create(factory->device, factory->rendering_device, width, height, format, alpha_mode, out);
}

static HRESULT STDMETHODCALLTYPE dcomp_surface_factory_CreateVirtualSurface(IDCompositionSurfaceFactory *iface,
        UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha_mode, IDCompositionVirtualSurface **out)
{
    struct dcomp_surface_factory *factory = impl_from_IDCompositionSurfaceFactory(iface);

    return dcomp_virtual_surface_create(factory->device, factory->rendering_device, width, height, format, alpha_mode, out);
}

static const struct IDCompositionSurfaceFactoryVtbl dcomp_surface_factory_vtbl =
{
    dcomp_surface_factory_QueryInterface,
    dcomp_surface_factory_AddRef,
    dcomp_surface_factory_Release,
    dcomp_surface_factory_CreateSurface,
    dcomp_surface_factory_CreateVirtualSurface,
};

static HRESULT dcomp_surface_factory_create(struct dcomp_device *device, IUnknown *rendering_device, IUnknown **out)
{
    struct dcomp_surface_factory *factory;

    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!rendering_device)
        return E_INVALIDARG;
    if (!(factory = calloc(1, sizeof(*factory))))
        return E_OUTOFMEMORY;

    factory->IDCompositionSurfaceFactory_iface.lpVtbl = &dcomp_surface_factory_vtbl;
    factory->refcount = 1;
    factory->device = device;
    dcomp_device_addref(device);
    factory->rendering_device = rendering_device;
    IUnknown_AddRef(rendering_device);
    *out = (IUnknown *)&factory->IDCompositionSurfaceFactory_iface;
    return S_OK;
}

#define DEFINE_DCOMP_MODERN_DEVICE_METHODS(prefix, iface_type, impl_func) \
    static HRESULT STDMETHODCALLTYPE prefix##_QueryInterface(iface_type *iface, REFIID iid, void **out) \
    { return dcomp_device_query_interface(impl_func(iface), iid, out); } \
    static ULONG STDMETHODCALLTYPE prefix##_AddRef(iface_type *iface) \
    { return dcomp_device_addref(impl_func(iface)); } \
    static ULONG STDMETHODCALLTYPE prefix##_Release(iface_type *iface) \
    { return dcomp_device_release(impl_func(iface)); } \
    static HRESULT STDMETHODCALLTYPE prefix##_Commit(iface_type *iface) \
    { return dcomp_device_Commit(&impl_func(iface)->IDCompositionDevice_iface); } \
    static HRESULT STDMETHODCALLTYPE prefix##_WaitForCommitCompletion(iface_type *iface) \
    { return dcomp_device_WaitForCommitCompletion(&impl_func(iface)->IDCompositionDevice_iface); } \
    static HRESULT STDMETHODCALLTYPE prefix##_GetFrameStatistics(iface_type *iface, void *statistics) \
    { return dcomp_device_GetFrameStatistics(&impl_func(iface)->IDCompositionDevice_iface, statistics); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateVisual(iface_type *iface, IDCompositionVisual **out) \
    { return dcomp_device_CreateVisual(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateSurfaceFactory(iface_type *iface, IUnknown *rd, IUnknown **out) \
    { return dcomp_surface_factory_create(impl_func(iface), rd, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateSurface(iface_type *iface, UINT w, UINT h, DXGI_FORMAT f, DXGI_ALPHA_MODE a, IDCompositionSurface **out) \
    { return dcomp_device_CreateSurface(&impl_func(iface)->IDCompositionDevice_iface, w, h, f, a, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateVirtualSurface(iface_type *iface, UINT w, UINT h, DXGI_FORMAT f, DXGI_ALPHA_MODE a, IDCompositionVirtualSurface **out) \
    { return dcomp_device_CreateVirtualSurface(&impl_func(iface)->IDCompositionDevice_iface, w, h, f, a, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateTranslateTransform(iface_type *iface, IDCompositionTranslateTransform **out) \
    { return dcomp_device_CreateTranslateTransform(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateScaleTransform(iface_type *iface, IDCompositionScaleTransform **out) \
    { return dcomp_device_CreateScaleTransform(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateRotateTransform(iface_type *iface, IDCompositionRotateTransform **out) \
    { return dcomp_device_CreateRotateTransform(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateSkewTransform(iface_type *iface, IDCompositionSkewTransform **out) \
    { return dcomp_device_CreateSkewTransform(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateMatrixTransform(iface_type *iface, IDCompositionMatrixTransform **out) \
    { return dcomp_device_CreateMatrixTransform(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateTransformGroup(iface_type *iface, IDCompositionTransform **t, UINT c, IDCompositionTransform **out) \
    { return dcomp_device_CreateTransformGroup(&impl_func(iface)->IDCompositionDevice_iface, t, c, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateTranslateTransform3D(iface_type *iface, IDCompositionTranslateTransform3D **out) \
    { return dcomp_device_CreateTranslateTransform3D(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateScaleTransform3D(iface_type *iface, IDCompositionScaleTransform3D **out) \
    { return dcomp_device_CreateScaleTransform3D(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateRotateTransform3D(iface_type *iface, IDCompositionRotateTransform3D **out) \
    { return dcomp_device_CreateRotateTransform3D(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateMatrixTransform3D(iface_type *iface, IDCompositionMatrixTransform3D **out) \
    { return dcomp_device_CreateMatrixTransform3D(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateTransform3DGroup(iface_type *iface, IDCompositionTransform3D **t, UINT c, IDCompositionTransform3D **out) \
    { return dcomp_device_CreateTransform3DGroup(&impl_func(iface)->IDCompositionDevice_iface, t, c, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateEffectGroup(iface_type *iface, IDCompositionEffectGroup **out) \
    { return dcomp_device_CreateEffectGroup(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateRectangleClip(iface_type *iface, IDCompositionRectangleClip **out) \
    { return dcomp_device_CreateRectangleClip(&impl_func(iface)->IDCompositionDevice_iface, out); } \
    static HRESULT STDMETHODCALLTYPE prefix##_CreateAnimation(iface_type *iface, IDCompositionAnimation **out) \
    { return dcomp_device_CreateAnimation(&impl_func(iface)->IDCompositionDevice_iface, out); }

DEFINE_DCOMP_MODERN_DEVICE_METHODS(dcomp_device3, IDCompositionDevice3, impl_from_IDCompositionDevice3)
DEFINE_DCOMP_MODERN_DEVICE_METHODS(dcomp_desktop_device, IDCompositionDesktopDevice, impl_from_IDCompositionDesktopDevice)

#define DCOMP_DEVICE3_CREATE_EFFECT(name, kind) \
    static HRESULT STDMETHODCALLTYPE dcomp_device3_Create##name##Effect(IDCompositionDevice3 *iface, void **out) \
    { \
        return dcomp_create_filter_effect(impl_from_IDCompositionDevice3(iface), kind, out); \
    }

DCOMP_DEVICE3_CREATE_EFFECT(GaussianBlur, DCOMP_FILTER_BLUR)
DCOMP_DEVICE3_CREATE_EFFECT(Brightness, DCOMP_FILTER_BRIGHTNESS)
DCOMP_DEVICE3_CREATE_EFFECT(ColorMatrix, DCOMP_FILTER_COLOR_MATRIX)
DCOMP_DEVICE3_CREATE_EFFECT(Shadow, DCOMP_FILTER_SHADOW)
DCOMP_DEVICE3_CREATE_EFFECT(HueRotation, DCOMP_FILTER_HUE)
DCOMP_DEVICE3_CREATE_EFFECT(Saturation, DCOMP_FILTER_SATURATION)
DCOMP_DEVICE3_CREATE_EFFECT(Turbulence, DCOMP_FILTER_TURBULENCE)
DCOMP_DEVICE3_CREATE_EFFECT(LinearTransfer, DCOMP_FILTER_LINEAR)
DCOMP_DEVICE3_CREATE_EFFECT(TableTransfer, DCOMP_FILTER_TABLE)
DCOMP_DEVICE3_CREATE_EFFECT(Composite, DCOMP_FILTER_COMPOSITE)
DCOMP_DEVICE3_CREATE_EFFECT(Blend, DCOMP_FILTER_BLEND)
DCOMP_DEVICE3_CREATE_EFFECT(ArithmeticComposite, DCOMP_FILTER_ARITHMETIC)
DCOMP_DEVICE3_CREATE_EFFECT(AffineTransform2D, DCOMP_FILTER_AFFINE)

static HRESULT STDMETHODCALLTYPE dcomp_desktop_device_CreateTargetForHwnd(
        IDCompositionDesktopDevice *iface, HWND window, BOOL topmost, IDCompositionTarget **out)
{
    return dcomp_device_CreateTargetForHwnd(&impl_from_IDCompositionDesktopDevice(iface)->IDCompositionDevice_iface,
            window, topmost, out);
}

static HRESULT STDMETHODCALLTYPE dcomp_desktop_device_CreateSurfaceFromHandle(
        IDCompositionDesktopDevice *iface, HANDLE handle, IUnknown **out)
{
    return dcomp_device_CreateSurfaceFromHandle(&impl_from_IDCompositionDesktopDevice(iface)->IDCompositionDevice_iface,
            handle, out);
}

static HRESULT STDMETHODCALLTYPE dcomp_desktop_device_CreateSurfaceFromHwnd(
        IDCompositionDesktopDevice *iface, HWND window, IUnknown **out)
{
    return dcomp_device_CreateSurfaceFromHwnd(&impl_from_IDCompositionDesktopDevice(iface)->IDCompositionDevice_iface,
            window, out);
}

static const IDCompositionDevice3Vtbl dcomp_device3_vtbl =
{
    dcomp_device3_QueryInterface,
    dcomp_device3_AddRef,
    dcomp_device3_Release,
    dcomp_device3_Commit,
    dcomp_device3_WaitForCommitCompletion,
    dcomp_device3_GetFrameStatistics,
    dcomp_device3_CreateVisual,
    dcomp_device3_CreateSurfaceFactory,
    dcomp_device3_CreateSurface,
    dcomp_device3_CreateVirtualSurface,
    dcomp_device3_CreateTranslateTransform,
    dcomp_device3_CreateScaleTransform,
    dcomp_device3_CreateRotateTransform,
    dcomp_device3_CreateSkewTransform,
    dcomp_device3_CreateMatrixTransform,
    dcomp_device3_CreateTransformGroup,
    dcomp_device3_CreateTranslateTransform3D,
    dcomp_device3_CreateScaleTransform3D,
    dcomp_device3_CreateRotateTransform3D,
    dcomp_device3_CreateMatrixTransform3D,
    dcomp_device3_CreateTransform3DGroup,
    dcomp_device3_CreateEffectGroup,
    dcomp_device3_CreateRectangleClip,
    dcomp_device3_CreateAnimation,
    dcomp_device3_CreateGaussianBlurEffect,
    dcomp_device3_CreateBrightnessEffect,
    dcomp_device3_CreateColorMatrixEffect,
    dcomp_device3_CreateShadowEffect,
    dcomp_device3_CreateHueRotationEffect,
    dcomp_device3_CreateSaturationEffect,
    dcomp_device3_CreateTurbulenceEffect,
    dcomp_device3_CreateLinearTransferEffect,
    dcomp_device3_CreateTableTransferEffect,
    dcomp_device3_CreateCompositeEffect,
    dcomp_device3_CreateBlendEffect,
    dcomp_device3_CreateArithmeticCompositeEffect,
    dcomp_device3_CreateAffineTransform2DEffect,
};


/* ==================== private device interfaces ==================== */


/* TODO: the partner methods past GetLastConfirmedBatchId are left out and the stubs below do nothing */
static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateSharedResource(IDCompositionDesktopDevice *iface, REFIID iid, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_OpenSharedResourceHandle(IDCompositionDesktopDevice *iface, IUnknown *resource, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateAnimationTrigger(IDCompositionDesktopDevice *iface, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateGradientSurface(IDCompositionDesktopDevice *iface, UINT width, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, UINT extend, IDCompositionSurface **out, UINT *offset)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_EnableWhitePixelOptimization(IDCompositionDesktopDevice *iface, BOOL enable)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_OfferSurfaceResources(IDCompositionDesktopDevice *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_ReclaimSurfaceResources(IDCompositionDesktopDevice *iface, BOOL *discarded)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_DisableD2DStatePreservation(IDCompositionDesktopDevice *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_Flush(IDCompositionDesktopDevice *iface)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateSurfaceFromVisualSnapshot(IDCompositionDesktopDevice *iface, IUnknown *visual, UINT width, UINT height, BOOLEAN flag, void *matrix, IUnknown **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateInteraction(IDCompositionDesktopDevice *iface, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateTouchInteractionConfiguration(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateTouchpadInteractionConfiguration(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreatePenInteractionConfiguration(IDCompositionDesktopDevice *iface, UINT a, UINT b, UINT type, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateMouseInteractionConfiguration(IDCompositionDesktopDevice *iface, UINT type, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_OpenSharedResourceWithOption(IDCompositionDesktopDevice *iface, HANDLE handle, BOOL option, REFIID iid, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_CreateDesktopTree(IDCompositionDesktopDevice *iface, LUID adapter, void **out)
{
    FIXME("iface %p stub!\n", iface);
    return E_NOTIMPL;
}

/* TODO: only visuals and targets can be opened */
static HRESULT STDMETHODCALLTYPE dcomp_partner_OpenSharedResource(IDCompositionDesktopDevice *iface,
        HANDLE handle, REFIID iid, void **out)
{
    struct dcomp_device *device = impl_from_IDCompositionDesktopDevice(iface);

    TRACE("iface %p, handle %p, iid %s, out %p.\n", iface, handle, debugstr_guid(iid), out);

    if (!out)
        return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IDCompositionTarget_local))
        return dcomp_target_create_shared(device, handle, (IDCompositionTarget **)out);
    if (IsEqualGUID(iid, &IID_IDCompositionVisual_local) || IsEqualGUID(iid, &IID_IDCompositionVisual2_local))
        return dcomp_visual_create_shared(device, handle, (IDCompositionVisual **)out);
    return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_GetCurrentBatchID(IDCompositionDesktopDevice *iface, ULONG *id)
{
    struct dcomp_device *device = impl_from_IDCompositionDesktopDevice(iface);

    if (!id)
        return E_POINTER;
    EnterCriticalSection(&device->lock);
    *id = device->last_commit_id;
    LeaveCriticalSection(&device->lock);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_partner_GetLastConfirmedBatchId(IDCompositionDesktopDevice *iface, ULONG *id)
{
    struct dcomp_device *device = impl_from_IDCompositionDesktopDevice(iface);

    if (!id)
        return E_POINTER;
    EnterCriticalSection(&device->lock);
    *id = device->confirmed_commit_id;
    LeaveCriticalSection(&device->lock);
    return S_OK;
}


static inline struct dcomp_device *impl_from_IDCompositionDeviceInternal2(IDCompositionDeviceInternal2 *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_device, IDCompositionDeviceInternal2_iface);
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_QueryInterface(IDCompositionDeviceInternal2 *iface, REFIID iid, void **out)
{
    return dcomp_device_query_interface(impl_from_IDCompositionDeviceInternal2(iface), iid, out);
}

static ULONG STDMETHODCALLTYPE dcomp_internal_AddRef(IDCompositionDeviceInternal2 *iface)
{
    return dcomp_device_addref(impl_from_IDCompositionDeviceInternal2(iface));
}

static ULONG STDMETHODCALLTYPE dcomp_internal_Release(IDCompositionDeviceInternal2 *iface)
{
    return dcomp_device_release(impl_from_IDCompositionDeviceInternal2(iface));
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_HintSize(IDCompositionDeviceInternal2 *iface, UINT width, UINT height)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_HintTiles(IDCompositionDeviceInternal2 *iface, const RECT *tiles, UINT count)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_SetCommitCompletionEvent(IDCompositionDeviceInternal2 *iface, HANDLE event)
{
    struct dcomp_device *device = impl_from_IDCompositionDeviceInternal2(iface);
    HANDLE duplicate = NULL, previous;

    TRACE("iface %p, event %p.\n", iface, event);

    if (event && !DuplicateHandle(GetCurrentProcess(), event, GetCurrentProcess(), &duplicate,
            0, FALSE, DUPLICATE_SAME_ACCESS))
        return HRESULT_FROM_WIN32(GetLastError());

    EnterCriticalSection(&device->lock);
    previous = device->commit_event;
    device->commit_event = duplicate;
    LeaveCriticalSection(&device->lock);
    if (previous)
        CloseHandle(previous);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_TelemetrySetApplicationId(IDCompositionDeviceInternal2 *iface,
        USHORT length, const WCHAR *id)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_GetCurrentBatchId(IDCompositionDeviceInternal2 *iface, ULONG *id)
{
    return dcomp_partner_GetCurrentBatchID(
            &impl_from_IDCompositionDeviceInternal2(iface)->IDCompositionDesktopDevice_iface, id);
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_GetFrameIdFromBatchId(IDCompositionDeviceInternal2 *iface,
        ULONG id, ULONGLONG *frame)
{
    FIXME("iface %p, id %lu, frame %p stub!\n", iface, id, frame);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dcomp_internal_CreateCaptureController(IDCompositionDeviceInternal2 *iface, void **out)
{
    FIXME("iface %p, out %p stub!\n", iface, out);
    return E_NOTIMPL;
}

static const struct IDCompositionDeviceInternal2Vtbl dcomp_internal_vtbl =
{
    dcomp_internal_QueryInterface,
    dcomp_internal_AddRef,
    dcomp_internal_Release,
    dcomp_internal_HintSize,
    dcomp_internal_HintTiles,
    dcomp_internal_SetCommitCompletionEvent,
    dcomp_internal_TelemetrySetApplicationId,
    dcomp_internal_GetCurrentBatchId,
    dcomp_internal_GetFrameIdFromBatchId,
    dcomp_internal_CreateCaptureController,
};

static const struct dcomp_device_partner_vtbl dcomp_desktop_device_vtbl =
{
    {
    dcomp_desktop_device_QueryInterface,
    dcomp_desktop_device_AddRef,
    dcomp_desktop_device_Release,
    dcomp_desktop_device_Commit,
    dcomp_desktop_device_WaitForCommitCompletion,
    dcomp_desktop_device_GetFrameStatistics,
    dcomp_desktop_device_CreateVisual,
    dcomp_desktop_device_CreateSurfaceFactory,
    dcomp_desktop_device_CreateSurface,
    dcomp_desktop_device_CreateVirtualSurface,
    dcomp_desktop_device_CreateTranslateTransform,
    dcomp_desktop_device_CreateScaleTransform,
    dcomp_desktop_device_CreateRotateTransform,
    dcomp_desktop_device_CreateSkewTransform,
    dcomp_desktop_device_CreateMatrixTransform,
    dcomp_desktop_device_CreateTransformGroup,
    dcomp_desktop_device_CreateTranslateTransform3D,
    dcomp_desktop_device_CreateScaleTransform3D,
    dcomp_desktop_device_CreateRotateTransform3D,
    dcomp_desktop_device_CreateMatrixTransform3D,
    dcomp_desktop_device_CreateTransform3DGroup,
    dcomp_desktop_device_CreateEffectGroup,
    dcomp_desktop_device_CreateRectangleClip,
    dcomp_desktop_device_CreateAnimation,
    dcomp_desktop_device_CreateTargetForHwnd,
    dcomp_desktop_device_CreateSurfaceFromHandle,
    dcomp_desktop_device_CreateSurfaceFromHwnd,
    },
    dcomp_partner_CreateSharedResource,
    dcomp_partner_OpenSharedResourceHandle,
    dcomp_partner_OpenSharedResource,
    dcomp_partner_CreateAnimationTrigger,
    dcomp_partner_CreateGradientSurface,
    dcomp_partner_EnableWhitePixelOptimization,
    dcomp_partner_OfferSurfaceResources,
    dcomp_partner_ReclaimSurfaceResources,
    dcomp_partner_DisableD2DStatePreservation,
    dcomp_partner_Flush,
    dcomp_partner_CreateSurfaceFromVisualSnapshot,
    dcomp_partner_CreateInteraction,
    dcomp_partner_CreateTouchInteractionConfiguration,
    dcomp_partner_CreateTouchpadInteractionConfiguration,
    dcomp_partner_CreatePenInteractionConfiguration,
    dcomp_partner_CreateMouseInteractionConfiguration,
    dcomp_partner_OpenSharedResourceWithOption,
    dcomp_partner_CreateDesktopTree,
    dcomp_partner_GetCurrentBatchID,
    dcomp_partner_GetLastConfirmedBatchId,
};

#undef DEFINE_DCOMP_MODERN_DEVICE_METHODS

static HRESULT dcomp_create_device(IUnknown *rendering_device, REFIID iid, void **out)
{
    struct dcomp_device *device;
    UINT channel_id = 0;
    UINT section_size = DCOMP_SECTION_BYTES;
    PVOID section_base = NULL;
    LONG status;
    HRESULT hr;

    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!(device = calloc(1, sizeof(*device))))
        return E_OUTOFMEMORY;

    device->IDCompositionDevice_iface.lpVtbl = &dcomp_device_vtbl;
    device->IDCompositionDevice3_iface.lpVtbl = &dcomp_device3_vtbl;
    device->IDCompositionDesktopDevice_iface.lpVtbl = &dcomp_desktop_device_vtbl.desktop;
    device->IDCompositionDeviceInternal2_iface.lpVtbl = &dcomp_internal_vtbl;
    device->refcount = 1;
    InitializeCriticalSection(&device->lock);
    list_init(&device->targets);
    list_init(&device->surfaces);
    list_init(&device->anim_bindings);
    list_init(&device->dropped_tiles);
    if (rendering_device)
    {
        IUnknown_AddRef(rendering_device);
        device->rendering_device = rendering_device;
    }

    status = NtDCompositionCreateChannel(&channel_id, &section_size, &section_base);
    if (status >= 0)
    {
        device->channel_id = channel_id;
        device->section_size = section_size;
        device->section_base = (BYTE *)section_base;
    }

    hr = dcomp_device_query_interface(device, iid, out);
    dcomp_device_release(device);
    return hr;
}

HRESULT WINAPI DCompositionCreateDevice(IDXGIDevice *dxgi_device, REFIID iid, void **device)
{
    return dcomp_create_device((IUnknown *)dxgi_device, iid, device);
}

HRESULT WINAPI DCompositionCreateDevice2(IUnknown *rendering_device, REFIID iid, void **device)
{
    if (!IsEqualGUID(iid, &IID_IDCompositionDevice_local) &&
        !IsEqualGUID(iid, &IID_IDCompositionDevice2_local) &&
        !IsEqualGUID(iid, &IID_IDCompositionDesktopDevice_local))
    {
        if (device)
            *device = NULL;
        return E_NOINTERFACE;
    }
    return dcomp_create_device(rendering_device, iid, device);
}

HRESULT WINAPI DCompositionCreateDevice3(IUnknown *rendering_device, REFIID iid, void **device)
{
    return dcomp_create_device(rendering_device, iid, device);
}

#else /* __LIBERNT__ */

HRESULT WINAPI DCompositionCreateDevice(IDXGIDevice *dxgi_device, REFIID iid, void **device)
{
    FIXME("%p, %s, %p.\n", dxgi_device, debugstr_guid(iid), device);
    return E_NOTIMPL;
}

HRESULT WINAPI DCompositionCreateDevice2(IUnknown *rendering_device, REFIID iid, void **device)
{
    FIXME("%p, %s, %p.\n", rendering_device, debugstr_guid(iid), device);
    return E_NOTIMPL;
}

HRESULT WINAPI DCompositionCreateDevice3(IUnknown *rendering_device, REFIID iid, void **device)
{
    FIXME("%p, %s, %p.\n", rendering_device, debugstr_guid(iid), device);
    return E_NOTIMPL;
}

#endif /* __LIBERNT__ */

HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

HRESULT WINAPI DwmFlush(void)
{
    return S_OK;
}

HRESULT WINAPI DwmpEnableDDASupport(void)
{
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(instance);
    return TRUE;
}

#ifdef __LIBERNT__
#include "dcomptypes.h"
#include "winternl.h"
#include <libernt/ntdcomp.h>

static HRESULT dcomp_surface_handle_status( NTSTATUS status )
{
    switch ((ULONG)status)
    {
    case 0x00000000: return S_OK;
    case 0xc0000022: return E_ACCESSDENIED;
    case 0xc0000001: return E_FAIL;
    case 0xc0000002: return E_NOTIMPL;
    case 0xc0000008:
    case 0xc0000024: return E_HANDLE;
    case 0xc000000d:
    case 0xc00000bb: return E_INVALIDARG;
    case 0xc0000017: return E_OUTOFMEMORY;
    case 0x803e0006: return 0x88980800;
    default: return HRESULT_FROM_NT(status);
    }
}

HRESULT WINAPI DCompositionCreateSurfaceHandle(DWORD access, SECURITY_ATTRIBUTES *security, HANDLE *handle)
{
    OBJECT_ATTRIBUTES attr;
    HANDLE result = NULL;
    NTSTATUS status;
    HRESULT hr;

    TRACE("%#lx, %p, %p.\n", access, security, handle);

    if (!handle)
        return E_INVALIDARG;
    *handle = NULL;

    if (security)
        InitializeObjectAttributes(&attr, NULL, security->bInheritHandle ? OBJ_INHERIT : 0, NULL,
                                   security->lpSecurityDescriptor);
    status = NtCreateCompositionSurfaceHandle(security ? &attr : NULL, access, &result);
    hr = dcomp_surface_handle_status(status);
    if (FAILED(hr))
        return hr;
    *handle = result;
    return hr;
}

struct dcomp_handle_target
{
    IDCompositionTarget IDCompositionTarget_iface;
    LONG ref;
    HANDLE handle;
    IDCompositionVisual *root;
};

static inline struct dcomp_handle_target *impl_from_handle_target(IDCompositionTarget *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_handle_target, IDCompositionTarget_iface);
}

static HRESULT STDMETHODCALLTYPE dcomp_handle_target_QueryInterface(IDCompositionTarget *iface,
        REFIID iid, void **out)
{
    if (!out)
        return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDCompositionTarget_local))
    {
        iface->lpVtbl->AddRef(iface);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dcomp_handle_target_AddRef(IDCompositionTarget *iface)
{
    return InterlockedIncrement(&impl_from_handle_target(iface)->ref);
}

static ULONG STDMETHODCALLTYPE dcomp_handle_target_Release(IDCompositionTarget *iface)
{
    struct dcomp_handle_target *target = impl_from_handle_target(iface);
    ULONG ref = InterlockedDecrement(&target->ref);

    if (!ref)
    {
        if (target->root)
            target->root->lpVtbl->Release(target->root);
        CloseHandle(target->handle);
        free(target);
    }
    return ref;
}

static HRESULT STDMETHODCALLTYPE dcomp_handle_target_SetRoot(IDCompositionTarget *iface, IDCompositionVisual *root)
{
    struct dcomp_handle_target *target = impl_from_handle_target(iface);
    IDCompositionVisual *previous;

    /* TODO: show the visual in the process that hosts the shared handle */
    if (root)
        root->lpVtbl->AddRef(root);
    previous = InterlockedExchangePointer((void **)&target->root, root);
    if (previous)
        previous->lpVtbl->Release(previous);
    return S_OK;
}

static const IDCompositionTargetVtbl dcomp_handle_target_vtbl =
{
    dcomp_handle_target_QueryInterface,
    dcomp_handle_target_AddRef,
    dcomp_handle_target_Release,
    dcomp_handle_target_SetRoot,
};

HRESULT WINAPI DCompositionCreateTargetForHandle(HANDLE handle, IDCompositionTarget **target)
{
    struct dcomp_handle_target *object;
    HANDLE duplicate;

    TRACE("%p, %p.\n", handle, target);

    if (!handle || !target)
        return E_INVALIDARG;

    *target = NULL;
    if (!DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(), &duplicate, 0, FALSE,
                         DUPLICATE_SAME_ACCESS))
        return S_OK;

    if (!(object = calloc(1, sizeof(*object))))
    {
        CloseHandle(duplicate);
        return E_OUTOFMEMORY;
    }
    object->IDCompositionTarget_iface.lpVtbl = &dcomp_handle_target_vtbl;
    object->ref = 1;
    object->handle = duplicate;
    *target = &object->IDCompositionTarget_iface;
    return S_OK;
}

/* The mouse messages of a visual go to the window of its target anyway */
static HRESULT dcomp_attach_mouse(HWND window, BOOL *attached)
{
    DWORD process = 0;

    if (window)
    {
        if (!GetWindowThreadProcessId(window, &process) || window == GetDesktopWindow())
            return E_INVALIDARG;
        if (process != GetCurrentProcessId())
            return E_ACCESSDENIED;
        *attached = TRUE;
        return S_OK;
    }
    /* Windows 11 refuses to replace a window by none, but forgets the window as well */
    if (!*attached)
        return S_OK;
    *attached = FALSE;
    return E_INVALIDARG;
}

HRESULT WINAPI DCompositionAttachMouseWheelToHwnd(IDCompositionVisual *visual, HWND window, BOOL enable)
{
    TRACE("%p, %p, %d.\n", visual, window, enable);

    return visual ? dcomp_attach_mouse(window, &impl_from_IDCompositionVisual(visual)->wheel_attached) : E_INVALIDARG;
}

HRESULT WINAPI DCompositionAttachMouseDragToHwnd(IDCompositionVisual *visual, HWND window, BOOL enable)
{
    TRACE("%p, %p, %d.\n", visual, window, enable);

    return visual ? dcomp_attach_mouse(window, &impl_from_IDCompositionVisual(visual)->drag_attached) : E_INVALIDARG;
}

HRESULT WINAPI DCompositionCreateSharedVisualHandle(HANDLE *handle)
{
    TRACE("%p.\n", handle);

    return DCompositionCreateSurfaceHandle(COMPOSITIONOBJECT_ALL_ACCESS, NULL, handle);
}
#endif
