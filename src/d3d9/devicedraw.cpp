/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "device.h"
#include "pipelinestate.h"
#include <core/config.h>
#include <core/shadercompiler.h>
#include <shaders/fixedfunctiontext.h>
#include <shaders/fixedpixel.h>
#include <shaders/fixedvertex.h>
#include <shaders/wideline.h>

#include <DirectXMath.h>
#include <algorithm>

// the part of the device which hands its state to the graphics card and draws,
// many numbers of Direct3D 9 for topologies, comparisons, blending, addressing and culling are still those of Direct3D 11

using namespace DirectX;

// values which the shader of the fixed pipeline reads, in the order of its input
static const std::vector<VertexInput> FIXED_INPUTS = {
    {D3DDECLUSAGE_POSITION, 0},
    {D3DDECLUSAGE_BLENDWEIGHT, 0},
    {D3DDECLUSAGE_NORMAL, 0},
    {D3DDECLUSAGE_PSIZE, 0},
    {D3DDECLUSAGE_COLOR, 0},
    {D3DDECLUSAGE_COLOR, 1},
    {D3DDECLUSAGE_TEXCOORD, 0},
    {D3DDECLUSAGE_TEXCOORD, 1},
    {D3DDECLUSAGE_TEXCOORD, 2},
    {D3DDECLUSAGE_TEXCOORD, 3},
    {D3DDECLUSAGE_TEXCOORD, 4},
    {D3DDECLUSAGE_TEXCOORD, 5},
    {D3DDECLUSAGE_TEXCOORD, 6},
    {D3DDECLUSAGE_TEXCOORD, 7},
};

// all devices share the graphics card, this is the one whose state it has
static const Device* s_currentDevice = nullptr;

// never destroyed, another thread can still use them at the end of the process
static StateShaders& s_stateShaders = *new StateShaders(FIXEDFUNCTION_TEXT);

void devicechild::invalidateDevices()
{
    // a game can load its textures with another thread than the one which draws
    const std::lock_guard lock(g_renderer);
    s_currentDevice = nullptr;
}

static XMMATRIX load(const D3DMATRIX& matrix)
{
    return XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(&matrix));
}

static void store(float4x4& result, FXMMATRIX matrix)
{
    XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(&result), matrix);
}

static float4 toFloat4(const D3DCOLORVALUE& color)
{
    return {color.r, color.g, color.b, color.a};
}

static uint getVertexCount(D3DPRIMITIVETYPE type, uint count)
{
    if(!count)
        return 0;

    switch(type) {
        case D3DPT_LINELIST:
            return count * 2;
        case D3DPT_LINESTRIP:
            return count + 1;
        case D3DPT_TRIANGLELIST:
            return count * 3;
        case D3DPT_TRIANGLESTRIP:
        case D3DPT_TRIANGLEFAN:
            return count + 2;
        default:
            return count;
    }
}

void Device::findVertices(Draw& call, const void* indices, bool wide) const
{
    const auto isStreamed = [](const Stream& stream) { return stream.buffer && !(stream.frequency & D3DSTREAMSOURCE_INSTANCEDATA) && stream.buffer->isStreamed(); };
    const bool transformed = m_state.declaration && m_state.declaration->isTransformed();
    if(!call.count || (!transformed && std::ranges::none_of(m_state.streams, isStreamed)))
        return;

    const auto find = [&](const auto* data) {
        const auto [first, last] = std::ranges::minmax(std::span(data, call.count));
        call.firstVertex = call.base + first;
        call.lastVertex = call.base + last;
    };

    if(wide)
        find(static_cast<const uint32*>(indices));
    else
        find(static_cast<const uint16*>(indices));
}

void Device::streamVertices(Draw& call, const void* vertices, uint count)
{
    const std::span data(static_cast<const std::byte*>(vertices), count * call.vertexStride);
    call.vertexOffset = m_streamedVertices.write(data);
    call.vertices = m_streamedVertices.getBuffer();
    call.memory = static_cast<const uint8*>(vertices);
    call.lastVertex = count - 1;
    m_state.streams[0] = {.frequency = m_state.streams[0].frequency};
}

void Device::streamIndices(Draw& call, const void* indices, bool wide)
{
    std::vector<uint32> list;
    if(call.type == D3DPT_TRIANGLEFAN) {
        const auto getIndex = [&](uint i) { return !indices ? i : wide ? static_cast<const uint32*>(indices)[i] : static_cast<const uint16*>(indices)[i]; };
        list.reserve(call.count * 3);
        for(uint i = 1; i + 1 < call.count; i++)
            list.insert(list.end(), {getIndex(i), getIndex(i + 1), getIndex(0)});

        if(!indices)
            call.base = call.start;

        call.type = D3DPT_TRIANGLELIST;
        call.start = 0;
        call.count = static_cast<uint>(list.size());
        indices = list.data();
        wide = true;
    }

    call.indexOffset = m_streamedIndices.write({static_cast<const std::byte*>(indices), call.count * (wide ? 4 : 2)});
    call.indices = m_streamedIndices.getBuffer();
    call.indexFormat = wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
}

HRESULT Device::drawIndexed(D3DPRIMITIVETYPE type, uint baseVertex, std::span<const uint16> indices)
{
    Draw call = {.type = type, .count = static_cast<uint>(indices.size()), .base = static_cast<int>(baseVertex)};
    findVertices(call, indices.data(), false);
    streamIndices(call, indices.data());
    return draw(call);
}

HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count)
{
    Draw call = {.type = type, .count = getVertexCount(type, count), .start = start, .firstVertex = start};
    call.lastVertex = start + call.count - 1;
    if(type == D3DPT_TRIANGLEFAN)
        streamIndices(call);

    return draw(call);
}

HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT base, UINT, UINT, UINT start, UINT count)
{
    if(!m_state.indices)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    Draw call = {.type = type, .count = getVertexCount(type, count), .start = start, .base = base};
    const bool wide = m_state.indices->getDesc().Format == D3DFMT_INDEX32;
    const uint size = wide ? 4 : 2;
    findVertices(call, m_state.indices->getData() + start * size, wide);

    if(type == D3DPT_TRIANGLEFAN)
        streamIndices(call, m_state.indices->getData() + start * size, wide);
    else {
        call.indices = m_state.indices->getBuffer(start * size, (start + call.count) * size);
        call.indexFormat = wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
    }

    return draw(call);
}

HRESULT Device::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride)
{
    Draw call = {.type = type, .count = getVertexCount(type, count), .vertexStride = stride};
    streamVertices(call, vertices, call.count);
    if(type == D3DPT_TRIANGLEFAN)
        streamIndices(call);

    return draw(call);
}

HRESULT Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT count, const void* indices, D3DFORMAT format, const void* vertices, UINT stride)
{
    // the vertices before firstVertex need not exist in memory
    Draw call = {.type = type, .count = getVertexCount(type, count), .base = -static_cast<int>(firstVertex), .vertexStride = stride};
    streamVertices(call, static_cast<const std::byte*>(vertices) + firstVertex * stride, vertexCount);
    streamIndices(call, indices, format == D3DFMT_INDEX32);
    m_state.indices = nullptr;
    m_state.baseVertex = 0;
    return draw(call);
}

HRESULT Device::draw(const Draw& call)
{
    if(!m_state.declaration)
        return D3DERR_INVALIDCALL;
    if(!call.count)
        return D3D_OK;

    const std::lock_guard lock(g_renderer);
    auto* context = g_renderer.getContext();

    // what the game has written goes to the graphics card first, some of it is drawn there, which takes the state of this device away
    for(const auto& target : m_targets) {
        if(target)
            target->getPixels().setDrawn(target->getPart());
    }

    ID3D11DepthStencilView* const depth = useDepth();
    const ViewList views = updateTextures();

    if(std::exchange(s_currentDevice, this) != this)
        m_changes = CHANGED_ALL;

    const DrawMode mode = getMode(call);
    if(std::exchange(m_mode, mode) != mode)
        m_changes |= CHANGED_RASTERIZER | CHANGED_LAYOUT | CHANGED_VERTEX | CHANGED_PIXEL;
    if(m_changes & CHANGED_LAYOUT)
        bindVertexShader();

    const uint instances = bindStreams(call);
    if(m_changes & CHANGED_TARGETS)
        bindTargets(depth);
    if(m_changes & CHANGED_BLENDING)
        bindBlending();
    if(m_changes & CHANGED_DEPTH)
        bindDepth();
    if(m_changes & CHANGED_RASTERIZER)
        bindRasterizer();
    if(m_changes & CHANGED_SAMPLERS)
        bindSamplers();

    bindViews(views);
    if(m_changes & CHANGED_VERTEX)
        bindVertexConstants();
    if(m_changes & CHANGED_PIXEL)
        bindPixelShader();

    m_changes = 0;

    if(mode.points) {
        // every point is an instance of a square
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context->DrawInstanced(4, call.count, 0, call.start);
        return D3D_OK;
    }

    context->IASetPrimitiveTopology(static_cast<D3D11_PRIMITIVE_TOPOLOGY>(call.type));
    if(call.indices) {
        context->IASetIndexBuffer(call.indices, call.indexFormat, call.indexOffset);
        context->DrawIndexedInstanced(call.count, instances, call.start, call.base, 0);
    } else
        context->DrawInstanced(call.count, instances, call.start, 0);

    return D3D_OK;
}

Device::DrawMode Device::getMode(const Draw& call) const
{
    const bool refined = m_targets[0]->getPixels().getDesc().isRefined();

    // a scene in space has no pictures whose corners have to stay, only the projection for a shader of the game is unknown
    const bool isFlat = refined && (m_state.declaration->isTransformed() ? hasEqualDistances(call) : m_state.vertexShader || !m_state.hasPerspective());

    return {
        .points = call.type == D3DPT_POINTLIST,
        .wideLines = refined && (call.type == D3DPT_LINELIST || call.type == D3DPT_LINESTRIP),
        .keepsCorners = isFlat && call.type >= D3DPT_TRIANGLELIST,
    };
}

bool Device::hasEqualDistances(const Draw& call) const
{
    const D3DVERTEXELEMENT9& position = *m_state.declaration->findElement(D3DDECLUSAGE_POSITIONT, 0);
    const Stream& stream = m_state.streams[position.Stream];
    if(position.Type != D3DDECLTYPE_FLOAT4 || (!call.memory && !stream.buffer))
        return true;

    const uint stride = call.memory ? call.vertexStride : stream.stride;
    const uint8* const vertices = (call.memory ? call.memory : stream.buffer->getData() + stream.offset) + position.Offset;
    uint end = call.lastVertex + 1;

    // an index can point behind the end of a buffer
    if(!call.memory && stride)
        end = std::min(end, (stream.buffer->getDesc().Size - stream.offset) / stride);

    const auto getDistance = [&](uint i) { return reinterpret_cast<const float4*>(vertices + i * stride)->w; };
    for(uint i = call.firstVertex + 1; i < end; i++) {
        if(getDistance(i) != getDistance(call.firstVertex))
            return false;
    }

    return true;
}

