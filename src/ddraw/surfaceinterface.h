/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SURFACEINTERFACE_H
#define SURFACEINTERFACE_H

#include "direct3d7.h"
#include "exclusive.h"

#include <cstring>
#include <type_traits>
#include <vector>

class Surface7;

// types which differ between the versions of the interface
struct SurfaceTypes1
{
    typedef Surface7 Surface; // the same for all, but the template below needs it before it is defined
    typedef IDirectDrawSurface Interface;
    typedef DDSURFACEDESC Desc;
    typedef DDSCAPS Caps;
    typedef LPDDENUMSURFACESCALLBACK Callback;
    typedef SurfaceTypes1 CallbackTypes;
    typedef void LockedArea;
    static constexpr const IID& ID = IID_IDirectDrawSurface;
    static constexpr const IID& DIRECTDRAW_ID = IID_IDirectDraw;
};

struct SurfaceTypes2 : SurfaceTypes1
{
    typedef IDirectDrawSurface2 Interface;
    static constexpr const IID& ID = IID_IDirectDrawSurface2;
};

struct SurfaceTypes3 : SurfaceTypes1
{
    typedef IDirectDrawSurface3 Interface;
    static constexpr const IID& ID = IID_IDirectDrawSurface3;
};

struct SurfaceTypes4 : SurfaceTypes1
{
    typedef IDirectDrawSurface4 Interface;
    typedef DDSURFACEDESC2 Desc;
    typedef DDSCAPS2 Caps;
    typedef LPDDENUMSURFACESCALLBACK2 Callback;
    typedef SurfaceTypes4 CallbackTypes;
    typedef RECT LockedArea;
    static constexpr const IID& ID = IID_IDirectDrawSurface4;
    static constexpr const IID& DIRECTDRAW_ID = IID_IDirectDraw4;
};

struct SurfaceTypes7 : SurfaceTypes4
{
    typedef IDirectDrawSurface7 Interface;
    typedef LPDDENUMSURFACESCALLBACK7 Callback;
    typedef SurfaceTypes7 CallbackTypes;
    static constexpr const IID& ID = IID_IDirectDrawSurface7;
    static constexpr const IID& DIRECTDRAW_ID = IID_IDirectDraw7;
};

// one version of the interface to a surface, it has the methods of the newest version and older ones ignore the rest
template<typename Types>
class SurfaceInterface : public Types::Interface
{
public:
    typedef typename Types::Surface Surface;
    typedef typename Types::Interface Interface;
    typedef typename Types::Desc Desc;
    typedef typename Types::Caps Caps;
    static constexpr const IID& ID = Types::ID;

    SurfaceInterface(Surface& surface) : m_surface(surface) { }

