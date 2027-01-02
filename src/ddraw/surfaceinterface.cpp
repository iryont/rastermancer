/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "surfaceinterface.h"
#include "directdraw.h"

HRESULT TextureInterface::QueryInterface(REFIID id, void** object)
{
    return m_surface->QueryInterface(id, object);
}

ULONG TextureInterface::AddRef()
{
    return m_surface->AddRef();
}

ULONG TextureInterface::Release()
{
    return m_surface->Release();
}

HRESULT TextureInterface::Load(d3d7::IDirect3DTexture* texture)
{
    return m_surface->load(*static_cast<TextureInterface*>(texture)->m_surface.get());
}

HRESULT TextureInterface::Load(d3d7::IDirect3DTexture2* texture)
{
    return m_surface->load(*getSurface(texture));
}

HRESULT TextureInterface::getHandle(DWORD* handle) const
{
    *handle = DirectDraw::toHandle(m_surface.get());
    return D3D_OK;
}

HRESULT GammaInterface::QueryInterface(REFIID id, void** object)
{
    return m_surface->QueryInterface(id, object);
}

ULONG GammaInterface::AddRef()
{
    return m_surface->AddRef();
}

ULONG GammaInterface::Release()
{
    return m_surface->Release();
}

HRESULT GammaInterface::GetGammaRamp(DWORD, DDGAMMARAMP* ramp)
{
    *ramp = m_surface->getDirectDraw().getGammaRamp();
    return DD_OK;
}

HRESULT GammaInterface::SetGammaRamp(DWORD, DDGAMMARAMP* ramp)
{
    m_surface->getDirectDraw().setGammaRamp(*ramp);
    return DD_OK;
}
