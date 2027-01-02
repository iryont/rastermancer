/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef RESOURCE8_H
#define RESOURCE8_H

#include "wrapper8.h"
#include <d3d9/buffer.h>
#include <d3d9/texture.h>

// all objects of Direct3D 8 pass their calls on to those of Direct3D 9

namespace resource8
{
    IDirect3DDevice8* wrapDevice(IDirect3DDevice9* device);
    IDirect3DBaseTexture8* wrapTexture(IDirect3DBaseTexture9* texture);
    IDirect3DBaseTexture9* unwrapTexture(IDirect3DBaseTexture8* texture);
}

template<typename Interface, typename Native, typename NativeInterface>
class Child8 : public Wrapper8<Interface, Native, NativeInterface>
{
public:
    using Wrapper8<Interface, Native, NativeInterface>::Wrapper8;

    HRESULT __stdcall GetDevice(IDirect3DDevice8** device) override {
        IDirect3DDevice9* native = nullptr;
        const HRESULT result = m_native->GetDevice(&native);
        *device = resource8::wrapDevice(native);
        return result;
    }
    HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD flags) override { return m_native->SetPrivateData(id, data, size, flags); }
    HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) override { return m_native->GetPrivateData(id, data, size); }
    HRESULT __stdcall FreePrivateData(REFGUID id) override { return m_native->FreePrivateData(id); }

protected:
    using Wrapper8<Interface, Native, NativeInterface>::m_native;
};

template<typename Interface, typename Native, typename NativeInterface>
class Resource8 : public Child8<Interface, Native, NativeInterface>
{
public:
    using Child8<Interface, Native, NativeInterface>::Child8;

    DWORD __stdcall SetPriority(DWORD priority) override { return m_native->SetPriority(priority); }
    DWORD __stdcall GetPriority() override { return m_native->GetPriority(); }
    void __stdcall PreLoad() override { m_native->PreLoad(); }
    D3DRESOURCETYPE __stdcall GetType() override { return m_native->GetType(); }

protected:
    using Child8<Interface, Native, NativeInterface>::m_native;

    bool isInterface(REFIID id) const override { return id == __uuidof(IDirect3DResource8) || Child8<Interface, Native, NativeInterface>::isInterface(id); }
};

template<typename Interface, typename Native, typename NativeInterface>
class BaseTexture8 : public Resource8<Interface, Native, NativeInterface>
{
public:
    using Resource8<Interface, Native, NativeInterface>::Resource8;

    DWORD __stdcall SetLOD(DWORD level) override { return m_native->SetLOD(level); }
    DWORD __stdcall GetLOD() override { return m_native->GetLOD(); }
    DWORD __stdcall GetLevelCount() override { return m_native->GetLevelCount(); }

protected:
    using Resource8<Interface, Native, NativeInterface>::m_native;

    bool isInterface(REFIID id) const override { return id == __uuidof(IDirect3DBaseTexture8) || Resource8<Interface, Native, NativeInterface>::isInterface(id); }
};

class Surface8 : public Child8<IDirect3DSurface8, Surface, IDirect3DSurface9>
{
public:
    using Child8::Child8;

    HRESULT __stdcall GetContainer(REFIID id, void** container) override;
    HRESULT __stdcall GetDesc(D3DSURFACE_DESC8* desc) override;
    HRESULT __stdcall LockRect(D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override { return m_native->LockRect(locked, area, flags); }
    HRESULT __stdcall UnlockRect() override { return m_native->UnlockRect(); }
};

class Volume8 : public Child8<IDirect3DVolume8, Volume, IDirect3DVolume9>
{
public:
    using Child8::Child8;

    HRESULT __stdcall GetContainer(REFIID id, void** container) override;
    HRESULT __stdcall GetDesc(D3DVOLUME_DESC8* desc) override;
    HRESULT __stdcall LockBox(D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) override { return m_native->LockBox(locked, area, flags); }
    HRESULT __stdcall UnlockBox() override { return m_native->UnlockBox(); }
};

class Texture8 : public BaseTexture8<IDirect3DTexture8, Texture, IDirect3DTexture9>
{
public:
    using BaseTexture8::BaseTexture8;

    HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) override;
    HRESULT __stdcall GetSurfaceLevel(UINT level, IDirect3DSurface8** surface) override { return m_native->GetSurfaceLevel(level, Wrapped<Surface8>(surface)); }
    HRESULT __stdcall LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override { return m_native->LockRect(level, locked, area, flags); }
    HRESULT __stdcall UnlockRect(UINT level) override { return m_native->UnlockRect(level); }
    HRESULT __stdcall AddDirtyRect(const RECT* area) override { return m_native->AddDirtyRect(area); }
};

class CubeTexture8 : public BaseTexture8<IDirect3DCubeTexture8, CubeTexture, IDirect3DCubeTexture9>
{
public:
    using BaseTexture8::BaseTexture8;

    HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) override;
    HRESULT __stdcall GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface8** surface) override { return m_native->GetCubeMapSurface(face, level, Wrapped<Surface8>(surface)); }
    HRESULT __stdcall LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override { return m_native->LockRect(face, level, locked, area, flags); }
    HRESULT __stdcall UnlockRect(D3DCUBEMAP_FACES face, UINT level) override { return m_native->UnlockRect(face, level); }
    HRESULT __stdcall AddDirtyRect(D3DCUBEMAP_FACES face, const RECT* area) override { return m_native->AddDirtyRect(face, area); }
};

class VolumeTexture8 : public BaseTexture8<IDirect3DVolumeTexture8, VolumeTexture, IDirect3DVolumeTexture9>
{
public:
    using BaseTexture8::BaseTexture8;

    HRESULT __stdcall GetLevelDesc(UINT level, D3DVOLUME_DESC8* desc) override;
    HRESULT __stdcall GetVolumeLevel(UINT level, IDirect3DVolume8** volume) override { return m_native->GetVolumeLevel(level, Wrapped<Volume8>(volume)); }
    HRESULT __stdcall LockBox(UINT level, D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) override { return m_native->LockBox(level, locked, area, flags); }
    HRESULT __stdcall UnlockBox(UINT level) override { return m_native->UnlockBox(level); }
    HRESULT __stdcall AddDirtyBox(const D3DBOX* area) override { return m_native->AddDirtyBox(area); }
};

// vertices and indices have the same functions, which only differ in their description
template<typename Interface, typename Native, typename NativeInterface, typename Desc>
class Buffer8 : public Resource8<Interface, Native, NativeInterface>
{
public:
    using Resource8<Interface, Native, NativeInterface>::Resource8;

    HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) override { return m_native->Lock(offset, size, reinterpret_cast<void**>(data), flags); }
    HRESULT __stdcall Unlock() override { return m_native->Unlock(); }
    HRESULT __stdcall GetDesc(Desc* desc) override { return m_native->GetDesc(desc); }

protected:
    using Resource8<Interface, Native, NativeInterface>::m_native;
};

typedef Buffer8<IDirect3DVertexBuffer8, VertexBuffer, IDirect3DVertexBuffer9, D3DVERTEXBUFFER_DESC> VertexBuffer8;
typedef Buffer8<IDirect3DIndexBuffer8, IndexBuffer, IDirect3DIndexBuffer9, D3DINDEXBUFFER_DESC> IndexBuffer8;

#endif