    // returns the surface behind an interface which the game passes
    static Surface* getSurface(Interface* other) { return other ? static_cast<SurfaceInterface*>(other)->m_surface.get() : nullptr; }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) { return m_surface->QueryInterface(id, object); }
    ULONG __stdcall AddRef() { return m_surface->AddRef(); }
    ULONG __stdcall Release() { return m_surface->Release(); }

    HRESULT __stdcall AddAttachedSurface(Interface* other) { return m_surface->attach(getSurface(other)); }
    HRESULT __stdcall DeleteAttachedSurface(DWORD, Interface* other) { return m_surface->detach(getSurface(other)); }
    HRESULT __stdcall GetAttachedSurface(Caps* caps, Interface** other) {
        // only the last version looks at more than the first field, some games for version 4 leave the others uninitialized
        DDSCAPS2 wanted = {caps->dwCaps};
        if constexpr(std::is_same_v<Types, SurfaceTypes7>)
            wanted = *caps;

        Surface* surface = m_surface->findAttached(wanted);
        *other = surface ? surface->template getInterface<Types>() : nullptr;
        if(!surface)
            return DDERR_NOTFOUND;

        surface->AddRef();
        return DD_OK;
    }
    HRESULT __stdcall EnumAttachedSurfaces(void* context, typename Types::Callback callback) {
        // the lock lasts until the copy of the list is gone, because its last reference can destroy a surface
        const std::lock_guard lock(g_renderer);

        // the game can change the list and release surfaces in the meantime
        const std::vector<ComPtr<Surface>> attached = m_surface->getAttached();
        for(const auto& surface : attached) {
            Desc desc = {sizeof(Desc)};
            surface->getDesc(reinterpret_cast<DDSURFACEDESC2*>(&desc));
            surface->AddRef();
            if(callback(surface->template getInterface<typename Types::CallbackTypes>(), &desc, context) == DDENUMRET_CANCEL)
                break;
        }

        return DD_OK;
    }

    HRESULT __stdcall Blt(RECT* area, Interface* source, RECT* sourceArea, DWORD flags, DDBLTFX* effects) { return m_surface->blt(area, getSurface(source), sourceArea, flags, effects); }
    HRESULT __stdcall BltFast(DWORD x, DWORD y, Interface* source, RECT* sourceArea, DWORD flags) { return m_surface->bltFast(x, y, getSurface(source), sourceArea, flags); }
    HRESULT __stdcall BltBatch(DDBLTBATCH*, DWORD, DWORD) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall Flip(Interface* target, DWORD flags) { return m_surface->flip(getSurface(target), flags); }
    HRESULT __stdcall GetBltStatus(DWORD) { return DD_OK; }
    HRESULT __stdcall GetFlipStatus(DWORD) { return DD_OK; }

    HRESULT __stdcall Lock(RECT* area, Desc* desc, DWORD flags, HANDLE) { return m_surface->lock(area, reinterpret_cast<DDSURFACEDESC2*>(desc), flags); }
    HRESULT __stdcall Unlock(typename Types::LockedArea*) { return m_surface->unlock(); }
    HRESULT __stdcall GetDC(HDC* context) { return m_surface->getContext(context); }
    HRESULT __stdcall ReleaseDC(HDC context) { return m_surface->releaseContext(context); }
    HRESULT __stdcall PageLock(DWORD) { return DD_OK; }
    HRESULT __stdcall PageUnlock(DWORD) { return DD_OK; }
    HRESULT __stdcall IsLost() { return DD_OK; }
    HRESULT __stdcall Restore() { return DD_OK; }

    HRESULT __stdcall Initialize(IDirectDraw*, Desc*) { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall GetSurfaceDesc(Desc* desc) { return m_surface->getDesc(reinterpret_cast<DDSURFACEDESC2*>(desc)); }
    HRESULT __stdcall SetSurfaceDesc(Desc* desc, DWORD) { return m_surface->setMemory(reinterpret_cast<const DDSURFACEDESC2*>(desc)); }
    HRESULT __stdcall GetCaps(Caps* caps) {
        std::memcpy(caps, &m_surface->getDesc().ddsCaps, sizeof(Caps));
        return DD_OK;
    }
    HRESULT __stdcall GetPixelFormat(DDPIXELFORMAT* format) {
        *format = m_surface->getDesc().ddpfPixelFormat;
        return DD_OK;
    }
    HRESULT __stdcall GetColorKey(DWORD flags, DDCOLORKEY* key) { return m_surface->getColorKey(flags, key); }
    HRESULT __stdcall SetColorKey(DWORD flags, DDCOLORKEY* key) { return m_surface->setColorKey(flags, key); }
    HRESULT __stdcall GetClipper(IDirectDrawClipper** clipper) { return m_surface->getClipper(clipper); }
    HRESULT __stdcall SetClipper(IDirectDrawClipper* clipper) { return m_surface->setClipper(clipper); }
    HRESULT __stdcall GetPalette(IDirectDrawPalette** palette) { return m_surface->getPalette(palette); }
    HRESULT __stdcall SetPalette(IDirectDrawPalette* palette) { return m_surface->setPalette(palette); }
    HRESULT __stdcall GetDDInterface(void** directDraw) { return m_surface->getDirectDraw().QueryInterface(Types::DIRECTDRAW_ID, directDraw); }

    HRESULT __stdcall AddOverlayDirtyRect(RECT*) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall EnumOverlayZOrders(DWORD, void*, typename Types::Callback) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetOverlayPosition(LONG*, LONG*) { return DDERR_NOTAOVERLAYSURFACE; }
    HRESULT __stdcall SetOverlayPosition(LONG, LONG) { return DDERR_NOTAOVERLAYSURFACE; }
    HRESULT __stdcall UpdateOverlay(RECT*, Interface*, RECT*, DWORD, DDOVERLAYFX*) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall UpdateOverlayDisplay(DWORD) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall UpdateOverlayZOrder(DWORD, Interface*) { return DDERR_NOTAOVERLAYSURFACE; }

    HRESULT __stdcall SetPrivateData(REFGUID, void*, DWORD, DWORD) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetPrivateData(REFGUID, void*, DWORD*) { return DDERR_NOTFOUND; }
    HRESULT __stdcall FreePrivateData(REFGUID) { return DDERR_NOTFOUND; }
    HRESULT __stdcall GetUniquenessValue(DWORD* value) {
        // zero tells that the surface does not keep track of its changes
        *value = 0;
        return DD_OK;
    }
    HRESULT __stdcall ChangeUniquenessValue() { return DD_OK; }
    HRESULT __stdcall SetPriority(DWORD) { return DD_OK; }
    HRESULT __stdcall GetPriority(DWORD* priority) {
        *priority = 0;
        return DD_OK;
    }
    HRESULT __stdcall SetLOD(DWORD level) {
        m_surface->getTexture()->SetLOD(level);
        return DD_OK;
    }
    HRESULT __stdcall GetLOD(DWORD* level) {
        *level = m_surface->getTexture()->GetLOD();
        return DD_OK;
    }

private:
    Exclusive<Surface> m_surface;
};

