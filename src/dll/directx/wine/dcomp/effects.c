/*
 * PROJECT:     LiberNT DirectComposition
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     DirectComposition filter effects
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "objbase.h"
#include "libernt/ntdcomp.h"
#include "dcomp_private.h"

static const GUID IID_IDCompositionEffect_filter =
        {0xec81b08f, 0xbfcb, 0x4e8d, {0xb1, 0x93, 0xa9, 0x15, 0x58, 0x79, 0x99, 0xe8}};
static const GUID IID_IDCompositionFilterEffect_local =
        {0x30c421d5, 0x8cb2, 0x4e9f, {0xb1, 0x33, 0x37, 0xbe, 0x27, 0x0d, 0x4a, 0xc2}};

struct dcomp_filter_effect
{
    const void *const *vtbl;
    LONG refcount;
    UINT kind;
    struct dcomp_device *device;
    UINT res_id;
    CRITICAL_SECTION lock;
    UINT table_counts[4];
    IUnknown *inputs[DCOMP_FILTER_MAX_INPUTS];
    UINT input_ids[DCOMP_FILTER_MAX_INPUTS];
    BOOL input_set[DCOMP_FILTER_MAX_INPUTS]; /* the first one is the visual from the start */
};

static ULONG STDMETHODCALLTYPE filter_Release(void *iface);
static HRESULT STDMETHODCALLTYPE filter_QueryInterface(void *iface, REFIID iid, void **out);

BOOL dcomp_filter_effect_resource(struct dcomp_device *device, IUnknown *object, UINT *res_id)
{
    struct dcomp_filter_effect *effect = (struct dcomp_filter_effect *)object;

    *res_id = 0;
    if (effect->vtbl[0] != (const void *)filter_QueryInterface)
        return FALSE;
    if (effect->device == device)
        *res_id = effect->res_id;
    return TRUE;
}

static ULONG STDMETHODCALLTYPE filter_AddRef(void *iface)
{
    struct dcomp_filter_effect *effect = iface;
    ULONG refcount = InterlockedIncrement(&effect->refcount);

    assert(refcount > 1);
    return refcount;
}

static ULONG STDMETHODCALLTYPE filter_Release(void *iface)
{
    struct dcomp_filter_effect *effect = iface;
    ULONG refcount = InterlockedDecrement(&effect->refcount);

    assert((LONG)refcount >= 0);
    if (!refcount)
    {
        UINT i;

        dcomp_channel_release_resource(effect->device, effect->res_id);
        for (i = 0; i < DCOMP_FILTER_MAX_INPUTS; ++i)
            if (effect->inputs[i])
                IUnknown_Release(effect->inputs[i]);
        dcomp_device_release(effect->device);
        DeleteCriticalSection(&effect->lock);
        free(effect);
    }
    return refcount;
}

static UINT filter_input_limit(const struct dcomp_filter_effect *effect)
{
    switch (effect->kind)
    {
        case DCOMP_FILTER_TURBULENCE: return 0;
        case DCOMP_FILTER_ARITHMETIC: return 2;
        case DCOMP_FILTER_COMPOSITE:
        case DCOMP_FILTER_BLEND: return DCOMP_FILTER_MAX_INPUTS;
        default: return 1;
    }
}

static HRESULT STDMETHODCALLTYPE filter_SetInput(void *iface, UINT index, IUnknown *input, UINT flags)
{
    struct dcomp_filter_effect *effect = iface;
    IUnknown *previous;
    UINT res_id = 0, count;
    HRESULT hr;

    if (index >= filter_input_limit(effect))
        return E_INVALIDARG;
    if (input && !dcomp_filter_effect_resource(effect->device, input, &res_id))
        dcomp_surface_resource(effect->device, input, &res_id);
    if (input && !res_id)
        return E_INVALIDARG;

    /* An effect that is its own input does not keep itself alive */
    if (input == iface)
        input = NULL;
    if (input)
        IUnknown_AddRef(input);
    EnterCriticalSection(&effect->lock);
    previous = effect->inputs[index];
    effect->inputs[index] = input;
    effect->input_ids[index] = res_id;
    effect->input_set[index] = TRUE;
    for (count = 0; count < DCOMP_FILTER_MAX_INPUTS && effect->input_set[count];)
        ++count;
    hr = dcomp_channel_set_list(effect->device, effect->res_id, count, effect->input_ids);
    LeaveCriticalSection(&effect->lock);
    if (previous)
        IUnknown_Release(previous);
    return hr;
}

