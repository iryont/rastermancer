/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "renderer.h"
#include "config.h"
#include "report.h"
#include <shaders/copy.h>
#include <shaders/copychanged.h>
#include <shaders/copydepth.h>
#include <shaders/corner.h>
#include <shaders/fill.h>
#include <shaders/present.h>
#include <shaders/readdepthsamples.h>

#include <algorithm>
#include <cstring>
#include <format>

// never destroyed, the driver is already gone when the system unloads this library at the end of the process
Renderer& g_renderer = *new Renderer;

uint StreamBuffer::write(std::span<const std::byte> data)
{
    const std::lock_guard lock(g_renderer);
    const uint size = static_cast<uint>(data.size());
    if(size > m_size || !m_buffer) {
        m_size = std::max(size, 4u << 20);
        m_used = m_size;
        const CD3D11_BUFFER_DESC desc(m_size, m_binding, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
        g_renderer.getDevice()->CreateBuffer(&desc, nullptr, m_buffer.ReleaseAndGetAddressOf());
    }

    // the driver hands out fresh memory when the buffer starts over
    const uint offset = m_used + size > m_size ? 0 : m_used;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if(SUCCEEDED(g_renderer.getContext()->Map(m_buffer.Get(), 0, offset ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::ranges::copy(data, static_cast<std::byte*>(mapped.pData) + offset);
        g_renderer.getContext()->Unmap(m_buffer.Get(), 0);
    }

    m_used = roundUp(offset + size, 16);
    return offset;
}

bool Renderer::open()
{
    const std::lock_guard lock(m_mutex);
    if(m_device)
        return true;

    uint flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifndef NDEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, &level, 1, D3D11_SDK_VERSION, &m_device, nullptr, &m_context);
    if(FAILED(result)) {
        report::print(std::format("no graphics card with Direct3D 11, answer {:#x}", static_cast<uint>(result)));
        return false;
    }

    // the report names the graphics card and its driver, which only DXGI knows
    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc = {};
    LARGE_INTEGER driver = {};
    m_device->QueryInterface(IID_PPV_ARGS(&device));
    device->GetAdapter(&adapter);
    adapter->GetDesc(&desc);
    adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
    report::print(std::format("{}, driver {}.{}.{}.{}", report::toUtf8(desc.Description), HIWORD(driver.HighPart), LOWORD(driver.HighPart), HIWORD(driver.LowPart), LOWORD(driver.LowPart)));

    // the device is never destroyed, so the library stays until the process ends:
    // some games unload it for every display mode, and one which is loaded again would create another device each time
    HMODULE library = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<const wchar_t*>(&g_config), &library);

    uint quality = 0;
    m_device->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, g_config.antialiasing, &quality);
    if(quality)
        m_samples = g_config.antialiasing;

    // in the order of QuadShader
    const std::span<const BYTE> codes[QUAD_COUNT] = {FILL_CODE, COPY_CODE, COPY_CODE, COPYCHANGED_CODE, COPYDEPTH_CODE, READDEPTHSAMPLES_CODE, PRESENT_CODE};
    m_device->CreateVertexShader(CORNER_CODE, sizeof(CORNER_CODE), nullptr, &m_quadVertexShader);
    for(uint i = 0; i < QUAD_COUNT; i++)
        m_device->CreatePixelShader(codes[i].data(), codes[i].size(), nullptr, &m_quadShaders[i]);

    return true;
}

Image Renderer::createImage(const D3D11_TEXTURE2D_DESC& desc, const D3D11_SUBRESOURCE_DATA* levels)
{
    Image image = {desc.Width, desc.Height};
    m_device->CreateTexture2D(&desc, levels, &image.texture);

    const bool depth = desc.BindFlags & D3D11_BIND_DEPTH_STENCIL;
    if(depth) {
        const CD3D11_DEPTH_STENCIL_VIEW_DESC depthDesc(desc.SampleDesc.Count > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D, DXGI_FORMAT_D32_FLOAT_S8X24_UINT);
        m_device->CreateDepthStencilView(image.texture.Get(), &depthDesc, &image.depthTarget);
    }

    if(desc.BindFlags & D3D11_BIND_SHADER_RESOURCE) {
        const CD3D11_SHADER_RESOURCE_VIEW_DESC viewDesc(desc.SampleDesc.Count > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D, depth ? DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS : desc.Format);
        m_device->CreateShaderResourceView(image.texture.Get(), &viewDesc, &image.view);
    }

    if(desc.BindFlags & D3D11_BIND_RENDER_TARGET)
        m_device->CreateRenderTargetView(image.texture.Get(), nullptr, &image.target);

    return image;
}

ID3D11ShaderResourceView* Renderer::getDepthView(Image& depth)
{
    if(!depth.view) {
        D3D11_TEXTURE2D_DESC desc;
        depth.texture->GetDesc(&desc);
        desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
        const Image readable = createImage(desc);
        m_context->CopyResource(readable.texture.Get(), depth.texture.Get());
        depth = readable;
    }

    return depth.view.Get();
}

void Renderer::clearState()
{
    m_context->ClearState();
    m_boundConstants = {};
}

