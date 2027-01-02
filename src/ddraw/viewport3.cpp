/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "viewport3.h"
#include "device7.h"
#include "directdraw.h"
#include "vertexprocessing.h"
#include <d3d9/pipelinestate.h>

#include <algorithm>

HRESULT Light1::SetLight(d3d7::D3DLIGHT* light)
{
    // the first version has no flags, its lights are always on
    m_desc.dwFlags = D3DLIGHT_ACTIVE;
    std::memcpy(&m_desc, light, std::min<size_t>(light->dwSize, sizeof(m_desc)));
    if(m_viewport)
        m_viewport->changed();

    return D3D_OK;
}

HRESULT Light1::GetLight(d3d7::D3DLIGHT* light)
{
    const DWORD size = light->dwSize;
    std::memcpy(light, &m_desc, std::min<size_t>(size, sizeof(m_desc)));
    light->dwSize = size;
    return D3D_OK;
}

D3DLIGHT9 Light1::toLight9(const D3DMATRIX& world) const
{
    const D3DVECTOR& position = m_desc.dvPosition;

    D3DLIGHT9 light = {
        .Diffuse = m_desc.dcvColor,
        .Position = position,
        .Direction = m_desc.dvDirection,
        .Range = m_desc.dvRange,
        .Falloff = m_desc.dvFalloff,
        .Attenuation0 = m_desc.dvAttenuation0,
        .Attenuation1 = m_desc.dvAttenuation1,
        .Attenuation2 = m_desc.dvAttenuation2,
        .Theta = m_desc.dvTheta,
        .Phi = m_desc.dvPhi,
    };

    if(!(m_desc.dwFlags & D3DLIGHT_NO_SPECULAR))
        light.Specular = m_desc.dcvColor;

    if(m_desc.dltType == d3d7::D3DLIGHT_PARALLELPOINT) {
        // its rays are parallel to the one which hits the origin of the object
        light.Type = D3DLIGHT_DIRECTIONAL;
        light.Direction = {world._41 - position.x, world._42 - position.y, world._43 - position.z};
    } else if(m_desc.dltType == d3d7::D3DLIGHT_DIRECTIONAL)
        light.Type = D3DLIGHT_DIRECTIONAL;
    else
        light.Type = static_cast<D3DLIGHTTYPE>(m_desc.dltType | LIGHT_FADING);

    return light;
}

Material3::~Material3()
{
    m_directDraw->setMaterial(this);
}

HRESULT Material3::QueryInterface(REFIID id, void** object)
{
    if(id == d3d7::IID_IDirect3DMaterial)
        *object = static_cast<d3d7::IDirect3DMaterial*>(this);
    else if(id == d3d7::IID_IDirect3DMaterial2)
        *object = static_cast<d3d7::IDirect3DMaterial2*>(this);
    else
        return ComObject::QueryInterface(id, object);

    AddRef();
    return S_OK;
}

HRESULT Material3::SetMaterial(d3d7::D3DMATERIAL* material)
{
    m_desc = *material;

    // without a power there are no highlights
    D3DMATERIAL9 native = {m_desc.dcvDiffuse, m_desc.dcvAmbient, m_desc.dcvSpecular, m_desc.dcvEmissive, m_desc.dvPower};
    if(!native.Power)
        native.Specular = {};

    m_directDraw->setMaterial(this, &native);
    return D3D_OK;
}

HRESULT Material3::GetMaterial(d3d7::D3DMATERIAL* material)
{
    *material = m_desc;
    return D3D_OK;
}

HRESULT Material3::getHandle(DWORD* handle) const
{
    *handle = DirectDraw::toHandle(this);
    return D3D_OK;
}

Viewport3::~Viewport3()
{
    for(const auto& light : m_lights)
        light->setViewport(nullptr);
}

HRESULT Viewport3::QueryInterface(REFIID id, void** object)
{
    // each version contains the ones before
    return ComObject::QueryInterface(id == d3d7::IID_IDirect3DViewport || id == d3d7::IID_IDirect3DViewport2 ? d3d7::IID_IDirect3DViewport3 : id, object);
}

HRESULT Viewport3::GetViewport(d3d7::D3DVIEWPORT* viewport)
{
    *viewport = {
        .dwSize = viewport->dwSize,
        .dwX = m_desc.dwX,
        .dwY = m_desc.dwY,
        .dwWidth = m_desc.dwWidth,
        .dwHeight = m_desc.dwHeight,
        .dvScaleX = m_desc.dwWidth / m_desc.dvClipWidth,
        .dvScaleY = m_desc.dwHeight / m_desc.dvClipHeight,
        .dvMaxX = m_desc.dvClipWidth / 2.0f,
        .dvMaxY = m_desc.dvClipHeight / 2.0f,
        .dvMinZ = m_desc.dvMinZ,
        .dvMaxZ = m_desc.dvMaxZ,
    };

    return D3D_OK;
}