static HRESULT filter_animate(void *iface, UINT index, IDCompositionAnimation *animation)
{
    struct dcomp_filter_effect *effect = iface;

    return dcomp_channel_bind_animation(effect->device, effect->res_id,
            DCOMP_ANIM_PROP_PARAMETER + DCOMP_PARAM_FILTER_VALUES + index, animation);
}

static HRESULT filter_set_floats(void *iface, UINT index, UINT count, const float *values)
{
    struct dcomp_filter_effect *effect = iface;

    if (!values)
        return E_INVALIDARG;
    return dcomp_channel_set_finite(effect->device, effect->res_id, DCOMP_PARAM_FILTER_VALUES + index, count, values);
}

static HRESULT filter_set_raw(void *iface, UINT index, UINT count, const void *values)
{
    struct dcomp_filter_effect *effect = iface;

    if (!values)
        return E_INVALIDARG;
    return dcomp_channel_set_parameters(effect->device, effect->res_id, DCOMP_PARAM_FILTER_VALUES + index, count,
            values);
}

#define FILTER_FLOAT(index) \
    static HRESULT STDMETHODCALLTYPE filter_animate_##index(void *iface, IDCompositionAnimation *animation) \
    { \
        return filter_animate(iface, index, animation); \
    } \
    static HRESULT STDMETHODCALLTYPE filter_float_##index(void *iface, float value) \
    { \
        return filter_set_floats(iface, index, 1, &value); \
    }
#define FILTER_UINT(index) \
    static HRESULT STDMETHODCALLTYPE filter_uint_##index(void *iface, UINT value) \
    { \
        return filter_set_raw(iface, index, 1, &value); \
    }
#define FILTER_VECTOR(index, count) \
    static HRESULT STDMETHODCALLTYPE filter_vector_##index##_##count(void *iface, const float *values) \
    { \
        return filter_set_floats(iface, index, count, values); \
    }
#define FILTER_RAW_VECTOR(index, count) \
    static HRESULT STDMETHODCALLTYPE filter_raw_vector_##index##_##count(void *iface, const float *values) \
    { \
        return filter_set_raw(iface, index, count, values); \
    }

FILTER_FLOAT(0)
FILTER_FLOAT(1)
FILTER_FLOAT(2)
FILTER_FLOAT(3)
FILTER_FLOAT(4)
FILTER_FLOAT(6)
FILTER_FLOAT(7)
FILTER_FLOAT(8)
FILTER_FLOAT(9)
FILTER_FLOAT(10)
FILTER_UINT(0)
FILTER_UINT(1)
FILTER_UINT(2)
FILTER_UINT(3)
FILTER_UINT(4)
FILTER_UINT(5)
FILTER_UINT(6)
FILTER_UINT(7)
FILTER_UINT(8)
FILTER_UINT(9)
FILTER_UINT(11)
FILTER_UINT(12)
FILTER_UINT(20)
FILTER_UINT(21)
FILTER_VECTOR(0, 2)
FILTER_VECTOR(0, 4)
FILTER_VECTOR(0, 6)
FILTER_VECTOR(0, 20)
FILTER_VECTOR(1, 4)
FILTER_VECTOR(2, 2)
FILTER_RAW_VECTOR(0, 2)
FILTER_RAW_VECTOR(2, 2)
FILTER_RAW_VECTOR(4, 2)

static HRESULT STDMETHODCALLTYPE filter_color_element_animate(void *iface, int row, int column,
        IDCompositionAnimation *animation)
{
    if (row < 0 || row > 4 || column < 0 || column > 3)
        return E_INVALIDARG;
    return filter_animate(iface, row * 4 + column, animation);
}

