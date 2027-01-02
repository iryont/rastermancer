/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "texture.h"

#include <winternl.h> // the next header needs its types
#include <d3dkmthk.h>

Surface::Surface(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels, uint part, Usable* container) : Resource(device), m_pixels(pixels), m_part(part), m_container(container), m_owner(container ? container->getUnknown() : device)
{
    // the texture already holds a reference to the device
    if(container)
        device->Release();
}

HRESULT Surface::GetDesc(D3DSURFACE_DESC* desc)
{
    const D3DBOX box = getBox();
    const PixelsDesc& pixels = m_pixels->getDesc();
    *desc = {pixels.format, D3DRTYPE_SURFACE, pixels.usage, pixels.pool, pixels.multisampling, 0, box.Right, box.Bottom};
    return D3D_OK;
}

HRESULT Surface::LockRect(D3DLOCKED_RECT* locked, const RECT* area, DWORD flags)
{
    const std::lock_guard lock(g_renderer);

    // a negative edge is a very large one here
    const D3DBOX whole = getBox();
    const D3DBOX box = getBox(area);
    if(m_locked || box.Left >= box.Right || box.Top >= box.Bottom || box.Right > whole.Right || box.Bottom > whole.Bottom)
        return D3DERR_INVALIDCALL;

    // a game which only writes a part again still needs the rest of the old image
    const bool discards = flags & D3DLOCK_DISCARD && box.Right - box.Left == whole.Right && box.Bottom - box.Top == whole.Bottom;
    *locked = {static_cast<INT>(m_pixels->getPitch(m_part)), m_pixels->getMemory(m_part, discards) + m_pixels->getOffset(m_part, box)};
    m_changedBox = flags & D3DLOCK_READONLY ? std::nullopt : std::optional(box);
    if(m_changedBox)
        m_pixels->setChanged(m_part, box);

    m_locked = true;
    return D3D_OK;
}

HRESULT Surface::UnlockRect()
{
    const std::lock_guard lock(g_renderer);
    if(!std::exchange(m_locked, false))
        return D3DERR_INVALIDCALL;

    // another thread can have drawn the image while it was not finished
    if(m_changedBox)
        m_pixels->setChanged(m_part, *m_changedBox);

    return D3D_OK;
}

HRESULT Surface::GetDC(HDC* context)
{
    D3DLOCKED_RECT locked;
    const HRESULT result = LockRect(&locked, nullptr, 0);
    if(FAILED(result))
        return result;

    const D3DBOX box = getBox();
    const HDC compatible = CreateCompatibleDC(nullptr);
    std::array<PALETTEENTRY, 256> palette;
    std::ranges::transform(m_pixels->getPalette(), palette.begin(), [](uint32 color) { return PALETTEENTRY(color >> 16 & 0xff, color >> 8 & 0xff, color & 0xff); });

    D3DKMT_CREATEDCFROMMEMORY desc = {
        .pMemory = locked.pBits,
        .Format = static_cast<D3DDDIFORMAT>(m_pixels->getDesc().format),
        .Width = box.Right,
        .Height = box.Bottom,
        .Pitch = static_cast<UINT>(locked.Pitch),
        .hDeviceDc = compatible,
        .pColorTable = palette.data(),
    };

    const NTSTATUS status = D3DKMTCreateDCFromMemory(&desc);
    DeleteDC(compatible);
    if(status < 0) {
        UnlockRect();
        return D3DERR_INVALIDCALL;
    }

    m_bitmap = desc.hBitmap;
    *context = m_context = desc.hDc;
    return D3D_OK;
}

HRESULT Surface::ReleaseDC(HDC context)
{
    if(!m_context || context != m_context)
        return D3DERR_INVALIDCALL;

    const D3DKMT_DESTROYDCFROMMEMORY desc = {m_context, m_bitmap};
    D3DKMTDestroyDCFromMemory(&desc);
    m_context = nullptr;
    return UnlockRect();
}

float4 Surface::getArea(const RECT* area) const
{
    if(!area)
        return WHOLE_IMAGE;

    const D3DBOX whole = getBox();
    const float width = static_cast<float>(whole.Right);
    const float height = static_cast<float>(whole.Bottom);
    return {area->left / width, area->top / height, area->right / width, area->bottom / height};
}