HRESULT Viewport3::SetViewport(d3d7::D3DVIEWPORT* viewport)
{
    // the scale tells how many pixels a unit has, the center of the volume is always the one of the image
    const float width = viewport->dvScaleX ? viewport->dwWidth / viewport->dvScaleX : 2.0f;
    const float height = viewport->dvScaleY ? viewport->dwHeight / viewport->dvScaleY : 2.0f;

    d3d7::D3DVIEWPORT2 result = {
        .dwSize = sizeof(result),
        .dwX = viewport->dwX,
        .dwY = viewport->dwY,
        .dwWidth = viewport->dwWidth,
        .dwHeight = viewport->dwHeight,
        .dvClipX = -width / 2.0f,
        .dvClipY = height / 2.0f,
        .dvClipWidth = width,
        .dvClipHeight = height,
        .dvMaxZ = 1.0f,
    };

    return SetViewport2(&result);
}

HRESULT Viewport3::GetViewport2(d3d7::D3DVIEWPORT2* viewport)
{
    *viewport = m_desc;
    return D3D_OK;
}

HRESULT Viewport3::SetViewport2(d3d7::D3DVIEWPORT2* viewport)
{
    if(!viewport->dvClipWidth || !viewport->dvClipHeight || viewport->dvMinZ == viewport->dvMaxZ)
        return DDERR_INVALIDPARAMS;

    m_desc = *viewport;
    changed();
    return D3D_OK;
}

HRESULT Viewport3::TransformVertices(DWORD count, d3d7::D3DTRANSFORMDATA* data, DWORD flags, DWORD* offscreen)
{
    if(!m_device)
        return DDERR_INVALIDPARAMS;

    Viewport3* const current = m_device->getCurrentViewport();
    m_device->setCurrentViewport(this);
    vertexprocessing::transformPositions(m_device->getNative().getState(), count, *data, flags & D3DTRANSFORM_CLIPPED);
    m_device->setCurrentViewport(current);
    *offscreen = data->dwClipIntersection;
    return D3D_OK;
}

HRESULT Viewport3::SetBackground(DWORD material)
{
    m_background = material;
    return D3D_OK;
}

HRESULT Viewport3::GetBackground(DWORD* material, BOOL* valid)
{
    const std::lock_guard lock(g_renderer);
    *material = m_background;
    *valid = m_directDraw->findMaterial(m_background) != nullptr;
    return D3D_OK;
}

HRESULT Viewport3::Clear(DWORD count, D3DRECT* areas, DWORD flags)
{
    const std::lock_guard lock(g_renderer);
    const D3DMATERIAL9* material = m_directDraw->findMaterial(m_background);
    const D3DCOLORVALUE color = material ? material->Diffuse : D3DCOLORVALUE();
    const D3DCOLOR background = D3DCOLOR_COLORVALUE(color.r, color.g, color.b, color.a);

    // only this version still clears the target when the depth buffer which it shall clear as well is missing
    const HRESULT result = Clear2(count, areas, flags & (D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER), background, 1.0f, 0);
    return result == D3DERR_ZBUFFER_NOTPRESENT ? Clear2(count, areas, flags & D3DCLEAR_TARGET, background, 1.0f, 0) : result;
}

HRESULT Viewport3::Clear2(DWORD count, D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    const std::lock_guard lock(g_renderer);
    if(!m_device)
        return DDERR_INVALIDPARAMS;

    // unlike a device, a viewport clears nothing when the game passes no areas
    if(!count)
        return D3D_OK;

    Device& native = m_device->getNative();
    const D3DVIEWPORT9 current = native.getState().viewport;
    const D3DVIEWPORT9 own = toViewport9();
    native.SetViewport(&own);
    const HRESULT result = m_device->clear({areas, count}, flags, color, z, stencil);
    native.SetViewport(&current);
    return result;
}

HRESULT Viewport3::AddLight(d3d7::IDirect3DLight* light)
{
    m_lights.push_back(static_cast<Light1*>(light));
    m_lights.back()->setViewport(this);
    changed();
    return D3D_OK;
}

HRESULT Viewport3::DeleteLight(d3d7::IDirect3DLight* light)
{
    static_cast<Light1*>(light)->setViewport(nullptr);
    const size_t count = std::erase_if(m_lights, [&](const ComPtr<Light1>& entry) { return entry.Get() == light; });
    changed();
    return count ? D3D_OK : DDERR_INVALIDPARAMS;
}

HRESULT Viewport3::NextLight(d3d7::IDirect3DLight* light, d3d7::IDirect3DLight** next, DWORD flags)
{
    return viewport3::findNext(m_lights, light, next, flags);
}

void Viewport3::changed()
{
    if(m_device)
        m_device->viewportChanged(*this);
}

D3DMATRIX Viewport3::getClipMatrix() const
{
    const float width = m_desc.dvClipWidth;
    const float height = m_desc.dvClipHeight;
    const float depth = m_desc.dvMaxZ - m_desc.dvMinZ;

    D3DMATRIX matrix = {};
    matrix._11 = 2.0f / width;
    matrix._22 = 2.0f / height;
    matrix._33 = 1.0f / depth;
    matrix._41 = -1.0f - 2.0f * m_desc.dvClipX / width;
    matrix._42 = 1.0f - 2.0f * m_desc.dvClipY / height;
    matrix._43 = -m_desc.dvMinZ / depth;
    matrix._44 = 1.0f;
    return matrix;
}