uint Device::bindStreams(const Draw& call)
{
    ID3D11Buffer* buffers[VertexDeclaration::STREAM_COUNT] = {};
    UINT strides[std::size(buffers)] = {};
    UINT offsets[std::size(buffers)] = {};
    uint count = 1;
    uint instances = 1;

    for(uint i = 0; i < m_state.streams.size(); i++) {
        const Stream& stream = m_state.streams[i];
        if(stream.buffer) {
            // a vertex can be larger than the distance to the next one, which can even be zero
            const bool known = call.lastVertex != UINT_MAX && !(stream.frequency & D3DSTREAMSOURCE_INSTANCEDATA);
            buffers[i] = known ? stream.buffer->getBuffer(stream.offset + call.firstVertex * stream.stride, stream.offset + call.lastVertex * stream.stride + VertexDeclaration::LARGEST_STRIDE) : stream.buffer->getBuffer();
            strides[i] = stream.stride;
            offsets[i] = stream.offset;
            count = i + 1;
        }

        if(stream.frequency & D3DSTREAMSOURCE_INDEXEDDATA)
            instances = stream.frequency & 0x3fffffff;
    }

    if(call.vertices) {
        buffers[0] = call.vertices;
        strides[0] = call.vertexStride;
        offsets[0] = call.vertexOffset;
    }

    g_renderer.getContext()->IASetVertexBuffers(0, count, buffers, strides, offsets);
    return instances;
}

void Device::bindVertexShader()
{
    if(!m_defaults) {
        static constexpr float VALUES[] = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        const CD3D11_BUFFER_DESC desc(sizeof(VALUES), D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_IMMUTABLE);
        const D3D11_SUBRESOURCE_DATA data = {VALUES};
        g_renderer.getDevice()->CreateBuffer(&desc, &data, &m_defaults);

        g_renderer.getDevice()->CreateGeometryShader(WIDELINE_CODE, sizeof(WIDELINE_CODE), nullptr, &m_lineShader);
        g_renderer.getDevice()->CreateVertexShader(FIXEDVERTEX_CODE, sizeof(FIXEDVERTEX_CODE), nullptr, &m_vertexShader);
        g_renderer.getDevice()->CreatePixelShader(FIXEDPIXEL_CODE, sizeof(FIXEDPIXEL_CODE), nullptr, &m_pixelShader);
    }

    std::array<uint, VertexDeclaration::STREAM_COUNT> steps = {};
    for(uint i = 0; i < steps.size(); i++) {
        const uint frequency = m_state.streams[i].frequency;
        steps[i] = m_mode.points ? 1 : frequency & D3DSTREAMSOURCE_INSTANCEDATA ? frequency & 0x3fffffff : 0;
    }

    auto* context = g_renderer.getContext();

    // pretransformed vertices skip the vertex shader of the game
    const auto& shader = m_state.vertexShader;
    const bool fixed = !shader || m_state.declaration->isTransformed();
    context->IASetInputLayout(fixed ? m_state.declaration->getLayout(FIXED_INPUTS, FIXEDVERTEX_CODE, steps) : m_state.declaration->getLayout(shader->getInfo().inputs, shader->getCode(), steps));
    context->VSSetShader(fixed ? m_vertexShader.Get() : shader->getNative(), nullptr, 0);
    context->GSSetShader(m_mode.wideLines ? m_lineShader.Get() : nullptr, nullptr, 0);

    // the stream after those of the game has the values for inputs which the vertices do not have
    const UINT zero = 0;
    context->IASetVertexBuffers(VertexDeclaration::STREAM_COUNT, 1, m_defaults.GetAddressOf(), &zero, &zero);
}

RECT Device::getVisibleArea() const
{
    const D3DVIEWPORT9& viewport = m_state.viewport;
    RECT area = CD3D11_RECT(viewport.X, viewport.Y, viewport.X + viewport.Width, viewport.Y + viewport.Height);
    if(m_state.render[D3DRS_SCISSORTESTENABLE])
        IntersectRect(&area, &area, &m_state.scissor);

    return area;
}

void Device::bindTargets(ID3D11DepthStencilView* depth)
{
    ID3D11RenderTargetView* targets[TARGET_COUNT] = {};
    for(uint i = 0; i < TARGET_COUNT; i++) {
        if(m_targets[i])
            targets[i] = m_targets[i]->getPixels().getTarget(m_targets[i]->getPart(), m_state.render[D3DRS_SRGBWRITEENABLE]);
    }

    // the depth buffer may be larger than the targets, only the debug layer objects to it
    auto* context = g_renderer.getContext();
    context->OMSetRenderTargets(TARGET_COUNT, targets, depth);

    const D3DBOX box = m_targets[0]->getBox();
    const D3DVIEWPORT9& viewport = m_state.viewport;
    const LONG scale = static_cast<LONG>(m_targets[0]->getPixels().getDesc().scale);

    CD3D11_VIEWPORT native(0.0f, 0.0f, static_cast<float>(box.Right * scale), static_cast<float>(box.Bottom * scale));
    if(!m_state.declaration->isTransformed())
        native = CD3D11_VIEWPORT(static_cast<float>(viewport.X * scale), static_cast<float>(viewport.Y * scale), static_cast<float>(viewport.Width * scale), static_cast<float>(viewport.Height * scale), viewport.MinZ, viewport.MaxZ);

    context->RSSetViewports(1, &native);

    // the viewport also limits pretransformed vertices
    const RECT area = getVisibleArea();
    const RECT scissor = {area.left * scale, area.top * scale, area.right * scale, area.bottom * scale};
    context->RSSetScissorRects(1, &scissor);
}

ID3D11DepthStencilView* Device::useDepth()
{
    const PixelsDesc& target = m_targets[0]->getPixels().getDesc();
    if(!m_depth)
        return nullptr;

    ID3D11DepthStencilView* const depth = m_depth->getPixels().getDepth(target.samples, target.scale);
    m_depth->getPixels().setDrawn(0);
    return depth;
}

// returns the factor for the alpha channel, which cannot use colors
static D3D11_BLEND getAlphaFactor(DWORD factor)
{
    switch(factor) {
        case D3DBLEND_SRCCOLOR:
            return D3D11_BLEND_SRC_ALPHA;
        case D3DBLEND_INVSRCCOLOR:
            return D3D11_BLEND_INV_SRC_ALPHA;
        case D3DBLEND_DESTCOLOR:
            return D3D11_BLEND_DEST_ALPHA;
        case D3DBLEND_INVDESTCOLOR:
            return D3D11_BLEND_INV_DEST_ALPHA;
        default:
            return static_cast<D3D11_BLEND>(factor);
    }
}