static HRESULT STDMETHODCALLTYPE filter_color_element(void *iface, int row, int column, float value)
{
    if (row < 0 || row > 4 || column < 0 || column > 3)
        return E_INVALIDARG;
    return filter_set_floats(iface, row * 4 + column, 1, &value);
}

static HRESULT STDMETHODCALLTYPE filter_affine_element_animate(void *iface, int row, int column,
        IDCompositionAnimation *animation)
{
    if (row < 0 || row > 2 || column < 0 || column > 1)
        return E_INVALIDARG;
    return filter_animate(iface, row * 2 + column, animation);
}

static HRESULT STDMETHODCALLTYPE filter_affine_element(void *iface, int row, int column, float value)
{
    if (row < 0 || row > 2 || column < 0 || column > 1)
        return E_INVALIDARG;
    return filter_set_floats(iface, row * 2 + column, 1, &value);
}

static HRESULT filter_set_table(void *iface, UINT channel, const float *values, UINT count)
{
    struct dcomp_filter_effect *effect = iface;
    HRESULT hr;

    if (!values || !count || count > DCOMP_FILTER_MAX_TABLE)
        return E_INVALIDARG;
    EnterCriticalSection(&effect->lock);
    hr = filter_set_floats(iface, DCOMP_FILTER_TABLE_VALUES + channel * DCOMP_FILTER_MAX_TABLE, count, values);
    if (SUCCEEDED(hr))
        hr = filter_set_raw(iface, DCOMP_FILTER_TABLE_COUNTS + channel, 1, &count);
    if (SUCCEEDED(hr))
        effect->table_counts[channel] = count;
    LeaveCriticalSection(&effect->lock);
    return hr;
}

static HRESULT filter_table_value(void *iface, UINT channel, UINT index, IDCompositionAnimation *animation,
        const float *value)
{
    struct dcomp_filter_effect *effect = iface;
    UINT place = DCOMP_FILTER_TABLE_VALUES + channel * DCOMP_FILTER_MAX_TABLE + index;
    HRESULT hr = E_INVALIDARG;

    EnterCriticalSection(&effect->lock);
    if (index < effect->table_counts[channel])
        hr = value ? filter_set_floats(iface, place, 1, value) : filter_animate(iface, place, animation);
    LeaveCriticalSection(&effect->lock);
    return hr;
}

#define FILTER_TABLE(channel) \
    static HRESULT STDMETHODCALLTYPE filter_table_##channel(void *iface, const float *values, UINT count) \
    { \
        return filter_set_table(iface, channel, values, count); \
    } \
    static HRESULT STDMETHODCALLTYPE filter_table_animate_##channel(void *iface, UINT index, \
            IDCompositionAnimation *animation) \
    { \
        return filter_table_value(iface, channel, index, animation, NULL); \
    } \
    static HRESULT STDMETHODCALLTYPE filter_table_value_##channel(void *iface, UINT index, float value) \
    { \
        return filter_table_value(iface, channel, index, NULL, &value); \
    }

FILTER_TABLE(0)
FILTER_TABLE(1)
FILTER_TABLE(2)
FILTER_TABLE(3)

#define FILTER_BASE filter_QueryInterface, filter_AddRef, filter_Release, filter_SetInput
#define ANIMATED(index) filter_animate_##index, filter_float_##index