// the interfaces which a surface has as a texture of the versions before 7
class TextureInterface final : public d3d7::IDirect3DTexture, public d3d7::IDirect3DTexture2
{
public:
    TextureInterface(Surface7& surface) : m_surface(surface) { }

    static Surface7* getSurface(d3d7::IDirect3DTexture2* texture) { return texture ? static_cast<TextureInterface*>(texture)->m_surface.get() : nullptr; }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;
    ULONG __stdcall AddRef() override;
    ULONG __stdcall Release() override;

    HRESULT __stdcall Initialize(d3d7::IDirect3DDevice*, IDirectDrawSurface*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall GetHandle(d3d7::IDirect3DDevice*, DWORD* handle) override { return getHandle(handle); }
    HRESULT __stdcall GetHandle(d3d7::IDirect3DDevice2*, DWORD* handle) override { return getHandle(handle); }
    HRESULT __stdcall PaletteChanged(DWORD, DWORD) override { return D3D_OK; }
    HRESULT __stdcall Load(d3d7::IDirect3DTexture* texture) override;
    HRESULT __stdcall Load(d3d7::IDirect3DTexture2* texture) override;
    HRESULT __stdcall Unload() override { return D3D_OK; }

private:
    HRESULT getHandle(DWORD* handle) const;

    Exclusive<Surface7> m_surface;
};

// the interface of the visible surface which changes the brightness of the monitor
class GammaInterface final : public IDirectDrawGammaControl
{
public:
    GammaInterface(Surface7& surface) : m_surface(surface) { }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;
    ULONG __stdcall AddRef() override;
    ULONG __stdcall Release() override;
    HRESULT __stdcall GetGammaRamp(DWORD flags, DDGAMMARAMP* ramp) override;
    HRESULT __stdcall SetGammaRamp(DWORD flags, DDGAMMARAMP* ramp) override;

private:
    Exclusive<Surface7> m_surface;
};

#endif
