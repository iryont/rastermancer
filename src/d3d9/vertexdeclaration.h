/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VERTEXDECLARATION_H
#define VERTEXDECLARATION_H

#include "devicechild.h"
#include <core/renderer.h>
#include <core/shadertypes.h>

#include <array>
#include <compare>
#include <span>

// a value which a vertex shader reads
struct VertexInput
{
    auto operator<=>(const VertexInput&) const = default;

    uint8 usage; // of D3DDECLUSAGE
    uint8 index;
};

// names of the values by their number in D3DDECLUSAGE
inline constexpr const char* SEMANTIC_NAMES[] = {"POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL", "PSIZE", "TEXCOORD", "TANGENT", "BINORMAL", "TESSFACTOR", "POSITION", "COLOR", "FOG", "DEPTH", "SAMPLE"};

// tells which values the vertices of the game have and where
class VertexDeclaration : public DeviceChild<IDirect3DVertexDeclaration9>
{
public:
    // streams from this number on belong to the device
    static constexpr uint STREAM_COUNT = 16;
    // the most bytes from one vertex to the next
    static constexpr uint LARGEST_STRIDE = 508;

    VertexDeclaration(IDirect3DDevice9* device, const D3DVERTEXELEMENT9* elements);
    // the flags are the way in which games used to describe their vertices
    VertexDeclaration(IDirect3DDevice9* device, DWORD fvf);

    // returns the number of bytes of a type which the versions before Direct3D 9 have
    static uint getSize(uint type) { return type <= D3DDECLTYPE_FLOAT4 ? 4 * (type + 1) : type == D3DDECLTYPE_SHORT4 ? 8 : 4; }

    HRESULT __stdcall GetDeclaration(D3DVERTEXELEMENT9* elements, UINT* count) override;

    // connects the vertices with the inputs of a shader, those which the vertices do not have are read from the stream of the device,
    // the values of a stream with a step, or of all streams for points, belong to an instance
    ID3D11InputLayout* getLayout(const std::vector<VertexInput>& inputs, std::span<const BYTE> code, const std::array<uint, STREAM_COUNT>& steps);
    // returns the factors which turn the inputs back into integers
    std::array<float4, 16> getScales(std::span<const VertexInput> inputs) const;
    // returns how many components a value has, 0 when the vertices do not have it
    uint getComponentCount(uint usage, uint index) const;
    const D3DVERTEXELEMENT9* findElement(uint usage, uint index) const;
    // returns the bytes of a vertex which has nothing behind its last value
    uint getStride() const;
    DWORD getFvf() const { return m_fvf; }
    bool isTransformed() const { return getComponentCount(D3DDECLUSAGE_POSITIONT, 0) != 0; }

private:
    typedef std::pair<std::vector<VertexInput>, std::array<uint, STREAM_COUNT>> LayoutKey;

    DWORD m_fvf = 0;
    std::vector<D3DVERTEXELEMENT9> m_elements; // with the one which marks the end
    std::map<LayoutKey, ComPtr<ID3D11InputLayout>> m_layouts;
};

#endif