static const void *const blur_vtbl[] = {FILTER_BASE, ANIMATED(0), filter_uint_1};
static const void *const brightness_vtbl[] =
{
    FILTER_BASE, filter_vector_0_2, filter_vector_2_2, ANIMATED(0), ANIMATED(1), ANIMATED(2), ANIMATED(3),
};
static const void *const color_matrix_vtbl[] =
{
    FILTER_BASE, filter_vector_0_20, filter_color_element_animate, filter_color_element, filter_uint_20, filter_uint_21,
};
static const void *const shadow_vtbl[] =
{
    FILTER_BASE, ANIMATED(0), filter_vector_1_4, ANIMATED(1), ANIMATED(2), ANIMATED(3), ANIMATED(4),
};
static const void *const single_float_vtbl[] = {FILTER_BASE, ANIMATED(0)};
static const void *const turbulence_vtbl[] =
{
    FILTER_BASE, filter_raw_vector_0_2, filter_raw_vector_2_2, filter_raw_vector_4_2, filter_uint_6, filter_uint_7,
    filter_uint_8, filter_uint_9,
};
static const void *const linear_vtbl[] =
{
    FILTER_BASE, ANIMATED(0), ANIMATED(1), filter_uint_2, ANIMATED(3), ANIMATED(4), filter_uint_5,
    ANIMATED(6), ANIMATED(7), filter_uint_8, ANIMATED(9), ANIMATED(10), filter_uint_11, filter_uint_12,
};
static const void *const table_vtbl[] =
{
    FILTER_BASE, filter_table_0, filter_table_1, filter_table_2, filter_table_3,
    filter_uint_0, filter_uint_1, filter_uint_2, filter_uint_3, filter_uint_4,
    filter_table_animate_0, filter_table_value_0, filter_table_animate_1, filter_table_value_1,
    filter_table_animate_2, filter_table_value_2, filter_table_animate_3, filter_table_value_3,
};
static const void *const mode_vtbl[] = {FILTER_BASE, filter_uint_0};
static const void *const arithmetic_vtbl[] =
{
    FILTER_BASE, filter_vector_0_4, filter_uint_4, ANIMATED(0), ANIMATED(1), ANIMATED(2), ANIMATED(3),
};
static const void *const affine_vtbl[] =
{
    FILTER_BASE, filter_uint_6, filter_uint_7, filter_vector_0_6, filter_affine_element_animate, filter_affine_element,
    ANIMATED(8),
};

#define ONE 0x3f800000u
#define THREE 0x40400000u
#define HALF 0x3f000000u
#define HUNDREDTH 0x3c23d70au

static const struct
{
    GUID iid;
    const void *const *vtbl;
    UINT value_count;
    UINT defaults[22];
}
filter_kinds[] =
{
    [DCOMP_FILTER_BLUR] = {{0x45d4d0b7, 0x1bd4, 0x454e, {0x88, 0x94, 0x2b, 0xfa, 0x68, 0x44, 0x30, 0x33}},
            blur_vtbl, 2, {THREE, 0}},
    [DCOMP_FILTER_BRIGHTNESS] = {{0x6027496e, 0xcb3a, 0x49ab, {0x93, 0x4f, 0xd7, 0x98, 0xda, 0x4f, 0x7d, 0xa6}},
            brightness_vtbl, 4, {ONE, ONE, 0, 0}},
    [DCOMP_FILTER_COLOR_MATRIX] = {{0xc1170a22, 0x3ce2, 0x4966, {0x90, 0xd4, 0x55, 0x40, 0x8b, 0xfc, 0x84, 0xc4}},
            color_matrix_vtbl, 22, {ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, 1, 0}},
    [DCOMP_FILTER_SHADOW] = {{0x4ad18ac0, 0xcfd2, 0x4c2f, {0xbb, 0x62, 0x96, 0xe5, 0x4f, 0xdb, 0x68, 0x79}},
            shadow_vtbl, 5, {THREE, 0, 0, 0, ONE}},
    [DCOMP_FILTER_HUE] = {{0x6db9f920, 0x0770, 0x4781, {0xb0, 0xc6, 0x38, 0x19, 0x12, 0xf9, 0xd1, 0x67}},
            single_float_vtbl, 1},
    [DCOMP_FILTER_SATURATION] = {{0xa08debda, 0x3258, 0x4fa4, {0x9f, 0x16, 0x91, 0x74, 0xd3, 0xfe, 0x93, 0xb1}},
            single_float_vtbl, 1, {HALF}},
    [DCOMP_FILTER_TURBULENCE] = {{0xa6a55bda, 0xc09c, 0x49f3, {0x91, 0x93, 0xa4, 0x19, 0x22, 0xc8, 0x97, 0x15}},
            turbulence_vtbl, 10, {0, 0, HUNDREDTH, HUNDREDTH, 0, 0, 1, 0, 0, 0}},
    [DCOMP_FILTER_LINEAR] = {{0x4305ee5b, 0xc4a0, 0x4c88, {0x93, 0x85, 0x67, 0x12, 0x4e, 0x01, 0x76, 0x83}},
            linear_vtbl, 13, {0, ONE, 0, 0, ONE, 0, 0, ONE, 0, 0, ONE, 0, 0}},
    [DCOMP_FILTER_TABLE] = {{0x9b7e82e2, 0x69c5, 0x4eb4, {0xa5, 0xf5, 0xa7, 0x03, 0x3f, 0x51, 0x32, 0xcd}},
            table_vtbl, DCOMP_FILTER_TABLE_VALUES},
    [DCOMP_FILTER_COMPOSITE] = {{0x576616c0, 0xa231, 0x494d, {0xa3, 0x8d, 0x00, 0xfd, 0x5e, 0xc4, 0xdb, 0x46}},
            mode_vtbl, 1},
    [DCOMP_FILTER_BLEND] = {{0x33ecdc0a, 0x578a, 0x4a11, {0x9c, 0x14, 0x0c, 0xb9, 0x05, 0x17, 0xf9, 0xc5}},
            mode_vtbl, 1},
    [DCOMP_FILTER_ARITHMETIC] = {{0x3b67dfa8, 0xe3dd, 0x4e61, {0xb6, 0x40, 0x46, 0xc2, 0xf3, 0xd7, 0x39, 0xdc}},
            arithmetic_vtbl, 5, {ONE, 0, 0, 0, 0}},
    [DCOMP_FILTER_AFFINE] = {{0x0b74b9e8, 0xcdd6, 0x492f, {0xbb, 0xbc, 0x5e, 0xd3, 0x21, 0x57, 0x02, 0x6d}},
            affine_vtbl, 9, {ONE, 0, 0, ONE, 0, 0, 1, 0, 0}},
};

