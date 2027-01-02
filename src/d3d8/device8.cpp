/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "device8.h"
#include "direct3d8.h"

#include <algorithm>

// values which the registers of a vertex shader have by their number, the elements of Direct3D 9 name them instead
static constexpr VertexInput REGISTERS[] = {
    {D3DDECLUSAGE_POSITION, 0},
    {D3DDECLUSAGE_BLENDWEIGHT, 0},
    {D3DDECLUSAGE_BLENDINDICES, 0},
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
    {D3DDECLUSAGE_POSITION, 1},
    {D3DDECLUSAGE_NORMAL, 1},
};

// copies the numbers of a declaration or of a shader to the game
static HRESULT copyTokens(std::span<const DWORD> tokens, void* data, DWORD* size)
{
    const DWORD needed = static_cast<DWORD>(tokens.size_bytes());
    if(data && *size < needed)
        return D3DERR_MOREDATA;

    *size = needed;
    if(data)
        std::ranges::copy(tokens, static_cast<DWORD*>(data));

    return D3D_OK;
}

D3DCAPS8 Device8::toCaps8(D3DCAPS9 caps)
{
    caps.Caps2 |= D3DCAPS2_CANRENDERWINDOWED;
    caps.RasterCaps |= D3DPRASTERCAPS_ZBIAS;
    caps.VertexShaderVersion = D3DVS_VERSION(1, 1);
    caps.PixelShaderVersion = D3DPS_VERSION(1, 4);
    return *reinterpret_cast<const D3DCAPS8*>(&caps);
}

D3DPRESENT_PARAMETERS Device8::toParameters9(const D3DPRESENT_PARAMETERS8& parameters)
{
    // in a window only an effect of its own waits for the refresh of the monitor
    const bool waits = parameters.swapEffect == D3DSWAPEFFECT_COPY_VSYNC;
    const UINT interval = !parameters.windowed ? parameters.interval : waits ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;

    return {
        .BackBufferWidth = parameters.width,
        .BackBufferHeight = parameters.height,
        .BackBufferFormat = parameters.format,
        .BackBufferCount = parameters.count,
        .MultiSampleType = parameters.samples,
        .MultiSampleQuality = 0,
        .SwapEffect = waits ? D3DSWAPEFFECT_COPY : parameters.swapEffect,
        .hDeviceWindow = parameters.window,
        .Windowed = parameters.windowed,
        .EnableAutoDepthStencil = parameters.enableDepth,
        .AutoDepthStencilFormat = parameters.depthFormat,
        .Flags = parameters.flags,
        .FullScreen_RefreshRateInHz = parameters.refreshRate,
        .PresentationInterval = interval,
    };
}

HRESULT Device8::GetDirect3D(IDirect3D8** direct3D)
{
    return m_native->GetDirect3D(Wrapped<Direct3D8>(direct3D));
}

HRESULT Device8::GetDeviceCaps(D3DCAPS8* caps)
{
    D3DCAPS9 native;
    m_native->GetDeviceCaps(&native);
    *caps = toCaps8(native);
    return D3D_OK;
}

HRESULT Device8::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8* parameters, IDirect3DSwapChain8** chain)
{
    D3DPRESENT_PARAMETERS native = toParameters9(*parameters);
    const HRESULT result = m_native->CreateAdditionalSwapChain(&native, Wrapped<SwapChain8>(chain));
    parameters->count = native.BackBufferCount;
    return result;
}

HRESULT Device8::Reset(D3DPRESENT_PARAMETERS8* parameters)
{
    D3DPRESENT_PARAMETERS native = toParameters9(*parameters);
    const HRESULT result = m_native->Reset(&native);
    parameters->count = native.BackBufferCount;
    return result;
}

HRESULT Device8::CopyRects(IDirect3DSurface8* source, const RECT* areas, UINT count, IDirect3DSurface8* destination, const POINT* positions)
{
    if(!areas)
        return m_native->UpdateSurface(wrapper8::unwrap<Surface8>(source), nullptr, wrapper8::unwrap<Surface8>(destination), nullptr);

    for(UINT i = 0; i < count; i++) {
        // without positions the parts stay where they are
        const POINT position = positions ? positions[i] : POINT(areas[i].left, areas[i].top);
        const HRESULT result = m_native->UpdateSurface(wrapper8::unwrap<Surface8>(source), &areas[i], wrapper8::unwrap<Surface8>(destination), &position);
        if(FAILED(result))
            return result;
    }

    return D3D_OK;
}

