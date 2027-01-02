/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "devicestate.h"
#include "device.h"

#include <DirectXMath.h>
#include <algorithm>

D3DSAMPLERSTATETYPE devicestate::findSamplerState(uint stageState)
{
    // the numbers follow each other, only the last coordinate has another place
    static constexpr uint ADDRESS_U = 13, ADDRESS_W = 25;

    static constexpr D3DSAMPLERSTATETYPE STATES[] = {
        D3DSAMP_ADDRESSU,
        D3DSAMP_ADDRESSV,
        D3DSAMP_BORDERCOLOR,
        D3DSAMP_MAGFILTER,
        D3DSAMP_MINFILTER,
        D3DSAMP_MIPFILTER,
        D3DSAMP_MIPMAPLODBIAS,
        D3DSAMP_MAXMIPLEVEL,
        D3DSAMP_MAXANISOTROPY,
    };

    if(stageState == ADDRESS_W)
        return D3DSAMP_ADDRESSW;

    const uint index = stageState - ADDRESS_U;
    return index < std::size(STATES) ? STATES[index] : D3DSAMPLERSTATETYPE();
}

D3DMATRIX devicestate::multiply(const D3DMATRIX& a, const D3DMATRIX& b)
{
    D3DMATRIX result;
    const auto load = [](const D3DMATRIX& matrix) { return DirectX::XMLoadFloat4x4(reinterpret_cast<const DirectX::XMFLOAT4X4*>(&matrix)); };
    DirectX::XMStoreFloat4x4(reinterpret_cast<DirectX::XMFLOAT4X4*>(&result), load(a) * load(b));
    return result;
}

