/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests the shaders that convert the frames of a game to the format of the monitor
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "d3d12_apitest.h"
#include <math.h>
#include "../../../../dll/directx/wine/d3d12/native12_scanout_shader.h"

static const FLOAT Patches[4][4] =
{
    { 0.0f, 0.25f, 1.0f, 1.0f },
    { 0.75f, 0.5f, 0.002f, 1.0f },
    { 1.0f, 0.0f, 0.1f, 0.0f },
    { 3.0f, -1.0f, 0.5f, 0.5f },
};

static UINT Encoded(FLOAT value, BOOL linear)
{
    double shown = min(max(value, 0.0f), 1.0f);

    if (linear)
        shown = shown <= 0.0031308 ? shown * 12.92 : 1.055 * pow(shown, 1.0 / 2.4) - 0.055;
    return (UINT)floor(shown * 255.0 + 0.5);
}

static ID3D12RootSignature *CreateSignature(ID3D12Device *device)
{
    const D3D12_DESCRIPTOR_RANGE range = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 };
    D3D12_ROOT_PARAMETER parameters[2] = {};
    D3D12_ROOT_SIGNATURE_DESC desc = { ARRAYSIZE(parameters), parameters };
    ID3D12RootSignature *signature = NULL;
    ID3DBlob *blob = NULL;
    HRESULT hr;

    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[0].DescriptorTable.NumDescriptorRanges = 1;
    parameters[0].DescriptorTable.pDescriptorRanges = &range;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[1].Constants.Num32BitValues = 1;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1_0, &blob, NULL);
    ok(hr == S_OK, "D3D12SerializeRootSignature: %#lx\n", hr);
    if (FAILED(hr))
        return NULL;
    hr = device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), __uuidof(ID3D12RootSignature),
                                     reinterpret_cast<void **>(&signature));
    ok(hr == S_OK, "CreateRootSignature: %#lx\n", hr);
    blob->Release();
    return signature;
}

static ID3D12PipelineState *CreatePipeline(ID3D12Device *device, ID3D12RootSignature *signature)
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
    ID3D12PipelineState *pipeline = NULL;
    HRESULT hr;

    desc.pRootSignature = signature;
    desc.VS = { Native12ScanoutVertexShader, sizeof(Native12ScanoutVertexShader) };
    desc.PS = { Native12ScanoutPixelShader, sizeof(Native12ScanoutPixelShader) };
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.SampleMask = ~0u;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    hr = device->CreateGraphicsPipelineState(&desc, __uuidof(ID3D12PipelineState), reinterpret_cast<void **>(&pipeline));
    ok(hr == S_OK, "CreateGraphicsPipelineState: %#lx\n", hr);
    return pipeline;
}

static void TestFormat(struct d3d12_test_context *context, ID3D12RootSignature *signature, ID3D12PipelineState *pipeline,
                       DXGI_FORMAT format, const char *name)
{
    const D3D12_DESCRIPTOR_HEAP_DESC heap_desc = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE };
    const UINT linear = format == DXGI_FORMAT_R16G16B16A16_FLOAT, half = D3D12_TEST_SIZE / 2;
    const D3D12_CPU_DESCRIPTOR_HANDLE views[2] = { d3d12_test_rtv(context, 0), d3d12_test_rtv(context, 1) };
    ID3D12Resource *source = d3d12_test_create_target(context->device, format);
    ID3D12Resource *target = d3d12_test_create_target(context->device, DXGI_FORMAT_B8G8R8A8_UNORM);
    ID3D12DescriptorHeap *heap = NULL;
    HRESULT hr;

    hr = context->device->CreateDescriptorHeap(&heap_desc, __uuidof(ID3D12DescriptorHeap), reinterpret_cast<void **>(&heap));
    ok(hr == S_OK, "%s: CreateDescriptorHeap: %#lx\n", name, hr);
    if (source && target && heap)
    {
        context->device->CreateRenderTargetView(source, NULL, views[0]);
        context->device->CreateRenderTargetView(target, NULL, views[1]);
        context->device->CreateShaderResourceView(source, NULL, heap->GetCPUDescriptorHandleForHeapStart());
        hr = context->allocator->Reset();
        ok(hr == S_OK, "%s: allocator Reset: %#lx\n", name, hr);
        hr = context->list->Reset(context->allocator, NULL);
        ok(hr == S_OK, "%s: list Reset: %#lx\n", name, hr);
        for (UINT i = 0; i < ARRAYSIZE(Patches); ++i)
        {
            const LONG left = (i & 1) * half, top = (i >> 1) * half;
            const D3D12_RECT rect = { left, top, left + (LONG)half, top + (LONG)half };

            context->list->ClearRenderTargetView(views[0], Patches[i], 1, &rect);
        }
        d3d12_test_transition(context->list, source, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context->list->SetDescriptorHeaps(1, &heap);
        context->list->SetGraphicsRootSignature(signature);
        context->list->SetPipelineState(pipeline);
        context->list->SetGraphicsRootDescriptorTable(0, heap->GetGPUDescriptorHandleForHeapStart());
        context->list->SetGraphicsRoot32BitConstants(1, 1, &linear, 0);
        d3d12_test_bind_target(context, context->list, 1, &views[1]);
        context->list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->list->DrawInstanced(3, 1, 0, 0);
        if (d3d12_test_execute(context, context->list, D3D12_TEST_WAIT))
        {
            for (UINT i = 0; i < 4 * ARRAYSIZE(Patches); ++i)
            {
                const UINT patch = i / 4, corner = i % 4;
                const UINT x = (patch & 1) * half + (corner & 1) * (half - 1), y = (patch >> 1) * half + (corner >> 1) * (half - 1);
                DWORD pixel = 0;

                if (!d3d12_test_read_texel(context, target, D3D12_RESOURCE_STATE_RENDER_TARGET, x, y, &pixel))
                    break;
                for (UINT channel = 0; channel < 3; ++channel)
                {
                    const UINT shown = pixel >> (16 - 8 * channel) & 0xff, expected = Encoded(Patches[patch][channel], linear);

                    ok(abs((int)shown - (int)expected) <= 1, "%s: channel %u at %u, %u is %u instead of %u\n", name, channel, x, y,
                       shown, expected);
                }
                ok(pixel >> 24 == 0xff, "%s: alpha at %u, %u is %lu\n", name, x, y, pixel >> 24);
            }
        }
    }
    if (heap)
        heap->Release();
    if (target)
        target->Release();
    if (source)
        source->Release();
}

START_TEST(scanout_shader)
{
    struct d3d12_test_context context;
    ID3D12RootSignature *signature;
    ID3D12PipelineState *pipeline = NULL;
    HRESULT hr;

    if (!d3d12_test_init(&context))
        return;
    hr = context.list->Close();
    ok(hr == S_OK, "Close: %#lx\n", hr);
    signature = CreateSignature(context.device);
    if (signature)
        pipeline = CreatePipeline(context.device, signature);
    if (pipeline)
    {
        TestFormat(&context, signature, pipeline, DXGI_FORMAT_R8G8B8A8_UNORM, "RGBA");
        TestFormat(&context, signature, pipeline, DXGI_FORMAT_R10G10B10A2_UNORM, "10 bits");
        TestFormat(&context, signature, pipeline, DXGI_FORMAT_R16G16B16A16_FLOAT, "FP16");
        pipeline->Release();
    }
    if (signature)
        signature->Release();
    d3d12_test_destroy(&context);
}