HRESULT Device8::SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth)
{
    // the viewport also starts over when the target stays the same
    ComPtr<IDirect3DSurface9> color = wrapper8::unwrap<Surface8>(target);
    if(!color)
        m_native->GetRenderTarget(0, &color);

    m_native->SetRenderTarget(0, color.Get());
    return m_native->SetDepthStencilSurface(wrapper8::unwrap<Surface8>(depth));
}

template<typename T>
DWORD Device8::store(std::map<DWORD, T>& objects, std::type_identity_t<T> object)
{
    const std::lock_guard lock(g_renderer);
    m_lastHandle += 2;
    objects.emplace(m_lastHandle, std::move(object));
    return m_lastHandle;
}

template<typename T>
const T* Device8::find(const std::map<DWORD, T>& objects, DWORD handle)
{
    const std::lock_guard lock(g_renderer);
    const auto object = objects.find(handle);
    return object == objects.end() ? nullptr : &object->second;
}

HRESULT Device8::EndStateBlock(DWORD* handle)
{
    ComPtr<IDirect3DStateBlock9> block;
    const HRESULT result = m_native->EndStateBlock(&block);
    if(SUCCEEDED(result))
        *handle = store(m_blocks, static_cast<StateBlock*>(block.Get()));

    return result;
}

HRESULT Device8::ApplyStateBlock(DWORD handle)
{
    const auto* block = find(m_blocks, handle);
    return block ? (*block)->Apply() : D3DERR_INVALIDCALL;
}

HRESULT Device8::CaptureStateBlock(DWORD handle)
{
    const auto* block = find(m_blocks, handle);
    return block ? (*block)->Capture() : D3DERR_INVALIDCALL;
}

HRESULT Device8::CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* handle)
{
    ComPtr<IDirect3DStateBlock9> block;
    m_native->CreateStateBlock(type, &block);
    *handle = store(m_blocks, static_cast<StateBlock*>(block.Get()));
    return D3D_OK;
}

HRESULT Device8::GetTexture(DWORD stage, IDirect3DBaseTexture8** texture)
{
    IDirect3DBaseTexture9* native = nullptr;
    const HRESULT result = m_native->GetTexture(stage, &native);
    *texture = resource8::wrapTexture(native);
    return result;
}

HRESULT Device8::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value)
{
    const D3DSAMPLERSTATETYPE sampler = devicestate::findSamplerState(type);
    return sampler ? m_native->GetSamplerState(stage, sampler, value) : m_native->GetTextureStageState(stage, type, value);
}

HRESULT Device8::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
    const D3DSAMPLERSTATETYPE sampler = devicestate::findSamplerState(type);
    return sampler ? m_native->SetSamplerState(stage, sampler, value) : m_native->SetTextureStageState(stage, type, value);
}

HRESULT Device8::CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD)
{
    VertexShader8 result;
    std::vector<D3DVERTEXELEMENT9> elements;
    InputList inputs;
    WORD stream = 0;
    WORD offset = 0;

    const DWORD* token = declaration;
    for(; *token != 0xffffffff; token++) {
        const DWORD number = *token & 0x1f;
        const DWORD type = *token >> 16 & 0xf;
        switch(*token >> 29) {
            case D3DVSD_TOKEN_STREAM:
                stream = static_cast<WORD>(number);
                offset = 0;
                break;
            case D3DVSD_TOKEN_STREAMDATA:
                // a token with this bit only leaves out as many numbers as the type tells
                if(*token >> 28 & 1) {
                    offset += static_cast<WORD>(type * sizeof(DWORD));
                    break;
                }

                elements.push_back({stream, offset, static_cast<BYTE>(type), D3DDECLMETHOD_DEFAULT, REGISTERS[number].usage, REGISTERS[number].index});
                inputs.emplace_back(number, REGISTERS[number]);
                offset += static_cast<WORD>(VertexDeclaration::getSize(type));
                break;
            case D3DVSD_TOKEN_CONSTMEM: {
                const DWORD count = *token >> 25 & 0xf;
                for(DWORD i = 0; i < count; i++)
                    result.constants[(*token & 0x7f) + i] = *reinterpret_cast<const float4*>(token + 1 + 4 * i);

                token += 4 * count;
                break;
            }

            case D3DVSD_TOKEN_EXT:
                token += *token >> 24 & 0x1f;
                break;
        }
    }

    elements.push_back(D3DDECL_END());

    // the device keeps these objects, the game only gets a number
    result.tokens.assign(declaration, token + 1);
    result.declaration.attach(new VertexDeclaration(m_native, elements.data()));
    if(function)
        result.shader.attach(new VertexShader(m_native, function, inputs));

    *handle = store(m_vertexShaders, std::move(result));
    return D3D_OK;
}