void Device::bindBlending()
{
    const auto& render = m_state.render;
    DWORD source = render[D3DRS_SRCBLEND];
    DWORD destination = render[D3DRS_DESTBLEND];
    if(source == D3DBLEND_BOTHSRCALPHA || source == D3DBLEND_BOTHINVSRCALPHA) {
        const bool inverted = source == D3DBLEND_BOTHINVSRCALPHA;
        source = inverted ? D3DBLEND_INVSRCALPHA : D3DBLEND_SRCALPHA;
        destination = inverted ? D3DBLEND_SRCALPHA : D3DBLEND_INVSRCALPHA;
    }

    const bool separate = render[D3DRS_SEPARATEALPHABLENDENABLE];
    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    blend.IndependentBlendEnable = TRUE;

    static constexpr D3DRENDERSTATETYPE MASKS[] = {D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3};
    for(uint i = 0; i < std::size(MASKS); i++) {
        auto& target = blend.RenderTarget[i];
        target.BlendEnable = render[D3DRS_ALPHABLENDENABLE] != 0;
        target.SrcBlend = static_cast<D3D11_BLEND>(source);
        target.DestBlend = static_cast<D3D11_BLEND>(destination);
        target.BlendOp = static_cast<D3D11_BLEND_OP>(render[D3DRS_BLENDOP]);
        target.SrcBlendAlpha = getAlphaFactor(separate ? render[D3DRS_SRCBLENDALPHA] : source);
        target.DestBlendAlpha = getAlphaFactor(separate ? render[D3DRS_DESTBLENDALPHA] : destination);
        target.BlendOpAlpha = static_cast<D3D11_BLEND_OP>(render[separate ? D3DRS_BLENDOPALPHA : D3DRS_BLENDOP]);
        target.RenderTargetWriteMask = static_cast<UINT8>(render[MASKS[i]] & 0xf);
    }

    const float4 factor = toFloat4(render[D3DRS_BLENDFACTOR]);

    // the mask only counts for an image for which the game has asked for several samples, some games leave it at zero for all others
    const bool masked = m_targets[0]->getPixels().getDesc().multisampling > D3DMULTISAMPLE_NONMASKABLE;
    g_renderer.setBlendState(blend, &factor.x, masked ? render[D3DRS_MULTISAMPLEMASK] : 0xffffffff);
}

void Device::bindDepth()
{
    const auto& render = m_state.render;
    CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
    depth.DepthEnable = render[D3DRS_ZENABLE] != D3DZB_FALSE;
    depth.DepthWriteMask = render[D3DRS_ZWRITEENABLE] ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(render[D3DRS_ZFUNC]);

    depth.StencilEnable = render[D3DRS_STENCILENABLE] != 0;
    depth.StencilReadMask = static_cast<UINT8>(render[D3DRS_STENCILMASK]);
    depth.StencilWriteMask = static_cast<UINT8>(render[D3DRS_STENCILWRITEMASK]);

    depth.FrontFace = {
        .StencilFailOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_STENCILFAIL]),
        .StencilDepthFailOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_STENCILZFAIL]),
        .StencilPassOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_STENCILPASS]),
        .StencilFunc = static_cast<D3D11_COMPARISON_FUNC>(render[D3DRS_STENCILFUNC]),
    };

    depth.BackFace = depth.FrontFace;
    if(render[D3DRS_TWOSIDEDSTENCILMODE]) {
        depth.BackFace = {
            .StencilFailOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_CCW_STENCILFAIL]),
            .StencilDepthFailOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_CCW_STENCILZFAIL]),
            .StencilPassOp = static_cast<D3D11_STENCIL_OP>(render[D3DRS_CCW_STENCILPASS]),
            .StencilFunc = static_cast<D3D11_COMPARISON_FUNC>(render[D3DRS_CCW_STENCILFUNC]),
        };
    }

    g_renderer.setDepthState(depth, render[D3DRS_STENCILREF]);
}

void Device::bindRasterizer()
{
    const auto& render = m_state.render;

    // the rectangle of a point or a line has no back
    const bool isRectangle = m_mode.points || m_mode.wideLines;
    CD3D11_RASTERIZER_DESC rasterizer(D3D11_DEFAULT);
    rasterizer.FillMode = render[D3DRS_FILLMODE] == D3DFILL_SOLID || isRectangle ? D3D11_FILL_SOLID : D3D11_FILL_WIREFRAME;
    rasterizer.CullMode = isRectangle ? D3D11_CULL_NONE : static_cast<D3D11_CULL_MODE>(render[D3DRS_CULLMODE]);
    rasterizer.SlopeScaledDepthBias = m_state.getFloat(D3DRS_SLOPESCALEDEPTHBIAS);
    // the vertex shader cuts at the ends of the depth range itself
    rasterizer.DepthClipEnable = FALSE;
    rasterizer.ScissorEnable = TRUE;
    rasterizer.MultisampleEnable = render[D3DRS_MULTISAMPLEANTIALIAS] != 0;
    g_renderer.setRasterizerState(rasterizer);
}