DeviceState::DeviceState()
{
    render[D3DRS_FILLMODE] = D3DFILL_SOLID;
    render[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    render[D3DRS_CULLMODE] = D3DCULL_CCW;
    render[D3DRS_ZWRITEENABLE] = render[D3DRS_LASTPIXEL] = render[D3DRS_CLIPPING] = render[D3DRS_LIGHTING] = render[D3DRS_COLORVERTEX] = render[D3DRS_LOCALVIEWER] = render[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
    render[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    render[D3DRS_ALPHAFUNC] = render[D3DRS_STENCILFUNC] = render[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
    render[D3DRS_SRCBLEND] = render[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
    render[D3DRS_DESTBLEND] = render[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    render[D3DRS_BLENDOP] = render[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
    render[D3DRS_STENCILFAIL] = render[D3DRS_STENCILZFAIL] = render[D3DRS_STENCILPASS] = render[D3DRS_CCW_STENCILFAIL] = render[D3DRS_CCW_STENCILZFAIL] = render[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP;
    render[D3DRS_STENCILMASK] = render[D3DRS_STENCILWRITEMASK] = render[D3DRS_MULTISAMPLEMASK] = render[D3DRS_TEXTUREFACTOR] = render[D3DRS_BLENDFACTOR] = 0xffffffff;
    render[D3DRS_COLORWRITEENABLE] = render[D3DRS_COLORWRITEENABLE1] = render[D3DRS_COLORWRITEENABLE2] = render[D3DRS_COLORWRITEENABLE3] = 0xf;
    render[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    render[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    render[D3DRS_POSITIONDEGREE] = D3DDEGREE_CUBIC;
    render[D3DRS_NORMALDEGREE] = D3DDEGREE_LINEAR;
    render[D3DRS_FOGEND] = render[D3DRS_FOGDENSITY] = render[D3DRS_POINTSIZE] = render[D3DRS_POINTSIZE_MIN] = render[D3DRS_POINTSCALE_A] = render[D3DRS_MINTESSELLATIONLEVEL] = render[D3DRS_MAXTESSELLATIONLEVEL] = render[D3DRS_ADAPTIVETESS_Z] = std::bit_cast<DWORD>(1.0f);
    render[D3DRS_POINTSIZE_MAX] = std::bit_cast<DWORD>(64.0f);

    for(uint i = 0; i < stages.size(); i++) {
        auto& stage = stages[i];
        stage[D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
        stage[D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        stage[D3DTSS_COLORARG1] = stage[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        stage[D3DTSS_COLORARG0] = stage[D3DTSS_COLORARG2] = stage[D3DTSS_ALPHAARG0] = stage[D3DTSS_ALPHAARG2] = stage[D3DTSS_RESULTARG] = D3DTA_CURRENT;
        stage[D3DTSS_TEXCOORDINDEX] = i;
    }

    for(auto& sampler : samplers) {
        sampler[D3DSAMP_ADDRESSU] = sampler[D3DSAMP_ADDRESSV] = sampler[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        sampler[D3DSAMP_MAGFILTER] = sampler[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        sampler[D3DSAMP_MAXANISOTROPY] = 1;
    }
}

const D3DMATRIX& DeviceState::getTransform(D3DTRANSFORMSTATETYPE type) const
{
    static constexpr D3DMATRIX IDENTITY = {{{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}}};
    const auto transform = transforms.find(type);
    return transform == transforms.end() ? IDENTITY : transform->second;
}

bool DeviceState::hasPerspective() const
{
    const D3DMATRIX& projection = getTransform(D3DTS_PROJECTION);
    return projection._14 != 0.0f || projection._24 != 0.0f || projection._34 != 0.0f;
}

static void copyValue(const StateKey& key, const DeviceState& from, DeviceState& to)
{
    const uint i = key.index;
    switch(key.kind) {
        case STATE_RENDER:
            to.render[i] = from.render[i];
            break;
        case STATE_STAGE:
            to.stages[i][key.subindex] = from.stages[i][key.subindex];
            break;
        case STATE_SAMPLER:
            to.samplers[i][key.subindex] = from.samplers[i][key.subindex];
            break;
        case STATE_TRANSFORM:
            if(const auto matrix = from.transforms.find(i); matrix != from.transforms.end())
                to.transforms[i] = matrix->second;
            else
                to.transforms.erase(i);
            break;
        case STATE_MATERIAL:
            to.material = from.material;
            break;
        case STATE_LIGHT:
            to.lights[i].desc = from.lights.contains(i) ? from.lights.at(i).desc : Light().desc;
            break;
        case STATE_LIGHT_ENABLED:
            to.lights[i].enabled = from.lights.contains(i) && from.lights.at(i).enabled;
            break;
        case STATE_CLIP_PLANE:
            to.clipPlanes[i] = from.clipPlanes[i];
            break;
        case STATE_VIEWPORT:
            to.viewport = from.viewport;
            break;
        case STATE_SCISSOR:
            to.scissor = from.scissor;
            break;
        case STATE_TEXTURE:
            to.textures[i] = from.textures[i];
            break;
        case STATE_PALETTE:
            to.palette = from.palette;
            break;
        case STATE_STREAM:
            to.streams[i].buffer = from.streams[i].buffer;
            to.streams[i].offset = from.streams[i].offset;
            to.streams[i].stride = from.streams[i].stride;
            break;
        case STATE_STREAM_FREQUENCY:
            to.streams[i].frequency = from.streams[i].frequency;
            break;
        case STATE_INDICES:
            to.indices = from.indices;
            to.baseVertex = from.baseVertex;
            break;
        case STATE_DECLARATION:
            to.declaration = from.declaration;
            break;
        case STATE_VERTEX_SHADER:
            to.vertexShader = from.vertexShader;
            break;
        case STATE_PIXEL_SHADER:
            to.pixelShader = from.pixelShader;
            break;
        case STATE_VERTEX_FLOAT:
            to.vertexConstants.floats[i] = from.vertexConstants.floats[i];
            break;
        case STATE_VERTEX_INTEGER:
            to.vertexConstants.integers[i] = from.vertexConstants.integers[i];
            break;
        case STATE_VERTEX_BOOLEAN:
            to.vertexConstants.booleans[i] = from.vertexConstants.booleans[i];
            break;
        case STATE_PIXEL_FLOAT:
            to.pixelConstants.floats[i] = from.pixelConstants.floats[i];
            break;
        case STATE_PIXEL_INTEGER:
            to.pixelConstants.integers[i] = from.pixelConstants.integers[i];
            break;
        case STATE_PIXEL_BOOLEAN:
            to.pixelConstants.booleans[i] = from.pixelConstants.booleans[i];
            break;
    }
}

StateBlock::StateBlock(Device& device) : DeviceChild(&device)
{
}

StateBlock::StateBlock(Device& device, D3DSTATEBLOCKTYPE type) : StateBlock(device)
{
    m_complete = type == D3DSBT_ALL;
    if(type != D3DSBT_PIXELSTATE) {
        // a block never learns of the lights which are created after it
        for(const auto& [index, light] : device.getState().lights) {
            add({STATE_LIGHT, index});
            add({STATE_LIGHT_ENABLED, index});
        }
    }

    if(!m_complete) {
        // the render states of the vertex pipeline and those which belong to both, all others are the ones of the pixel pipeline
        static constexpr D3DRENDERSTATETYPE SHARED_STATES[] = {D3DRS_SHADEMODE, D3DRS_FOGSTART, D3DRS_FOGEND, D3DRS_FOGDENSITY};

        static constexpr D3DRENDERSTATETYPE VERTEX_STATES[] = {
            D3DRS_CULLMODE,
            D3DRS_FOGENABLE,
            D3DRS_SPECULARENABLE,
            D3DRS_FOGCOLOR,
            D3DRS_FOGTABLEMODE,
            D3DRS_RANGEFOGENABLE,
            D3DRS_CLIPPING,
            D3DRS_LIGHTING,
            D3DRS_AMBIENT,
            D3DRS_FOGVERTEXMODE,
            D3DRS_COLORVERTEX,
            D3DRS_LOCALVIEWER,
            D3DRS_NORMALIZENORMALS,
            D3DRS_DIFFUSEMATERIALSOURCE,
            D3DRS_SPECULARMATERIALSOURCE,
            D3DRS_AMBIENTMATERIALSOURCE,
            D3DRS_EMISSIVEMATERIALSOURCE,
            D3DRS_VERTEXBLEND,
            D3DRS_CLIPPLANEENABLE,
            D3DRS_POINTSIZE,
            D3DRS_POINTSIZE_MIN,
            D3DRS_POINTSPRITEENABLE,
            D3DRS_POINTSCALEENABLE,
            D3DRS_POINTSCALE_A,
            D3DRS_POINTSCALE_B,
            D3DRS_POINTSCALE_C,
            D3DRS_MULTISAMPLEANTIALIAS,
            D3DRS_MULTISAMPLEMASK,
            D3DRS_POINTSIZE_MAX,
            D3DRS_INDEXEDVERTEXBLENDENABLE,
            D3DRS_TWEENFACTOR,
        };

        const bool vertex = type == D3DSBT_VERTEXSTATE;

        const auto addRange = [&](StateKind kind, size_t count, size_t size = 1) {
            for(uint i = 0; i < count; i++) {
                for(uint j = 0; j < size; j++)
                    add({kind, i, j});
            }
        };

        for(uint i = 0; i < m_state.render.size(); i++) {
            const auto state = static_cast<D3DRENDERSTATETYPE>(i);
            if(std::ranges::contains(SHARED_STATES, state) || std::ranges::contains(VERTEX_STATES, state) == vertex)
                add({STATE_RENDER, i});
        }

        if(vertex) {
            for(uint i = 0; i < m_state.stages.size(); i++) {
                add({STATE_STAGE, i, D3DTSS_TEXCOORDINDEX});
                add({STATE_STAGE, i, D3DTSS_TEXTURETRANSFORMFLAGS});
            }

            add({STATE_DECLARATION});
            addRange(STATE_STREAM_FREQUENCY, VertexDeclaration::STREAM_COUNT);
        } else {
            addRange(STATE_STAGE, m_state.stages.size(), m_state.stages[0].size());
            addRange(STATE_SAMPLER, m_state.samplers.size(), m_state.samplers[0].size());
        }

        add({vertex ? STATE_VERTEX_SHADER : STATE_PIXEL_SHADER});
        addRange(vertex ? STATE_VERTEX_FLOAT : STATE_PIXEL_FLOAT, 256);
        addRange(vertex ? STATE_VERTEX_INTEGER : STATE_PIXEL_INTEGER, 16);
        addRange(vertex ? STATE_VERTEX_BOOLEAN : STATE_PIXEL_BOOLEAN, 16);
    }

    Capture();
}

HRESULT StateBlock::Capture()
{
    copy(static_cast<Device*>(m_device)->getState(), m_state);
    return D3D_OK;
}

HRESULT StateBlock::Apply()
{
    DeviceState& state = static_cast<Device*>(m_device)->getState();

    // a block without a declaration leaves the current vertex format in use
    const auto declaration = state.declaration;
    copy(m_state, state);
    if(!state.declaration)
        state.declaration = declaration;

    devicechild::invalidateDevices();
    return D3D_OK;
}

void StateBlock::copy(const DeviceState& from, DeviceState& to) const
{
    if(m_complete) {
        // the lights follow with the keys, those which the block does not know stay as they are
        auto lights = std::move(to.lights);
        to = from;
        to.lights = std::move(lights);
    }

    for(const StateKey& key : m_keys)
        copyValue(key, from, to);
}