HRESULT Volume::QueryInterface(REFIID id, void** object)
{
    *object = id == __uuidof(IDirect3DVolume9) || id == __uuidof(IUnknown) ? this : nullptr;
    if(!*object)
        return E_NOINTERFACE;

    AddRef();
    return S_OK;
}

HRESULT Volume::GetDesc(D3DVOLUME_DESC* desc)
{
    const D3DBOX box = m_pixels.getBox(m_part);
    *desc = {m_pixels.getDesc().format, D3DRTYPE_VOLUME, m_pixels.getDesc().usage, m_pixels.getDesc().pool, box.Right, box.Bottom, box.Back};
    return D3D_OK;
}

HRESULT Volume::LockBox(D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags)
{
    const std::lock_guard lock(g_renderer);
    const D3DBOX box = area ? *area : m_pixels.getBox(m_part);

    *locked = {
        .RowPitch = static_cast<INT>(m_pixels.getPitch(m_part)),
        .SlicePitch = static_cast<INT>(m_pixels.getSlicePitch(m_part)),
        .pBits = m_pixels.getMemory(m_part, flags & D3DLOCK_DISCARD) + m_pixels.getOffset(m_part, box),
    };

    m_changedBox = flags & D3DLOCK_READONLY ? std::nullopt : std::optional(box);
    if(m_changedBox)
        m_pixels.setChanged(m_part, box);

    return D3D_OK;
}

HRESULT Volume::UnlockBox()
{
    const std::lock_guard lock(g_renderer);

    // another thread can have drawn the image while it was not finished
    if(m_changedBox)
        m_pixels.setChanged(m_part, *m_changedBox);

    return D3D_OK;
}

Texture::Texture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels) : BaseTexture(device, pixels)
{
    for(uint part = 0; part < m_pixels->getPartCount(); part++)
        m_surfaces.push_back(std::make_unique<Surface>(device, m_pixels, part, this));
}

HRESULT Texture::GetSurfaceLevel(UINT level, IDirect3DSurface9** surface)
{
    if(level >= GetLevelCount())
        return D3DERR_INVALIDCALL;

    *surface = m_surfaces[level].get();
    AddRef();
    return D3D_OK;
}

CubeTexture::CubeTexture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels) : BaseTexture(device, pixels)
{
    for(uint part = 0; part < m_pixels->getPartCount(); part++)
        m_surfaces.push_back(std::make_unique<Surface>(device, m_pixels, part, this));
}

HRESULT CubeTexture::GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** surface)
{
    if(level >= GetLevelCount())
        return D3DERR_INVALIDCALL;

    *surface = &getSurface(face, level);
    AddRef();
    return D3D_OK;
}

VolumeTexture::VolumeTexture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels) : BaseTexture(device, pixels)
{
    for(uint part = 0; part < m_pixels->getPartCount(); part++)
        m_volumes.push_back(std::make_unique<Volume>(*m_pixels, part, this));
}

HRESULT VolumeTexture::GetVolumeLevel(UINT level, IDirect3DVolume9** volume)
{
    if(level >= GetLevelCount())
        return D3DERR_INVALIDCALL;

    *volume = m_volumes[level].get();
    AddRef();
    return D3D_OK;
}

// calls a function with the class of a texture
template<typename F>
static decltype(auto) withTexture(IDirect3DBaseTexture9* texture, const F& function)
{
    switch(texture->GetType()) {
        case D3DRTYPE_CUBETEXTURE:
            return function(static_cast<CubeTexture*>(texture));
        case D3DRTYPE_VOLUMETEXTURE:
            return function(static_cast<VolumeTexture*>(texture));
        default:
            return function(static_cast<Texture*>(texture));
    }
}

Pixels& texture::getPixels(IDirect3DBaseTexture9* texture)
{
    return withTexture(texture, [](auto* object) -> Pixels& { return object->getPixels(); });
}

Usable* texture::getUsable(IDirect3DBaseTexture9* texture)
{
    return texture ? withTexture(texture, [](auto* object) -> Usable* { return object; }) : nullptr;
}
