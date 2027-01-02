/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "vertexprocessing.h"
#include <d3d9/device.h>
#include <d3d9/pipelinestate.h>

#include <DirectXMath.h>
#include <DirectXPackedVector.h>
#include <algorithm>
#include <cmath>

using namespace DirectX;

// the light which reaches a point, each of the sums belongs to a color of the material
struct Lighting
{
    XMVECTOR ambient, diffuse, specular;
};

static XMMATRIX load(const D3DMATRIX& matrix)
{
    return XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(&matrix));
}

static XMVECTOR load(const D3DVECTOR& vector)
{
    return XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&vector));
}

static XMVECTOR load(const D3DCOLORVALUE& color)
{
    return XMLoadFloat4(reinterpret_cast<const XMFLOAT4*>(&color));
}

static XMVECTOR loadColor(D3DCOLOR color)
{
    return XMLoadColor(reinterpret_cast<const PackedVector::XMCOLOR*>(&color));
}

static D3DCOLOR toColor(FXMVECTOR color)
{
    PackedVector::XMCOLOR result;
    PackedVector::XMStoreColor(&result, color);
    return result.c;
}

static float dot(FXMVECTOR a, FXMVECTOR b)
{
    return XMVectorGetX(XMVector3Dot(a, b));
}

static XMMATRIX getWorldViewProjection(const DeviceState& state)
{
    return load(state.getTransform(D3DTS_WORLD)) * load(state.getTransform(D3DTS_VIEW)) * load(state.getTransform(D3DTS_PROJECTION));
}

// turns a position of the clip volume into pixels, z and 1 / w
static XMFLOAT4 project(const D3DVIEWPORT9& viewport, FXMVECTOR position)
{
    XMFLOAT4 p;
    XMStoreFloat4(&p, position);
    const float rhw = p.w ? 1.0f / p.w : 1.0f;

    return {
        viewport.X + (p.x * rhw + 1.0f) * viewport.Width / 2.0f,
        viewport.Y + (1.0f - p.y * rhw) * viewport.Height / 2.0f,
        viewport.MinZ + p.z * rhw * (viewport.MaxZ - viewport.MinZ),
        rhw,
    };
}

// returns flags for the borders of the clip volume which a position is behind
static DWORD getOutside(FXMVECTOR position)
{
    XMFLOAT4 p;
    XMStoreFloat4(&p, position);

    return
        (p.x < -p.w ? D3DCLIP_LEFT : 0) |
        (p.x > p.w ? D3DCLIP_RIGHT : 0) |
        (p.y > p.w ? D3DCLIP_TOP : 0) |
        (p.y < -p.w ? D3DCLIP_BOTTOM : 0) |
        (p.z < 0.0f ? D3DCLIP_FRONT : 0) |
        (p.z > p.w ? D3DCLIP_BACK : 0);
}

// adds what a light of the world gives to a point
static void addLight(const D3DLIGHT9& light, FXMVECTOR position, FXMVECTOR normal, FXMVECTOR viewer, bool highlights, float power, Lighting& sum)
{
    const uint type = light.Type & ~LIGHT_FADING;
    const XMVECTOR beam = XMVector3Normalize(load(light.Direction));

    XMVECTOR direction = -beam;
    float strength = 1.0f;
    if(type != D3DLIGHT_DIRECTIONAL) {
        const XMVECTOR ray = load(light.Position) - position;
        const float distance = XMVectorGetX(XMVector3Length(ray));
        if(distance > light.Range)
            return;

        const float rest = 1.0f - distance / light.Range;
        strength = light.Type & LIGHT_FADING ? light.Attenuation0 + (light.Attenuation1 + light.Attenuation2 * rest) * rest : 1.0f / std::max(light.Attenuation0 + (light.Attenuation1 + light.Attenuation2 * distance) * distance, 1e-6f);
        direction = XMVector3Normalize(ray);
    }

    if(type == D3DLIGHT_SPOT) {
        const float angle = -dot(direction, beam);
        const float inner = std::cos(light.Theta / 2.0f);
        const float outer = std::cos(light.Phi / 2.0f);
        if(angle <= outer)
            return;

        if(angle < inner)
            strength *= std::pow((angle - outer) / (inner - outer), light.Falloff);
    }

    sum.ambient += load(light.Ambient) * strength;
    const float facing = dot(normal, direction);
    if(facing <= 0.0f)
        return;

    sum.diffuse += load(light.Diffuse) * (facing * strength);
    if(!highlights)
        return;

    const float highlight = dot(normal, XMVector3Normalize(direction + viewer));
    if(highlight > 0.0f)
        sum.specular += load(light.Specular) * (std::pow(highlight, power) * strength);
}