void Device::bindSamplers()
{
    for(uint i = 0; i < DeviceState::SAMPLER_COUNT; i++) {
        if(!m_state.textures[i].texture)
            continue;

        const auto& sampler = m_state.samplers[i];
        CD3D11_SAMPLER_DESC desc(D3D11_DEFAULT);
        const auto isLinear = [&](D3DSAMPLERSTATETYPE type) { return sampler[type] >= D3DTEXF_LINEAR; };
        const bool anisotropic = sampler[D3DSAMP_MINFILTER] == D3DTEXF_ANISOTROPIC || (g_config.anisotropy > 1 && isLinear(D3DSAMP_MINFILTER) && sampler[D3DSAMP_MIPFILTER]);

        desc.Filter = anisotropic ? D3D11_FILTER_ANISOTROPIC : D3D11_ENCODE_BASIC_FILTER(isLinear(D3DSAMP_MINFILTER), isLinear(D3DSAMP_MAGFILTER), isLinear(D3DSAMP_MIPFILTER), D3D11_FILTER_REDUCTION_TYPE_STANDARD);
        desc.MaxAnisotropy = std::clamp<UINT>(std::max<UINT>(sampler[D3DSAMP_MAXANISOTROPY], g_config.anisotropy), 1, 16);
        desc.AddressU = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(sampler[D3DSAMP_ADDRESSU]);
        desc.AddressV = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(sampler[D3DSAMP_ADDRESSV]);
        desc.AddressW = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(sampler[D3DSAMP_ADDRESSW]);
        desc.MipLODBias = std::bit_cast<float>(sampler[D3DSAMP_MIPMAPLODBIAS]);
        const DWORD limit = sampler[D3DSAMP_MIPFILTER] == D3DTEXF_NONE ? 0 : sampler[D3DSAMP_MAXMIPLEVEL];
        desc.MinLOD = static_cast<float>(std::max(limit, m_state.textures[i].texture->GetLOD()));

        // a single level only counts as reduced when a part of the next one belongs to the range
        if(sampler[D3DSAMP_MIPFILTER] == D3DTEXF_NONE)
            desc.MaxLOD = desc.MinLOD + (anisotropic ? 0.0f : 0.25f);

        const float4 border = toFloat4(sampler[D3DSAMP_BORDERCOLOR]);
        std::memcpy(desc.BorderColor, &border, sizeof(border));
        g_renderer.setSampler(i, desc);
    }
}

Device::ViewList Device::updateTextures()
{
    ViewList views = {};

    // the textures of DirectDraw bring their own colors
    const auto palette = m_palettes.find(m_state.palette);
    for(uint i = 0; i < DeviceState::SAMPLER_COUNT; i++) {
        IDirect3DBaseTexture9* const texture = m_state.textures[i].texture;
        if(!texture)
            continue;

        Pixels& pixels = texture::getPixels(texture);

        // games leave a texture bound which they draw to in the next pass, nothing can read it then
        const auto isDrawnTo = [&](const Use<Surface>& surface) { return surface && &surface->getPixels() == &pixels; };
        if(isDrawnTo(m_depth) || std::ranges::any_of(m_targets, isDrawnTo))
            continue;

        if(pixels.getFormat().isPaletted() && palette != m_palettes.end())
            pixels.setPalette(palette->second);

        const D3DRESOURCETYPE type = pixels.getDesc().type;
        const uint slot = i % Renderer::VERTEX_SAMPLER + (type == D3DRTYPE_CUBETEXTURE ? 16 : type == D3DRTYPE_VOLUMETEXTURE ? 32 : 0);
        views[i < Renderer::VERTEX_SAMPLER ? slot : slot + VERTEX_VIEW] = pixels.getView(m_state.samplers[i][D3DSAMP_SRGBTEXTURE]);
    }

    return views;
}

void Device::bindViews(const ViewList& views)
{
    // most draw calls change a single texture, a new target takes away the views of its image
    static constexpr uint GROUP_SIZE = 16;
    auto* context = g_renderer.getContext();
    for(uint i = 0; i < views.size(); i += GROUP_SIZE) {
        if(!(m_changes & CHANGED_TARGETS) && std::equal(&views[i], &views[i] + GROUP_SIZE, &m_views[i]))
            continue;

        if(i < VERTEX_VIEW)
            context->PSSetShaderResources(i, GROUP_SIZE, &views[i]);
        else
            context->VSSetShaderResources(i - VERTEX_VIEW, GROUP_SIZE, &views[i]);

        std::copy_n(&views[i], GROUP_SIZE, &m_views[i]);
    }
}

// hands the constants of a shader over, those which it defines itself replace the ones of the game
static void bindShaderConstants(ShaderConstants constants, const ShaderInfo& shader, uint slot)
{
    ShaderNumbers numbers = {};
    for(const auto& [index, value] : shader.floats)
        constants.floats[index] = value;
    for(const auto& [index, value] : shader.integers)
        constants.integers[index] = value;
    for(const auto& [index, value] : shader.booleans)
        constants.booleans[index] = value;

    // the registers of the first pixel shaders only hold values from -1 to 1
    if(slot == SLOT_PIXEL && shader.version < 0x200) {
        for(float4& value : std::span(constants.floats).first(8))
            value = {std::clamp(value.x, -1.0f, 1.0f), std::clamp(value.y, -1.0f, 1.0f), std::clamp(value.z, -1.0f, 1.0f), std::clamp(value.w, -1.0f, 1.0f)};
    }

    std::ranges::copy(constants.integers, numbers.integers);
    std::ranges::transform(constants.booleans, numbers.booleans, [](BOOL value) { return int4(value); });
    g_renderer.setConstants(slot, constants.floats);
    g_renderer.setConstants(slot + 1, numbers);
}

