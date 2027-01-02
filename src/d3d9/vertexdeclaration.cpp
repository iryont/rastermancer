/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "vertexdeclaration.h"

#include <algorithm>

// how the graphics card reads a type of D3DDECLTYPE, integers are read as fractions and multiplied by the shader
struct ElementType
{
    DXGI_FORMAT format;
    uint components;
    float scale = 1.0f;
};

static constexpr ElementType TYPES[] = {
    {DXGI_FORMAT_R32_FLOAT, 1}, // D3DDECLTYPE_FLOAT1
    {DXGI_FORMAT_R32G32_FLOAT, 2}, // D3DDECLTYPE_FLOAT2
    {DXGI_FORMAT_R32G32B32_FLOAT, 3}, // D3DDECLTYPE_FLOAT3
    {DXGI_FORMAT_R32G32B32A32_FLOAT, 4}, // D3DDECLTYPE_FLOAT4
    {DXGI_FORMAT_B8G8R8A8_UNORM, 4}, // D3DDECLTYPE_D3DCOLOR
    {DXGI_FORMAT_R8G8B8A8_UNORM, 4, 255.0f}, // D3DDECLTYPE_UBYTE4
    {DXGI_FORMAT_R16G16_SNORM, 2, 32767.0f}, // D3DDECLTYPE_SHORT2
    {DXGI_FORMAT_R16G16B16A16_SNORM, 4, 32767.0f}, // D3DDECLTYPE_SHORT4
    {DXGI_FORMAT_R8G8B8A8_UNORM, 4}, // D3DDECLTYPE_UBYTE4N
    {DXGI_FORMAT_R16G16_SNORM, 2}, // D3DDECLTYPE_SHORT2N
    {DXGI_FORMAT_R16G16B16A16_SNORM, 4}, // D3DDECLTYPE_SHORT4N
    {DXGI_FORMAT_R16G16_UNORM, 2}, // D3DDECLTYPE_USHORT2N
    {DXGI_FORMAT_R16G16B16A16_UNORM, 4}, // D3DDECLTYPE_USHORT4N
    {DXGI_FORMAT_R10G10B10A2_UNORM, 3, 1023.0f}, // D3DDECLTYPE_UDEC3
    {DXGI_FORMAT_R10G10B10A2_UNORM, 3}, // D3DDECLTYPE_DEC3N
    {DXGI_FORMAT_R16G16_FLOAT, 2}, // D3DDECLTYPE_FLOAT16_2
    {DXGI_FORMAT_R16G16B16A16_FLOAT, 4}, // D3DDECLTYPE_FLOAT16_4
};

static std::vector<D3DVERTEXELEMENT9> createElements(DWORD fvf)
{
    std::vector<D3DVERTEXELEMENT9> elements;
    WORD offset = 0;

    const auto add = [&](D3DDECLTYPE type, D3DDECLUSAGE usage, uint index = 0) {
        elements.push_back({0, offset, static_cast<BYTE>(type), D3DDECLMETHOD_DEFAULT, static_cast<BYTE>(usage), static_cast<BYTE>(index)});
        offset += static_cast<WORD>(VertexDeclaration::getSize(type));
    };

    const DWORD position = fvf & D3DFVF_POSITION_MASK;
    if(position == D3DFVF_XYZRHW)
        add(D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITIONT);
    else if(position)
        add(position == D3DFVF_XYZW ? D3DDECLTYPE_FLOAT4 : D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION);

    if(position >= D3DFVF_XYZB1 && position <= D3DFVF_XYZB5) {
        // the last weight can be the numbers of the matrices instead
        const bool hasIndices = fvf & (D3DFVF_LASTBETA_UBYTE4 | D3DFVF_LASTBETA_D3DCOLOR) || position == D3DFVF_XYZB5;
        const uint weights = (position - D3DFVF_XYZB1) / 2 + 1 - hasIndices;
        if(weights)
            add(static_cast<D3DDECLTYPE>(D3DDECLTYPE_FLOAT1 + weights - 1), D3DDECLUSAGE_BLENDWEIGHT);
        if(hasIndices)
            add(fvf & D3DFVF_LASTBETA_D3DCOLOR ? D3DDECLTYPE_D3DCOLOR : D3DDECLTYPE_UBYTE4, D3DDECLUSAGE_BLENDINDICES);
    }

    if(fvf & D3DFVF_NORMAL)
        add(D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL);
    if(fvf & D3DFVF_PSIZE)
        add(D3DDECLTYPE_FLOAT1, D3DDECLUSAGE_PSIZE);
    if(fvf & D3DFVF_DIFFUSE)
        add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0);
    if(fvf & D3DFVF_SPECULAR)
        add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1);

    // two bits per set tell its size, 0 stands for two components
    static constexpr D3DDECLTYPE SIZES[] = {D3DDECLTYPE_FLOAT2, D3DDECLTYPE_FLOAT3, D3DDECLTYPE_FLOAT4, D3DDECLTYPE_FLOAT1};
    for(uint i = 0; i < (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT; i++)
        add(SIZES[fvf >> (16 + 2 * i) & 3], D3DDECLUSAGE_TEXCOORD, i);

    elements.push_back(D3DDECL_END());
    return elements;
}

