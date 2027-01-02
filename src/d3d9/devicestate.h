/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICESTATE_H
#define DEVICESTATE_H

#include "buffer.h"
#include "shader.h"
#include "texture.h"
#include "vertexdeclaration.h"

#include <bit>

// number of a render state which only the versions before 9 have
constexpr uint ZBIAS = 47;

namespace devicestate
{
    // returns the state of a sampler which a stage of the versions before 9 still contains, nothing for the other states
    D3DSAMPLERSTATETYPE findSamplerState(uint stageState);
    D3DMATRIX multiply(const D3DMATRIX& a, const D3DMATRIX& b);
}

struct Light
{
    D3DLIGHT9 desc = {.Type = D3DLIGHT_DIRECTIONAL, .Diffuse = {1.0f, 1.0f, 1.0f, 0.0f}, .Direction = {0.0f, 0.0f, 1.0f}};
    bool enabled = false;
};

struct Stream
{
    Use<VertexBuffer> buffer;
    uint offset = 0;
    uint stride = 0;
    uint frequency = 1;
};

struct TextureSlot
{
    TextureSlot(IDirect3DBaseTexture9* texture = nullptr) : texture(texture), use(texture::getUsable(texture)) { }

    IDirect3DBaseTexture9* texture;
    Use<Usable> use;
};

struct ShaderConstants
{
    std::array<float4, 256> floats = {};
    std::array<int4, 16> integers = {};
    std::array<BOOL, 16> booleans = {};
};

// everything which a game sets before it draws
struct DeviceState
{
    static constexpr uint SAMPLER_COUNT = 20; // 16 of the pixel shader and 4 of the vertex shader

    DeviceState();

    const D3DMATRIX& getTransform(D3DTRANSFORMSTATETYPE type) const;
    // tells whether the projection makes things smaller which are farther away
    bool hasPerspective() const;
    DWORD getFvf() const { return declaration ? declaration->getFvf() : 0; }
    float getFloat(D3DRENDERSTATETYPE type) const { return std::bit_cast<float>(render[type]); }

    // each has room for the last number of its kind
    std::array<DWORD, 210> render = {};
    std::array<std::array<DWORD, 33>, 8> stages = {};
    std::array<std::array<DWORD, 14>, SAMPLER_COUNT> samplers = {};
    std::map<uint, D3DMATRIX> transforms; // those which are missing change nothing
    D3DMATERIAL9 material = {};
    std::map<uint, Light> lights;
    std::array<float4, 6> clipPlanes = {};
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    std::array<TextureSlot, SAMPLER_COUNT> textures;
    uint palette = 0;
    std::array<Stream, VertexDeclaration::STREAM_COUNT> streams;
    Use<IndexBuffer> indices;
    uint baseVertex = 0; // which version 8 has together with the indices
    Use<VertexDeclaration> declaration;
    Use<VertexShader> vertexShader;
    Use<PixelShader> pixelShader;
    ShaderConstants vertexConstants;
    ShaderConstants pixelConstants;
};

// the values of the state which a block can have on its own
enum StateKind : uint8
{
    STATE_RENDER,
    STATE_STAGE,
    STATE_SAMPLER,
    STATE_TRANSFORM,
    STATE_MATERIAL,
    STATE_LIGHT,
    STATE_LIGHT_ENABLED,
    STATE_CLIP_PLANE,
    STATE_VIEWPORT,
    STATE_SCISSOR,
    STATE_TEXTURE,
    STATE_PALETTE,
    STATE_STREAM,
    STATE_STREAM_FREQUENCY,
    STATE_INDICES,
    STATE_DECLARATION,
    STATE_VERTEX_SHADER,
    STATE_PIXEL_SHADER,
    STATE_VERTEX_FLOAT,
    STATE_VERTEX_INTEGER,
    STATE_VERTEX_BOOLEAN,
    STATE_PIXEL_FLOAT,
    STATE_PIXEL_INTEGER,
    STATE_PIXEL_BOOLEAN,
};

struct StateKey
{
    StateKind kind;
    uint index = 0;
    uint subindex = 0;
};

class Device;

// some values of the state, which a game can apply together
class StateBlock : public DeviceChild<IDirect3DStateBlock9>
{
public:
    // contains the values which the game adds
    StateBlock(Device& device);
    // contains the current values of the whole state or of a part of it
    StateBlock(Device& device, D3DSTATEBLOCKTYPE type);

    HRESULT __stdcall Capture() override;
    HRESULT __stdcall Apply() override;

    void add(const StateKey& key) { m_keys.push_back(key); }
    DeviceState& getState() { return m_state; }

private:
    void copy(const DeviceState& from, DeviceState& to) const;

    bool m_complete = false; // the keys do not matter then
    std::vector<StateKey> m_keys;
    DeviceState m_state;
};

#endif