HRESULT Device8::SetVertexShader(DWORD handle)
{
    if(!(handle & 1)) {
        m_native->SetVertexShader(nullptr);
        return handle ? m_native->SetFVF(handle) : m_native->SetVertexDeclaration(nullptr);
    }

    const VertexShader8* shader = find(m_vertexShaders, handle);
    if(!shader)
        return D3DERR_INVALIDCALL;

    for(const auto& [index, value] : shader->constants)
        m_native->SetVertexShaderConstantF(index, &value.x, 1);

    m_native->SetVertexDeclaration(shader->declaration.get());
    return m_native->SetVertexShader(shader->shader.get());
}

HRESULT Device8::GetVertexShader(DWORD* handle)
{
    const std::lock_guard lock(g_renderer);

    // a state block can have changed it
    const auto shader = std::ranges::find_if(m_vertexShaders, [&](const auto& entry) { return entry.second.declaration == m_native->getState().declaration; });
    if(shader == m_vertexShaders.end())
        return m_native->GetFVF(handle);

    *handle = shader->first;
    return D3D_OK;
}

HRESULT Device8::GetVertexShaderDeclaration(DWORD handle, void* data, DWORD* size)
{
    const VertexShader8* shader = find(m_vertexShaders, handle);
    return shader ? copyTokens(shader->tokens, data, size) : D3DERR_INVALIDCALL;
}

HRESULT Device8::GetVertexShaderFunction(DWORD handle, void* data, DWORD* size)
{
    const VertexShader8* shader = find(m_vertexShaders, handle);
    if(!shader)
        return D3DERR_INVALIDCALL;

    const auto& function = shader->shader;
    return copyTokens(function ? std::span<const DWORD>(function->getInfo().function) : std::span<const DWORD>(), data, size);
}

HRESULT Device8::GetStreamSource(UINT index, IDirect3DVertexBuffer8** buffer, UINT* stride)
{
    UINT offset = 0;
    return m_native->GetStreamSource(index, Wrapped<VertexBuffer8>(buffer), &offset, stride);
}

HRESULT Device8::GetIndices(IDirect3DIndexBuffer8** buffer, UINT* base)
{
    *base = m_native->getState().baseVertex;
    return m_native->GetIndices(Wrapped<IndexBuffer8>(buffer));
}

HRESULT Device8::CreatePixelShader(const DWORD* function, DWORD* handle)
{
    ComPtr<IDirect3DPixelShader9> shader;
    const HRESULT result = m_native->CreatePixelShader(function, &shader);
    if(SUCCEEDED(result))
        *handle = store(m_pixelShaders, static_cast<PixelShader*>(shader.Get()));

    return result;
}

HRESULT Device8::SetPixelShader(DWORD handle)
{
    const auto* shader = find(m_pixelShaders, handle);
    if(handle && !shader)
        return D3DERR_INVALIDCALL;

    return m_native->SetPixelShader(shader ? shader->get() : nullptr);
}

HRESULT Device8::GetPixelShader(DWORD* handle)
{
    const std::lock_guard lock(g_renderer);
    const auto shader = std::ranges::find_if(m_pixelShaders, [&](const auto& entry) { return entry.second == m_native->getState().pixelShader; });
    *handle = shader == m_pixelShaders.end() ? 0 : shader->first;
    return D3D_OK;
}

HRESULT Device8::GetPixelShaderFunction(DWORD handle, void* data, DWORD* size)
{
    const auto* shader = find(m_pixelShaders, handle);
    return shader ? copyTokens((*shader)->getInfo().function, data, size) : D3DERR_INVALIDCALL;
}