void Renderer::setTarget(ID3D11RenderTargetView* color, ID3D11DepthStencilView* depth, uint width, uint height)
{
    const CD3D11_VIEWPORT viewport(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    m_context->OMSetRenderTargets(1, &color, depth);
    m_context->RSSetViewports(1, &viewport);
}

template<typename D, typename T>
T* Renderer::findState(LastState<D, T>& last, const D& desc, auto create)
{
    if(!last.state || std::memcmp(&last.desc, &desc, sizeof(desc)) != 0) {
        last.desc = desc;
        (m_device.Get()->*create)(&desc, last.state.ReleaseAndGetAddressOf());
        m_states.insert(last.state);
    }

    return last.state.Get();
}

void Renderer::setBlendState(const D3D11_BLEND_DESC& desc, const float* factor, uint sampleMask)
{
    m_context->OMSetBlendState(findState(m_blend, desc, &ID3D11Device::CreateBlendState), factor, sampleMask);
}

void Renderer::setDepthState(const D3D11_DEPTH_STENCIL_DESC& desc, uint stencilReference)
{
    m_context->OMSetDepthStencilState(findState(m_depth, desc, &ID3D11Device::CreateDepthStencilState), stencilReference);
}

void Renderer::setRasterizerState(const D3D11_RASTERIZER_DESC& desc)
{
    m_context->RSSetState(findState(m_rasterizer, desc, &ID3D11Device::CreateRasterizerState));
}

void Renderer::setSampler(uint slot, const D3D11_SAMPLER_DESC& desc)
{
    ID3D11SamplerState* const state = findState(m_samplers[slot], desc, &ID3D11Device::CreateSamplerState);
    if(slot < VERTEX_SAMPLER)
        m_context->PSSetSamplers(slot, 1, &state);
    else
        m_context->VSSetSamplers(slot - VERTEX_SAMPLER, 1, &state);
}

void Renderer::drawQuad(QuadShader shader, const Quad& quad, ID3D11ShaderResourceView* image)
{
    CD3D11_SAMPLER_DESC sampler(D3D11_DEFAULT);
    if(shader != QUAD_COPY_SMOOTH && shader != QUAD_PRESENT)
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;

    setSampler(0, sampler);
    setConstants(0, quad);

    // a shader reads either the first slot or the second one, which takes images with several samples per pixel
    ID3D11ShaderResourceView* const views[] = {image, image};
    m_context->PSSetShaderResources(0, 2, views);
    m_context->VSSetShader(m_quadVertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_quadShaders[shader].Get(), nullptr, 0);
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    m_context->Draw(4, 0);

    // the image may be the next target
    ID3D11ShaderResourceView* const nothing[2] = {};
    m_context->PSSetShaderResources(0, 2, nothing);
}

// creates an image unless the last one fits, because the driver needs several times as long to read from a new one
static void updateImage(Image& image, const D3D11_TEXTURE2D_DESC& desc)
{
    D3D11_TEXTURE2D_DESC last = {};
    if(image.texture)
        image.texture->GetDesc(&last);
    if(last.Format != desc.Format || last.Width != desc.Width || last.Height != desc.Height)
        image = g_renderer.createImage(desc);
}

ID3D11Texture2D* Renderer::getReadableTexture(DXGI_FORMAT format, uint width, uint height)
{
    updateImage(m_readable, CD3D11_TEXTURE2D_DESC(format, width, height, 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ));
    return m_readable.texture.Get();
}

ID3D11Texture2D* Renderer::readImage(QuadShader shader, ID3D11ShaderResourceView* image, const float4& area, DXGI_FORMAT format, uint width, uint height)
{
    updateImage(m_readTarget, CD3D11_TEXTURE2D_DESC(format, width, height, 1, 1, D3D11_BIND_RENDER_TARGET));
    clearState();
    setTarget(m_readTarget);
    drawQuad(shader, {.destination = WHOLE_IMAGE, .source = area}, image);

    ID3D11Texture2D* const texture = getReadableTexture(format, width, height);
    m_context->CopyResource(texture, m_readTarget.texture.Get());
    return texture;
}

// looks at everything, because this lets the compiler use vector instructions, which a comparison with an early end does not have
static bool isEqual(std::span<const uint32> a, std::span<const uint32> b)
{
    uint32 difference = 0;
    for(size_t i = 0; i < a.size(); i++)
        difference |= a[i] ^ b[i];

    return !difference;
}

void Renderer::setConstantBuffer(uint slot, std::span<const uint32> data)
{
    auto& [buffer, last] = m_constants[{slot, data.size()}];
    if(!buffer) {
        const CD3D11_BUFFER_DESC desc(static_cast<uint>(data.size_bytes()), D3D11_BIND_CONSTANT_BUFFER);
        m_device->CreateBuffer(&desc, nullptr, &buffer);
    }

    // new contents cost the driver much more than this comparison
    if(last.empty() || !isEqual(last, data)) {
        m_context->UpdateSubresource(buffer.Get(), 0, nullptr, data.data(), 0, 0);
        last.assign(data.begin(), data.end());
    }

    if(std::exchange(m_boundConstants[slot], buffer.Get()) == buffer.Get())
        return;

    m_context->VSSetConstantBuffers(slot, 1, buffer.GetAddressOf());
    m_context->GSSetConstantBuffers(slot, 1, buffer.GetAddressOf());
    m_context->PSSetConstantBuffers(slot, 1, buffer.GetAddressOf());
}