static HRESULT STDMETHODCALLTYPE filter_QueryInterface(void *iface, REFIID iid, void **out)
{
    struct dcomp_filter_effect *effect = iface;

    if (!out)
        return E_POINTER;
    *out = NULL;
    if (!IsEqualGUID(iid, &IID_IUnknown) && !IsEqualGUID(iid, &IID_IDCompositionEffect_filter) &&
        !IsEqualGUID(iid, &IID_IDCompositionFilterEffect_local) &&
        !IsEqualGUID(iid, &filter_kinds[effect->kind].iid))
        return E_NOINTERFACE;
    filter_AddRef(effect);
    *out = effect;
    return S_OK;
}

HRESULT dcomp_create_filter_effect(struct dcomp_device *device, UINT kind, void **out)
{
    struct dcomp_filter_effect *effect;
    UINT values[DCOMP_PARAM_FILTER_VALUES + 22];
    HRESULT hr;

    assert(kind >= DCOMP_FILTER_BLUR);
    assert(kind <= DCOMP_FILTER_AFFINE);
    if (!out)
        return E_INVALIDARG;
    *out = NULL;
    if (!(effect = calloc(1, sizeof(*effect))))
        return E_OUTOFMEMORY;
    effect->vtbl = filter_kinds[kind].vtbl;
    effect->refcount = 1;
    effect->kind = kind;
    effect->device = device;
    effect->input_set[0] = TRUE;
    InitializeCriticalSection(&effect->lock);
    dcomp_device_addref(device);

    values[DCOMP_PARAM_FILTER_KIND] = kind;
    memcpy(&values[DCOMP_PARAM_FILTER_VALUES], filter_kinds[kind].defaults, sizeof(filter_kinds[kind].defaults));
    hr = dcomp_channel_create_resource(device, DCOMP_RESOURCE_FILTER_EFFECT, &effect->res_id);
    if (SUCCEEDED(hr))
        hr = dcomp_channel_set_parameters(device, effect->res_id, 0,
                DCOMP_PARAM_FILTER_VALUES + filter_kinds[kind].value_count, values);
    if (FAILED(hr))
    {
        filter_Release(effect);
        return hr;
    }
    *out = effect;
    return S_OK;
}