void Device::bindVertexConstants()
{
    const VertexDeclaration& declaration = *m_state.declaration.get();
    const auto& render = m_state.render;
    const D3DBOX box = m_targets[0]->getBox();
    const bool transformed = declaration.isTransformed();
    const bool fixed = !m_state.vertexShader || transformed;
    const float width = static_cast<float>(transformed ? box.Right : m_state.viewport.Width);
    const float height = static_cast<float>(transformed ? box.Bottom : m_state.viewport.Height);
    const XMMATRIX view = load(m_state.getTransform(D3DTS_VIEW));

    VertexCommon common = {};
    std::ranges::copy(declaration.getScales(fixed ? FIXED_INPUTS : m_state.vertexShader->getInfo().inputs), common.inputScales);
    common.pixel = {2.0f / width, -2.0f / height};

    // each step of the bias of the earlier versions moves the depth by two of the smallest steps of the depth buffer
    const bool coarse = m_depth && m_depth->getPixels().getFormat().blockBytes == 2;
    common.depthBias = m_state.getFloat(D3DRS_DEPTHBIAS) - static_cast<float>(render[ZBIAS]) / (coarse ? 1 << 15 : 1 << 23);
    common.drawsPoints = m_mode.points;
    // the fixed pipeline adds the size of the vertex
    common.pointSize = fixed && declaration.getComponentCount(D3DDECLUSAGE_PSIZE, 0) ? 0.0f : m_state.getFloat(D3DRS_POINTSIZE);
    common.pointSizeMin = m_state.getFloat(D3DRS_POINTSIZE_MIN);
    common.pointSizeMax = m_state.getFloat(D3DRS_POINTSIZE_MAX);
    common.keepsCorners = m_mode.keepsCorners;
    // with software processing Windows also cuts transformed vertices while the depth test is on, a graphics card draws all of them
    common.clipsDepth = !transformed || (m_creation.BehaviorFlags & D3DCREATE_SOFTWARE_VERTEXPROCESSING && render[D3DRS_CLIPPING] && render[D3DRS_ZENABLE]);

    for(uint i = 0; i < m_state.clipPlanes.size(); i++) {
        if(transformed || !(render[D3DRS_CLIPPLANEENABLE] >> i & 1))
            continue;

        // the planes belong to the space of the world and move to that of the camera, unless a shader hands out positions
        const XMVECTOR plane = XMLoadFloat4(reinterpret_cast<const XMFLOAT4*>(&m_state.clipPlanes[i]));
        XMStoreFloat4(reinterpret_cast<XMFLOAT4*>(&common.clipPlanes[i]), fixed ? XMVector4Transform(plane, XMMatrixTranspose(XMMatrixInverse(nullptr, view))) : plane);
    }

    g_renderer.setConstants(SLOT_VERTEX_COMMON, common);

    if(!fixed) {
        bindShaderConstants(m_state.vertexConstants, m_state.vertexShader->getInfo(), SLOT_VERTEX);
        return;
    }

    VertexState state = {};
    state.transformed = transformed;

    // vertices without weights only take the first matrix, the values above those for three weights stand for a single one as well
    const DWORD blend = render[D3DRS_VERTEXBLEND];
    state.blendCount = blend <= D3DVBF_3WEIGHTS && declaration.getComponentCount(D3DDECLUSAGE_BLENDWEIGHT, 0) ? blend : 0;
    for(uint i = 0; i <= state.blendCount; i++) {
        const XMMATRIX worldView = XMMatrixMultiply(load(m_state.getTransform(D3DTS_WORLDMATRIX(i))), view);
        store(state.worldViews[i], worldView);
        XMMATRIX rotation = worldView;
        rotation.r[3] = g_XMIdentityR3;
        store(state.normals[i], XMMatrixTranspose(XMMatrixInverse(nullptr, rotation)));
    }

    store(state.projection, load(m_state.getTransform(D3DTS_PROJECTION)));

    for(uint i = 0; i < 8; i++) {
        const auto& stage = m_state.stages[i];
        const DWORD source = stage[D3DTSS_TEXCOORDINDEX];
        const uint set = std::min<uint>(source & 0xffff, 7);

        state.coordinates[i] = {
            .x = set,
            .y = source >> 16,
            .z = declaration.getComponentCount(D3DDECLUSAGE_TEXCOORD, set),
            .w = transformed ? 0 : stage[D3DTSS_TEXTURETRANSFORMFLAGS] & 0xff,
        };

        if(state.coordinates[i].w)
            store(state.textures[i], load(m_state.getTransform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + i))));
    }

    if(render[D3DRS_LIGHTING]) {
        for(const auto& [index, light] : m_state.lights) {
            if(!light.enabled || state.lightCount == std::size(state.lights))
                continue;

            const D3DLIGHT9& desc = light.desc;

            LightState& result = state.lights[state.lightCount++];
            result = {
                .diffuse = toFloat4(desc.Diffuse),
                .specular = toFloat4(desc.Specular),
                .ambient = toFloat4(desc.Ambient),
                .range = desc.Range,
                .falloff = desc.Falloff,
                .attenuation = {desc.Attenuation0, desc.Attenuation1, desc.Attenuation2},
                .type = static_cast<uint>(desc.Type),
                .cosTheta = std::cos(desc.Theta / 2.0f),
                .cosPhi = std::cos(desc.Phi / 2.0f),
            };

            XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&result.position), XMVector3Transform(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&desc.Position)), view));
            XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&result.direction), XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&desc.Direction)), view)));
        }

        const D3DMATERIAL9& material = m_state.material;
        state.materialDiffuse = toFloat4(material.Diffuse);
        state.materialAmbient = toFloat4(material.Ambient);
        state.materialSpecular = toFloat4(material.Specular);
        state.materialEmissive = toFloat4(material.Emissive);
        state.materialPower = material.Power;
        state.ambient = toFloat4(render[D3DRS_AMBIENT]);

        // a color which the vertices do not have is replaced by that of the material
        const auto getSource = [&](D3DRENDERSTATETYPE type) { return render[D3DRS_COLORVERTEX] && render[type] && declaration.getComponentCount(D3DDECLUSAGE_COLOR, render[type] - 1) ? static_cast<uint>(render[type]) : 0; };
        state.diffuseSource = getSource(D3DRS_DIFFUSEMATERIALSOURCE);
        state.ambientSource = getSource(D3DRS_AMBIENTMATERIALSOURCE);
        state.specularSource = getSource(D3DRS_SPECULARMATERIALSOURCE);
        state.emissiveSource = getSource(D3DRS_EMISSIVEMATERIALSOURCE);
        state.lighting = TRUE;
        state.specularEnabled = render[D3DRS_SPECULARENABLE];
    }

    state.localViewer = render[D3DRS_LOCALVIEWER];
    state.normalize = render[D3DRS_NORMALIZENORMALS];

    if(render[D3DRS_FOGENABLE] && !render[D3DRS_FOGTABLEMODE])
        state.fogMode = render[D3DRS_FOGVERTEXMODE];

    state.rangeFog = render[D3DRS_RANGEFOGENABLE];
    state.fogStart = m_state.getFloat(D3DRS_FOGSTART);
    state.fogEnd = m_state.getFloat(D3DRS_FOGEND);
    state.fogDensity = m_state.getFloat(D3DRS_FOGDENSITY);

    if(render[D3DRS_POINTSCALEENABLE])
        state.pointScale = {m_state.getFloat(D3DRS_POINTSCALE_A), m_state.getFloat(D3DRS_POINTSCALE_B), m_state.getFloat(D3DRS_POINTSCALE_C)};

    g_renderer.setConstants(SLOT_VERTEX, state);
}

