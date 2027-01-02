/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SHADER_H
#define SHADER_H

#include "devicechild.h"
#include "vertexdeclaration.h"

#include <future>
#include <string>

// slots of the constants, the integers and booleans of a shader follow its other constants
enum ConstantSlot : uint8
{
    SLOT_VERTEX_COMMON = 0,
    SLOT_VERTEX = 1,
    SLOT_PIXEL_VALUES = 3,
    SLOT_PIXEL = 4,
    SLOT_PIXEL_STATE = 6,
};

// what the device has to know about a shader of the game
struct ShaderInfo
{
    uint version = 0; // 0x300 for 3.0
    std::vector<DWORD> function;
    std::vector<VertexInput> inputs;
    uint samplers = 0; // a bit for each one which the shader uses
    // constants which the shader defines itself
    std::vector<std::pair<uint, float4>> floats;
    std::vector<std::pair<uint, int4>> integers;
    std::vector<std::pair<uint, BOOL>> booleans;
};

// registers with the inputs which a vertex shader finds there
typedef std::vector<std::pair<uint, VertexInput>> InputList;

namespace shader
{
    // translates a shader of the versions 1.0 to 3.0 into HLSL, before Direct3D 9 its function does not tell its inputs
    std::string translate(const DWORD* function, ShaderInfo& info, const InputList& inputs = {});
}

// what both kinds of shaders have in common
template<typename Interface>
class Shader : public DeviceChild<Interface>
{
public:
    using DeviceChild<Interface>::DeviceChild;

    HRESULT __stdcall GetFunction(void* data, UINT* size) override {
        const UINT needed = static_cast<UINT>(m_info.function.size() * sizeof(DWORD));
        if(data && *size < needed)
            return D3DERR_INVALIDCALL;

        *size = needed;
        if(data)
            std::memcpy(data, m_info.function.data(), needed);

        return D3D_OK;
    }

    const ShaderInfo& getInfo() const { return m_info; }

protected:
    ShaderInfo m_info;
};

// other threads compile the shaders, so a game which loads hundreds of them goes on at once,
// it only waits for one which it already draws with

class VertexShader : public Shader<IDirect3DVertexShader9>
{
public:
    VertexShader(IDirect3DDevice9* device, const DWORD* function, const InputList& inputs = {});

    // returns the compiled code, which describes the inputs, or nothing when the shader could not be compiled
    std::span<const BYTE> getCode() const;
    // returns nothing when the shader could not be compiled
    ID3D11VertexShader* getNative();

private:
    std::shared_future<ComPtr<ID3DBlob>> m_code;
    ComPtr<ID3D11VertexShader> m_native;
};

class PixelShader : public Shader<IDirect3DPixelShader9>
{
public:
    PixelShader(IDirect3DDevice9* device, const DWORD* function);

    // returns nothing when the shader could not be compiled, a texture which compares its depth needs a version of its own,
    // because few games have one but every access of the others would take longer, to compile as well as to draw
    ID3D11PixelShader* getNative(bool comparesDepth = false);

private:
    std::shared_future<ComPtr<ID3D11PixelShader>> m_natives[2];
};

#endif
