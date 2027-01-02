/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef TEXTURE_H
#define TEXTURE_H

#include "devicechild.h"
#include "pixels.h"

// a level of a texture or an image of its own, the levels share the references of their texture
class Surface : public Resource<IDirect3DSurface9>
{
public:
    Surface(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels, uint part, Usable* container = nullptr);

    ULONG __stdcall AddRef() override { return m_container ? m_container->getUnknown()->AddRef() : Resource::AddRef(); }
    ULONG __stdcall Release() override { return m_container ? m_container->getUnknown()->Release() : Resource::Release(); }
    void keep() override { m_container ? m_container->keep() : Resource::keep(); }
    void drop() override { m_container ? m_container->drop() : Resource::drop(); }
    D3DRESOURCETYPE __stdcall GetType() override { return D3DRTYPE_SURFACE; }
    HRESULT __stdcall GetContainer(REFIID id, void** container) override { return m_owner->QueryInterface(id, container); }
    HRESULT __stdcall GetDesc(D3DSURFACE_DESC* desc) override;
    HRESULT __stdcall LockRect(D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override;
    HRESULT __stdcall UnlockRect() override;
    HRESULT __stdcall GetDC(HDC* context) override;
    HRESULT __stdcall ReleaseDC(HDC context) override;

    // returns an area for a quad, the whole surface when the game does not pass one
    float4 getArea(const RECT* area = nullptr) const;

    // exchanges the images of two surfaces which are no textures
    void swapPixels(Surface& other) { std::swap(m_pixels, other.m_pixels); }
    // sets what the game gets as the container
    void setOwner(IUnknown* owner) { m_owner = owner; }
    // returns the whole surface when the game does not pass an area of it
    D3DBOX getBox(const RECT* area = nullptr) const { return area ? D3DBOX(area->left, area->top, area->right, area->bottom, 0, 1) : m_pixels->getBox(m_part); }
    Pixels& getPixels() const { return *m_pixels; }
    const std::shared_ptr<Pixels>& getSharedPixels() const { return m_pixels; }
    uint getPart() const { return m_part; }

private:
    std::shared_ptr<Pixels> m_pixels;
    uint m_part;
    Usable* m_container; // the texture of a level
    IUnknown* m_owner; // the texture, the swap chain or the device
    bool m_locked = false;
    std::optional<D3DBOX> m_changedBox; // while it is locked, empty when the game only reads
    HDC m_context = nullptr;
    HANDLE m_bitmap = nullptr;
};

class Volume final : public IDirect3DVolume9, public Wrappable
{
public:
    Volume(Pixels& pixels, uint part, IDirect3DVolumeTexture9* texture) : m_pixels(pixels), m_part(part), m_texture(texture) { }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;
    ULONG __stdcall AddRef() override { return m_texture->AddRef(); }
    ULONG __stdcall Release() override { return m_texture->Release(); }
    HRESULT __stdcall GetDevice(IDirect3DDevice9** device) override { return m_texture->GetDevice(device); }
    HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD flags) override { return m_texture->SetPrivateData(id, data, size, flags); }
    HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) override { return m_texture->GetPrivateData(id, data, size); }
    HRESULT __stdcall FreePrivateData(REFGUID id) override { return m_texture->FreePrivateData(id); }
    HRESULT __stdcall GetContainer(REFIID id, void** container) override { return m_texture->QueryInterface(id, container); }
    HRESULT __stdcall GetDesc(D3DVOLUME_DESC* desc) override;
    HRESULT __stdcall LockBox(D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) override;
    HRESULT __stdcall UnlockBox() override;

private:
    Pixels& m_pixels;
    uint m_part;
    IDirect3DVolumeTexture9* m_texture;
    std::optional<D3DBOX> m_changedBox; // while it is locked, empty when the game only reads
};