// tells whether the color of a stage depends on its texture
static bool usesTexture(const auto& stage)
{
    const auto isTexture = [&](D3DTEXTURESTAGESTATETYPE argument) { return (stage[argument] & D3DTA_SELECTMASK) == D3DTA_TEXTURE; };
    const DWORD operation = stage[D3DTSS_COLOROP];

    return
        operation == D3DTOP_BLENDTEXTUREALPHA ||
        operation == D3DTOP_BLENDTEXTUREALPHAPM ||
        (operation != D3DTOP_SELECTARG2 && isTexture(D3DTSS_COLORARG1)) ||
        (operation != D3DTOP_SELECTARG1 && isTexture(D3DTSS_COLORARG2)) ||
        (operation >= D3DTOP_MULTIPLYADD && isTexture(D3DTSS_COLORARG0));
}

// returns the number of stages which are on, the first one which is off ends the pipeline,
// also when it is off because its texture is missing
static uint getStageCount(const DeviceState& state)
{
    uint count = 0;
    while(count < state.stages.size() && state.stages[count][D3DTSS_COLOROP] != D3DTOP_DISABLE && (state.textures[count].texture || !usesTexture(state.stages[count])))
        count++;

    return count;
}

void Device::bindPixelShader()
{
    const auto& render = m_state.render;
    const auto& shader = m_state.pixelShader;
    const PixelsDesc& target = m_targets[0]->getPixels().getDesc();

    // what the pipeline does not use stays zero, because every other state gets a shader of its own
    PixelState state = {.stageCount = getStageCount(m_state)};
    state.specularEnabled = render[D3DRS_SPECULARENABLE];
    state.flatShading = render[D3DRS_SHADEMODE] == D3DSHADE_FLAT;
    state.pointSprites = m_mode.points && render[D3DRS_POINTSPRITEENABLE];
    state.keepsCorners = m_mode.keepsCorners;
    state.alphaTestFunction = render[D3DRS_ALPHATESTENABLE] ? render[D3DRS_ALPHAFUNC] - 1 : ALPHA_TEST_NONE;

    if(render[D3DRS_FOGENABLE] && !(shader && shader->getInfo().version >= 0x300)) {
        // a projection which keeps w at one leaves only z for the fog
        state.fogMode = render[D3DRS_FOGTABLEMODE] ? render[D3DRS_FOGTABLEMODE] : FOG_VERTEX;
        state.fogUsesW = m_state.hasPerspective() || m_state.getTransform(D3DTS_PROJECTION)._44 != 1.0f;
    }

    PixelValues values = {};
    values.textureFactor = toFloat4(render[D3DRS_TEXTUREFACTOR]);
    values.fogColor = toFloat4(render[D3DRS_FOGCOLOR]);
    // with a start behind the end the fog of the pixels begins at the end all at once, only that of the vertices gets thinner with the distance
    values.fogStart = std::min(m_state.getFloat(D3DRS_FOGSTART), m_state.getFloat(D3DRS_FOGEND));
    values.fogEnd = m_state.getFloat(D3DRS_FOGEND);
    values.fogDensity = m_state.getFloat(D3DRS_FOGDENSITY);
    values.alphaTestReference = static_cast<float>(render[D3DRS_ALPHAREF] & 0xff);
    values.scale = static_cast<float>(target.scale);

    // a shader of the game can read every texture, and its bump maps also use the stages
    bool comparesDepth = false;
    for(uint i = 0; i < (shader ? std::size(values.missing) : state.stageCount); i++) {
        IDirect3DBaseTexture9* const texture = m_state.textures[i].texture;
        if(!texture) {
            // a shader reads opaque black
            values.missing[i].w = 1.0f;
            continue;
        }

        const Pixels& pixels = texture::getPixels(texture);
        const Format& format = pixels.getFormat();
        const D3DRESOURCETYPE type = pixels.getDesc().type;
        values.missing[i] = {0.0f, format.channels < 2 ? 1.0f : 0.0f, format.channels < 3 ? 1.0f : 0.0f, 0.0f};

        // the vertex shader needs nothing else
        if(i >= Renderer::VERTEX_SAMPLER)
            continue;

        TextureState& result = state.textures[i];
        result.type = type == D3DRTYPE_CUBETEXTURE ? TEXTURE_CUBE : type == D3DRTYPE_VOLUMETEXTURE ? TEXTURE_VOLUME : TEXTURE_PLANE;
        result.comparison = !format.hasComparison() ? COMPARISON_NONE : m_state.samplers[i][D3DSAMP_MAGFILTER] >= D3DTEXF_LINEAR ? COMPARISON_SMOOTH : COMPARISON_NEAREST;
        comparesDepth |= format.hasComparison() && shader && shader->getInfo().samplers >> i & 1;
        result.key = !pixels.hasColorKey() ? KEY_NONE : format.pixels.alpha ? KEY_WITH_ALPHA : KEY_ALONE;
        result.keepsTexels = m_mode.keepsCorners && !pixels.getDesc().isRefined();
    }

    for(uint i = 0; i < (shader ? std::size(state.stages) : state.stageCount); i++) {
        const auto& stage = m_state.stages[i];
        const auto toFloat = [&](D3DTEXTURESTAGESTATETYPE type) { return std::bit_cast<float>(stage[type]); };
        const DWORD transform = stage[D3DTSS_TEXTURETRANSFORMFLAGS];

        StageState& result = state.stages[i];
        result.colorOperation = stage[D3DTSS_COLOROP];
        result.colorArgument0 = stage[D3DTSS_COLORARG0];
        result.colorArgument1 = stage[D3DTSS_COLORARG1];
        result.colorArgument2 = stage[D3DTSS_COLORARG2];
        result.alphaOperation = stage[D3DTSS_ALPHAOP];
        result.alphaArgument0 = stage[D3DTSS_ALPHAARG0];
        result.alphaArgument1 = stage[D3DTSS_ALPHAARG1];
        result.alphaArgument2 = stage[D3DTSS_ALPHAARG2];
        result.resultArgument = stage[D3DTSS_RESULTARG];

        if(transform & D3DTTFF_PROJECTED)
            result.divisor = transform & 0xff ? transform & 0xff : 4;

        values.stages[i] = {
            .constantColor = toFloat4(stage[D3DTSS_CONSTANT]),
            .bumpMatrix = {toFloat(D3DTSS_BUMPENVMAT00), toFloat(D3DTSS_BUMPENVMAT01), toFloat(D3DTSS_BUMPENVMAT10), toFloat(D3DTSS_BUMPENVMAT11)},
            .luminanceScale = toFloat(D3DTSS_BUMPENVLSCALE),
            .luminanceOffset = toFloat(D3DTSS_BUMPENVLOFFSET),
        };
    }

    g_renderer.setConstants(SLOT_PIXEL_VALUES, values);
    if(shader)
        bindShaderConstants(m_state.pixelConstants, shader->getInfo(), SLOT_PIXEL);

    // a shader for a single state does not have to be told about it
    ID3D11PixelShader* const native = shader ? shader->getNative(comparesDepth) : s_stateShaders.getShader(state, "fixedpixel");
    if(shader || !native)
        g_renderer.setConstants(SLOT_PIXEL_STATE, state);

    g_renderer.getContext()->PSSetShader(native ? native : m_pixelShader.Get(), nullptr, 0);
}