VertexDeclaration::VertexDeclaration(IDirect3DDevice9* device, const D3DVERTEXELEMENT9* elements) : DeviceChild(device)
{
    do
        m_elements.push_back(*elements++);
    while(m_elements.back().Stream != 0xff);
}

VertexDeclaration::VertexDeclaration(IDirect3DDevice9* device, DWORD fvf) : DeviceChild(device), m_fvf(fvf), m_elements(createElements(fvf))
{
}

HRESULT VertexDeclaration::GetDeclaration(D3DVERTEXELEMENT9* elements, UINT* count)
{
    *count = static_cast<UINT>(m_elements.size());
    if(elements)
        std::ranges::copy(m_elements, elements);

    return D3D_OK;
}

ID3D11InputLayout* VertexDeclaration::getLayout(const std::vector<VertexInput>& inputs, std::span<const BYTE> code, const std::array<uint, STREAM_COUNT>& steps)
{
    auto& layout = m_layouts[{inputs, steps}];
    if(!layout) {
        std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
        for(const VertexInput& input : inputs) {
            if(const D3DVERTEXELEMENT9* element = findElement(input.usage, input.index)) {
                elements.push_back({
                    .SemanticName = SEMANTIC_NAMES[input.usage],
                    .SemanticIndex = input.index,
                    .Format = TYPES[element->Type].format,
                    .InputSlot = element->Stream,
                    .AlignedByteOffset = element->Offset,
                    .InputSlotClass = steps[element->Stream] ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA,
                    .InstanceDataStepRate = steps[element->Stream],
                });
            } else {
                // the stream of the device has zeros and then ones, a missing diffuse color is white
                const bool ones = input.usage == D3DDECLUSAGE_COLOR && input.index == 0;

                elements.push_back({
                    .SemanticName = SEMANTIC_NAMES[input.usage],
                    .SemanticIndex = input.index,
                    .Format = DXGI_FORMAT_R32G32B32A32_FLOAT,
                    .InputSlot = STREAM_COUNT,
                    .AlignedByteOffset = ones ? 16u : 0u,
                    .InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA,
                    .InstanceDataStepRate = 0,
                });
            }
        }

        g_renderer.getDevice()->CreateInputLayout(elements.data(), static_cast<UINT>(elements.size()), code.data(), code.size(), &layout);
    }

    return layout.Get();
}

std::array<float4, 16> VertexDeclaration::getScales(std::span<const VertexInput> inputs) const
{
    std::array<float4, 16> scales = {};
    for(size_t i = 0; i < inputs.size(); i++) {
        if(const D3DVERTEXELEMENT9* element = findElement(inputs[i].usage, inputs[i].index)) {
            const ElementType& type = TYPES[element->Type];
            scales[i] = {type.scale, type.components > 1 ? type.scale : 1.0f, type.components > 2 ? type.scale : 1.0f, type.components > 3 ? type.scale : 1.0f};
        }
    }

    return scales;
}

uint VertexDeclaration::getComponentCount(uint usage, uint index) const
{
    const D3DVERTEXELEMENT9* element = findElement(usage, index);
    return element ? TYPES[element->Type].components : 0;
}

uint VertexDeclaration::getStride() const
{
    const D3DVERTEXELEMENT9& last = m_elements[m_elements.size() - 2];
    return last.Offset + getSize(last.Type);
}

const D3DVERTEXELEMENT9* VertexDeclaration::findElement(uint usage, uint index) const
{
    // a shader reads pretransformed positions like the others
    const auto element = std::ranges::find_if(m_elements, [&](const D3DVERTEXELEMENT9& e) { return e.Type != D3DDECLTYPE_UNUSED && (e.Usage == usage || (e.Usage == D3DDECLUSAGE_POSITIONT && usage == D3DDECLUSAGE_POSITION)) && e.UsageIndex == index; });
    return element == m_elements.end() ? nullptr : &*element;
}