// what the three kinds of textures have in common
template<typename Interface>
class BaseTexture : public Resource<Interface>
{
public:
    BaseTexture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels) : Resource<Interface>(device), m_pixels(pixels) { }

    D3DRESOURCETYPE __stdcall GetType() override { return m_pixels->getDesc().type; }
    // a game which leaves the smaller levels to the device only sees the largest one
    DWORD __stdcall GetLevelCount() override { return m_pixels->getDesc().usage & D3DUSAGE_AUTOGENMIPMAP ? 1 : m_pixels->getDesc().levels; }
    DWORD __stdcall SetLOD(DWORD level) override {
        const DWORD last = std::exchange(m_lod, m_pixels->getDesc().pool == D3DPOOL_MANAGED ? std::min<DWORD>(level, GetLevelCount() - 1) : 0);
        if(m_lod != last)
            devicechild::invalidateDevices();

        return last;
    }
    DWORD __stdcall GetLOD() override { return m_lod; }
    HRESULT __stdcall SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) override { return D3D_OK; }
    D3DTEXTUREFILTERTYPE __stdcall GetAutoGenFilterType() override { return D3DTEXF_LINEAR; }
    void __stdcall GenerateMipSubLevels() override { }

    Pixels& getPixels() const { return *m_pixels; }

protected:
    bool isInterface(REFIID id) const override { return id == __uuidof(IDirect3DBaseTexture9) || Resource<Interface>::isInterface(id); }

    std::shared_ptr<Pixels> m_pixels;
    DWORD m_lod = 0;
};

class Texture : public BaseTexture<IDirect3DTexture9>
{
public:
    Texture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels);

    HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) override { return level < GetLevelCount() ? m_surfaces[level]->GetDesc(desc) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) override;
    HRESULT __stdcall LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override { return level < GetLevelCount() ? m_surfaces[level]->LockRect(locked, area, flags) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall UnlockRect(UINT level) override { return level < GetLevelCount() ? m_surfaces[level]->UnlockRect() : D3DERR_INVALIDCALL; }
    HRESULT __stdcall AddDirtyRect(const RECT*) override { return D3D_OK; }

private:
    std::vector<std::unique_ptr<Surface>> m_surfaces;
};

class CubeTexture : public BaseTexture<IDirect3DCubeTexture9>
{
public:
    CubeTexture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels);

    HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) override { return level < GetLevelCount() ? m_surfaces[level]->GetDesc(desc) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** surface) override;
    HRESULT __stdcall LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) override { return level < GetLevelCount() ? getSurface(face, level).LockRect(locked, area, flags) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall UnlockRect(D3DCUBEMAP_FACES face, UINT level) override { return level < GetLevelCount() ? getSurface(face, level).UnlockRect() : D3DERR_INVALIDCALL; }
    HRESULT __stdcall AddDirtyRect(D3DCUBEMAP_FACES, const RECT*) override { return D3D_OK; }

private:
    Surface& getSurface(D3DCUBEMAP_FACES face, UINT level) const { return *m_surfaces[face * m_pixels->getDesc().levels + level]; }

    std::vector<std::unique_ptr<Surface>> m_surfaces;
};

class VolumeTexture : public BaseTexture<IDirect3DVolumeTexture9>
{
public:
    VolumeTexture(IDirect3DDevice9* device, const std::shared_ptr<Pixels>& pixels);

    HRESULT __stdcall GetLevelDesc(UINT level, D3DVOLUME_DESC* desc) override { return level < GetLevelCount() ? m_volumes[level]->GetDesc(desc) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall GetVolumeLevel(UINT level, IDirect3DVolume9** volume) override;
    HRESULT __stdcall LockBox(UINT level, D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) override { return level < GetLevelCount() ? m_volumes[level]->LockBox(locked, area, flags) : D3DERR_INVALIDCALL; }
    HRESULT __stdcall UnlockBox(UINT level) override { return level < GetLevelCount() ? m_volumes[level]->UnlockBox() : D3DERR_INVALIDCALL; }
    HRESULT __stdcall AddDirtyBox(const D3DBOX*) override { return D3D_OK; }

private:
    std::vector<std::unique_ptr<Volume>> m_volumes;
};

namespace texture
{
    // return what the device needs of a texture of any kind
    Pixels& getPixels(IDirect3DBaseTexture9* texture);
    Usable* getUsable(IDirect3DBaseTexture9* texture);
}

#endif
