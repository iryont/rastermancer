/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "resource8.h"
#include "device8.h"

// returns the number of bytes which an image takes
static uint getSize(D3DFORMAT name, uint width, uint height)
{
    const Format* format = format::find(name);
    return format->getPitch(width) * format->getBlockCount(height);
}

static D3DSURFACE_DESC8 toDesc8(const D3DSURFACE_DESC& desc)
{
    return {desc.Format, desc.Type, desc.Usage, desc.Pool, getSize(desc.Format, desc.Width, desc.Height), desc.MultiSampleType, desc.Width, desc.Height};
}

static D3DVOLUME_DESC8 toDesc8(const D3DVOLUME_DESC& desc)
{
    return {desc.Format, desc.Type, desc.Usage, desc.Pool, getSize(desc.Format, desc.Width, desc.Height) * desc.Depth, desc.Width, desc.Height, desc.Depth};
}

IDirect3DDevice8* resource8::wrapDevice(IDirect3DDevice9* device)
{
    return wrapper8::wrap<Device8>(device);
}

IDirect3DBaseTexture8* resource8::wrapTexture(IDirect3DBaseTexture9* texture)
{
    if(!texture)
        return nullptr;

    switch(texture->GetType()) {
        case D3DRTYPE_CUBETEXTURE:
            return wrapper8::wrap<CubeTexture8>(static_cast<IDirect3DCubeTexture9*>(texture));
        case D3DRTYPE_VOLUMETEXTURE:
            return wrapper8::wrap<VolumeTexture8>(static_cast<IDirect3DVolumeTexture9*>(texture));
        default:
            return wrapper8::wrap<Texture8>(static_cast<IDirect3DTexture9*>(texture));
    }
}

IDirect3DBaseTexture9* resource8::unwrapTexture(IDirect3DBaseTexture8* texture)
{
    if(!texture)
        return nullptr;

    switch(texture->GetType()) {
        case D3DRTYPE_CUBETEXTURE:
            return wrapper8::unwrap<CubeTexture8>(texture);
        case D3DRTYPE_VOLUMETEXTURE:
            return wrapper8::unwrap<VolumeTexture8>(texture);
        default:
            return wrapper8::unwrap<Texture8>(texture);
    }
}

HRESULT Surface8::GetContainer(REFIID id, void** container)
{
    ComPtr<IDirect3DBaseTexture9> texture;
    if(SUCCEEDED(m_native->GetContainer(IID_PPV_ARGS(&texture))))
        return resource8::wrapTexture(texture.Get())->QueryInterface(id, container);

    // a surface of its own belongs to the device
    ComPtr<IDirect3DDevice8> device;
    GetDevice(&device);
    return device->QueryInterface(id, container);
}

HRESULT Surface8::GetDesc(D3DSURFACE_DESC8* desc)
{
    D3DSURFACE_DESC native;
    m_native->GetDesc(&native);
    *desc = toDesc8(native);
    return D3D_OK;
}

HRESULT Volume8::GetContainer(REFIID id, void** container)
{
    ComPtr<IDirect3DBaseTexture9> texture;
    m_native->GetContainer(IID_PPV_ARGS(&texture));
    return resource8::wrapTexture(texture.Get())->QueryInterface(id, container);
}

HRESULT Volume8::GetDesc(D3DVOLUME_DESC8* desc)
{
    D3DVOLUME_DESC native;
    m_native->GetDesc(&native);
    *desc = toDesc8(native);
    return D3D_OK;
}

HRESULT Texture8::GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc)
{
    D3DSURFACE_DESC native;
    const HRESULT result = m_native->GetLevelDesc(level, &native);
    if(SUCCEEDED(result))
        *desc = toDesc8(native);

    return result;
}

HRESULT CubeTexture8::GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc)
{
    D3DSURFACE_DESC native;
    const HRESULT result = m_native->GetLevelDesc(level, &native);
    if(SUCCEEDED(result))
        *desc = toDesc8(native);

    return result;
}

HRESULT VolumeTexture8::GetLevelDesc(UINT level, D3DVOLUME_DESC8* desc)
{
    D3DVOLUME_DESC native;
    const HRESULT result = m_native->GetLevelDesc(level, &native);
    if(SUCCEEDED(result))
        *desc = toDesc8(native);

    return result;
}