// returns how much of the image the fog of the vertices leaves at a point in the space of the camera
static float getFog(const DeviceState& state, FXMVECTOR point)
{
    const float distance = state.render[D3DRS_RANGEFOGENABLE] ? XMVectorGetX(XMVector3Length(point)) : std::abs(XMVectorGetZ(point));
    const float density = distance * state.getFloat(D3DRS_FOGDENSITY);
    switch(state.render[D3DRS_FOGVERTEXMODE]) {
        case D3DFOG_EXP:
            return std::exp(-density);
        case D3DFOG_EXP2:
            return std::exp(-density * density);
        default:
            return (state.getFloat(D3DRS_FOGEND) - distance) / (state.getFloat(D3DRS_FOGEND) - state.getFloat(D3DRS_FOGSTART));
    }
}

void vertexprocessing::processVertices(Device& device, bool lighting, DWORD sourceFvf, const uint8* source, DWORD fvf, uint8* destination, uint count, bool copies, DWORD* clipStatus)
{
    const DeviceState& state = device.getState();
    const auto& render = state.render;
    const VertexDeclaration& from = device.getDeclaration(sourceFvf);
    const VertexDeclaration& to = device.getDeclaration(fvf);
    const uint sourceStride = from.getStride();
    const uint stride = to.getStride();

    const auto* normalElement = from.findElement(D3DDECLUSAGE_NORMAL, 0);
    const auto* diffuseElement = from.findElement(D3DDECLUSAGE_COLOR, 0);
    const auto* specularElement = from.findElement(D3DDECLUSAGE_COLOR, 1);
    const auto* diffuseResult = to.findElement(D3DDECLUSAGE_COLOR, 0);
    const auto* specularResult = to.findElement(D3DDECLUSAGE_COLOR, 1);

    const bool highlights = lighting && render[D3DRS_SPECULARENABLE];
    const bool fog = render[D3DRS_FOGENABLE] && render[D3DRS_FOGVERTEXMODE];
    const size_t positionSize = to.isTransformed() ? sizeof(XMFLOAT4) : sizeof(XMFLOAT3);

    // the coordinates which are copied: their places in both kinds of vertices and their size
    std::vector<std::array<uint, 3>> coordinates;
    for(uint set = 0; copies && set < 8; set++) {
        const auto* in = from.findElement(D3DDECLUSAGE_TEXCOORD, set);
        const auto* out = to.findElement(D3DDECLUSAGE_TEXCOORD, set);
        if(in && out)
            coordinates.push_back({in->Offset, out->Offset, VertexDeclaration::getSize(std::min(in->Type, out->Type))});
    }

    // the lights and the camera are in the world
    const XMMATRIX world = load(state.getTransform(D3DTS_WORLD));
    XMMATRIX rotation = world;
    rotation.r[3] = g_XMIdentityR3;
    const XMMATRIX normals = XMMatrixTranspose(XMMatrixInverse(nullptr, rotation));
    const XMMATRIX view = load(state.getTransform(D3DTS_VIEW));
    const XMMATRIX camera = XMMatrixInverse(nullptr, view);
    const XMMATRIX transform = getWorldViewProjection(state);

    for(uint i = 0; i < count; i++, source += sourceStride, destination += stride) {
        const XMVECTOR position = XMVectorSetW(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(source)), 1.0f);
        const XMVECTOR projected = XMVector4Transform(position, transform);
        const XMFLOAT4 result = project(state.viewport, projected);
        std::memcpy(destination, &result, positionSize);

        if(clipStatus) {
            // the flags for all positions are 12 bits above those for some of them
            const DWORD outside = getOutside(projected);
            *clipStatus = (*clipStatus | outside) & (~D3DSTATUS_CLIPINTERSECTIONALL | outside << 12);
        }

        D3DCOLOR diffuse = diffuseElement ? *reinterpret_cast<const D3DCOLOR*>(source + diffuseElement->Offset) : 0xffffffff;
        D3DCOLOR specular = specularElement ? *reinterpret_cast<const D3DCOLOR*>(source + specularElement->Offset) : highlights ? 0xff000000 : 0;
        const XMVECTOR point = XMVector4Transform(position, world);
        if(lighting && normalElement) {
            const XMVECTOR viewer = render[D3DRS_LOCALVIEWER] ? XMVector3Normalize(camera.r[3] - point) : -XMVector3Normalize(camera.r[2]);
            XMVECTOR normal = XMVector3TransformNormal(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(source + normalElement->Offset)), normals);
            if(render[D3DRS_NORMALIZENORMALS])
                normal = XMVector3Normalize(normal);

            Lighting sum = {loadColor(render[D3DRS_AMBIENT])};
            for(const auto& [index, light] : state.lights) {
                if(light.enabled)
                    addLight(light.desc, point, normal, viewer, highlights, state.material.Power, sum);
            }

            // a color of the vertex can take the place of the one of the material
            const auto pick = [&](D3DRENDERSTATETYPE type, const D3DCOLORVALUE& color) {
                const DWORD choice = render[D3DRS_COLORVERTEX] ? render[type] : D3DMCS_MATERIAL;
                return choice == D3DMCS_COLOR1 && diffuseElement ? loadColor(diffuse) : choice == D3DMCS_COLOR2 && specularElement ? loadColor(specular) : load(color);
            };

            const XMVECTOR base = pick(D3DRS_DIFFUSEMATERIALSOURCE, state.material.Diffuse);
            const XMVECTOR gloss = pick(D3DRS_SPECULARMATERIALSOURCE, state.material.Specular);
            const XMVECTOR lit = pick(D3DRS_EMISSIVEMATERIALSOURCE, state.material.Emissive) + pick(D3DRS_AMBIENTMATERIALSOURCE, state.material.Ambient) * sum.ambient + base * sum.diffuse;

            diffuse = toColor(XMVectorSelect(base, lit, g_XMSelect1110));
            if(highlights)
                specular = toColor(XMVectorSelect(loadColor(specular), gloss * sum.specular, g_XMSelect1110));
        }

        if(fog)
            specular = (specular & 0xffffff) | toColor(XMVectorSetW(XMVectorZero(), getFog(state, XMVector3Transform(point, view))));
        if(diffuseResult && (copies || lighting))
            *reinterpret_cast<D3DCOLOR*>(destination + diffuseResult->Offset) = diffuse;
        if(specularResult && (copies || highlights || fog))
            *reinterpret_cast<D3DCOLOR*>(destination + specularResult->Offset) = specular;

        for(const auto& [in, out, size] : coordinates)
            std::memcpy(destination + out, source + in, size);
    }
}

void vertexprocessing::transformPositions(const DeviceState& state, DWORD count, d3d7::D3DTRANSFORMDATA& data, bool clips)
{
    const XMMATRIX transform = getWorldViewProjection(state);
    data.dwClipIntersection = D3DCLIP_LEFT | D3DCLIP_RIGHT | D3DCLIP_TOP | D3DCLIP_BOTTOM | D3DCLIP_FRONT | D3DCLIP_BACK;
    data.dwClipUnion = 0;
    for(DWORD i = 0; i < count; i++) {
        XMFLOAT4 p;
        const XMVECTOR position = XMVector3Transform(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(static_cast<const uint8*>(data.lpIn) + i * data.dwInSize)), transform);
        XMStoreFloat4(&p, position);

        const DWORD outside = clips ? getOutside(position) : 0;
        data.dwClipIntersection &= outside;
        data.dwClipUnion |= outside;
        if(clips && data.lpHOut)
            data.lpHOut[i] = {outside, {p.x}, {p.y}, {p.z}};

        *reinterpret_cast<XMFLOAT4*>(static_cast<uint8*>(data.lpOut) + i * data.dwOutSize) = project(state.viewport, position);
    }
}
