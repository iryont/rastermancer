/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef RENDERER_H
#define RENDERER_H

#include "quad.h"

#include <array>
#include <d3d11.h>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// functions of quad.hlsl which decide about the pixels of a quad
enum QuadShader : uint8
{
    QUAD_FILL,
    QUAD_COPY,
    QUAD_COPY_SMOOTH,
    QUAD_COPY_CHANGED,
    QUAD_COPY_DEPTH,
    QUAD_READ_DEPTH_SAMPLES,
    QUAD_PRESENT,
    QUAD_COUNT,
};

// mark the pixels which QUAD_COPY_CHANGED and QUAD_COPY_DEPTH leave out, a format without alpha cannot have this color
constexpr uint32 UNCHANGED_COLOR = 0x00010203;
constexpr float UNCHANGED_DEPTH = -1.0f;

// area of a quad
constexpr float4 WHOLE_IMAGE = {0.0f, 0.0f, 1.0f, 1.0f};

// a texture with the views which its bind flags allow
struct Image
{
    uint width = 0, height = 0;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depthTarget;
};

// memory for data which the graphics card reads only once, it is filled piece by piece
class StreamBuffer
{
public:
    StreamBuffer(D3D11_BIND_FLAG binding) : m_binding(binding) { }

    // returns the offset of the data in the buffer
    uint write(std::span<const std::byte> data);
    ID3D11Buffer* getBuffer() const { return m_buffer.Get(); }

private:
    D3D11_BIND_FLAG m_binding;
    ComPtr<ID3D11Buffer> m_buffer;
    uint m_size = 0;
    uint m_used = 0;
};

// the Direct3D 11 device which every library draws with
class Renderer
{
public:
    static constexpr uint VERTEX_SAMPLER = 16;
    // width and height which an image can have when it is drawn larger than the game knows
    static constexpr uint LARGEST_SIZE = 8192;

    // creates the device unless it exists already
    bool open();

    // the thread which holds the lock has the graphics card and its state for itself
    void lock() { m_mutex.lock(); }
    void unlock() { m_mutex.unlock(); }

    // every depth buffer has the format DXGI_FORMAT_R32G8X24_TYPELESS
    Image createImage(const D3D11_TEXTURE2D_DESC& desc, const D3D11_SUBRESOURCE_DATA* levels = nullptr);
    // returns the view of a depth buffer, which becomes another texture when it is read for the first time,
    // because the graphics card draws faster as long as no shader can read it
    ID3D11ShaderResourceView* getDepthView(Image& depth);

    // returns the state of the graphics card to its defaults
    void clearState();
    void setTarget(ID3D11RenderTargetView* color, ID3D11DepthStencilView* depth, uint width, uint height);
    void setTarget(const Image& color, const Image& depth = {}) { setTarget(color.target.Get(), depth.depthTarget.Get(), color.width, color.height); }
    void setBlendState(const D3D11_BLEND_DESC& desc, const float* factor = nullptr, uint sampleMask = 0xffffffff);
    void setDepthState(const D3D11_DEPTH_STENCIL_DESC& desc, uint stencilReference = 0);
    void setRasterizerState(const D3D11_RASTERIZER_DESC& desc);
    // the slots from VERTEX_SAMPLER on belong to the vertex shader
    void setSampler(uint slot, const D3D11_SAMPLER_DESC& desc);
    template<typename T>
    void setConstants(uint slot, const T& constants);

    void drawQuad(QuadShader shader, const Quad& quad, ID3D11ShaderResourceView* image = nullptr);
    // returns a texture which the processor can read, it belongs to the renderer and only lasts until the next call
    ID3D11Texture2D* getReadableTexture(DXGI_FORMAT format, uint width, uint height);
    // draws an area of an image into such a texture
    ID3D11Texture2D* readImage(QuadShader shader, ID3D11ShaderResourceView* image, const float4& area, DXGI_FORMAT format, uint width, uint height);

    ID3D11Device* getDevice() const { return m_device.Get(); }
    ID3D11DeviceContext* getContext() const { return m_context.Get(); }
    // samples per pixel which the settings ask for and the device can do
    uint getSamples() const { return m_samples; }

private:
    // a buffer for constants and what it contains
    struct ConstantBuffer
    {
        ComPtr<ID3D11Buffer> buffer;
        std::vector<uint32> data;
    };

    // a state object which was used last and its description
    template<typename D, typename T>
    struct LastState
    {
        D desc;
        ComPtr<T> state;
    };

    // returns the object for a description, a state is kept as long as the device,
    // because Direct3D only returns the same object for an equal description while it is alive
    template<typename D, typename T>
    T* findState(LastState<D, T>& last, const D& desc, auto create);
    void setConstantBuffer(uint slot, std::span<const uint32> data);

    std::recursive_mutex m_mutex;
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<ID3D11VertexShader> m_quadVertexShader;
    ComPtr<ID3D11PixelShader> m_quadShaders[QUAD_COUNT];
    std::map<std::pair<uint, size_t>, ConstantBuffer> m_constants; // by their slot and their size
    std::array<ID3D11Buffer*, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT> m_boundConstants = {};
    std::set<ComPtr<ID3D11DeviceChild>> m_states;
    LastState<D3D11_BLEND_DESC, ID3D11BlendState> m_blend;
    LastState<D3D11_DEPTH_STENCIL_DESC, ID3D11DepthStencilState> m_depth;
    LastState<D3D11_RASTERIZER_DESC, ID3D11RasterizerState> m_rasterizer;
    LastState<D3D11_SAMPLER_DESC, ID3D11SamplerState> m_samplers[2 * VERTEX_SAMPLER]; // those of the pixel shader, then those of the vertex shader
    Image m_readTarget;
    Image m_readable;
    uint m_samples = 1;
};

template<typename T>
void Renderer::setConstants(uint slot, const T& constants) {
    static_assert(sizeof(T) % 16 == 0, "Direct3D counts the size of constants in steps of 16 bytes");
    setConstantBuffer(slot, {reinterpret_cast<const uint32*>(&constants), sizeof(T) / sizeof(uint32)});
}

extern Renderer& g_renderer;

#endif