void Device::clearImages(DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    auto* context = g_renderer.getContext();
    const float4 value = toFloat4(color);
    for(const auto& target : m_targets) {
        if(target && flags & D3DCLEAR_TARGET)
            context->ClearRenderTargetView(target->getPixels().getTarget(target->getPart(), m_state.render[D3DRS_SRGBWRITEENABLE]), &value.x);
    }

    // a driver of AMD leaves holes when a single call clears both and the depth is neither 0 nor 1
    if(flags & D3DCLEAR_ZBUFFER)
        context->ClearDepthStencilView(useDepth(), D3D11_CLEAR_DEPTH, z, 0);
    if(flags & D3DCLEAR_STENCIL)
        context->ClearDepthStencilView(useDepth(), D3D11_CLEAR_STENCIL, 0, static_cast<UINT8>(stencil));
}

HRESULT Device::Clear(DWORD count, const D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    // Windows refuses to clear a depth buffer which is not there and leaves the targets as they are then
    if(flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL) && !m_depth)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);

    // games also pass depths outside of the buffer, where a rectangle would not be drawn at all
    z = std::clamp(z, 0.0f, 1.0f);
    const RECT limit = getVisibleArea();

    // the graphics card clears whole images much faster than it draws to them, but a depth buffer can be larger than the target
    const auto isWhole = [&](const Use<Surface>& surface) {
        const D3DBOX box = surface ? surface->getBox() : D3DBOX();
        const RECT whole = CD3D11_RECT(0, 0, box.Right, box.Bottom);
        return !surface || EqualRect(&limit, &whole);
    };

    if(!count && isWhole(m_depth) && std::ranges::all_of(m_targets, isWhole)) {
        clearImages(flags, color, z, stencil);
        return D3D_OK;
    }

    const D3DRECT everything = {limit.left, limit.top, limit.right, limit.bottom};
    const std::span<const D3DRECT> parts = count && areas ? std::span(areas, count) : std::span(&everything, 1);

    CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
    depth.DepthEnable = (flags & D3DCLEAR_ZBUFFER) != 0;
    depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
    depth.StencilEnable = (flags & D3DCLEAR_STENCIL) != 0;
    depth.FrontFace = depth.BackFace = {D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};

    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    blend.RenderTarget[0].RenderTargetWriteMask = flags & D3DCLEAR_TARGET ? D3D11_COLOR_WRITE_ENABLE_ALL : 0;

    for(uint i = 0; i < TARGET_COUNT; i++) {
        if(!m_targets[i] || (i && !(flags & D3DCLEAR_TARGET)))
            continue;

        m_targets[i]->getPixels().bindTarget(m_targets[i]->getPart(), i ? nullptr : useDepth(), m_state.render[D3DRS_SRGBWRITEENABLE]);
        g_renderer.setDepthState(depth, stencil);
        g_renderer.setBlendState(blend);
        for(const D3DRECT& part : parts) {
            RECT area = {part.x1, part.y1, part.x2, part.y2};
            if(IntersectRect(&area, &area, &limit))
                g_renderer.drawQuad(QUAD_FILL, {.destination = m_targets[i]->getArea(&area), .color = toFloat4(color), .depth = z});
        }
    }

    devicechild::invalidateDevices();
    return D3D_OK;
}
