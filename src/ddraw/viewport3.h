/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VIEWPORT3_H
#define VIEWPORT3_H

#include "direct3d7.h"
#include <core/comobject.h>

#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

class Device7;
class DirectDraw;
class Viewport3;

// objects for the lights, the materials and the view, which version 7 has replaced by states of the device

class Light1 final : public ComObject<d3d7::IDirect3DLight, d3d7::IID_IDirect3DLight>
{
public:
    HRESULT __stdcall Initialize(d3d7::IDirect3D*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall SetLight(d3d7::D3DLIGHT* light) override;
    HRESULT __stdcall GetLight(d3d7::D3DLIGHT* light) override;

    // the place of an object in the world decides about the direction of some lights
    D3DLIGHT9 toLight9(const D3DMATRIX& world) const;
    void setViewport(Viewport3* viewport) { m_viewport = viewport; }
    bool isActive() const { return m_desc.dwFlags & D3DLIGHT_ACTIVE; }

private:
    d3d7::D3DLIGHT2 m_desc = {sizeof(m_desc)};
    Viewport3* m_viewport = nullptr;
};

class Material3 final : public ComObject<d3d7::IDirect3DMaterial3, d3d7::IID_IDirect3DMaterial3>, public d3d7::IDirect3DMaterial, public d3d7::IDirect3DMaterial2
{
public:
    Material3(DirectDraw& directDraw) : m_directDraw(&directDraw) { }
    ~Material3() override;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;
    ULONG __stdcall AddRef() override { return ComObject::AddRef(); }
    ULONG __stdcall Release() override { return ComObject::Release(); }

    HRESULT __stdcall Initialize(d3d7::IDirect3D*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall SetMaterial(d3d7::D3DMATERIAL* material) override;
    HRESULT __stdcall GetMaterial(d3d7::D3DMATERIAL* material) override;
    HRESULT __stdcall GetHandle(d3d7::IDirect3DDevice*, DWORD* handle) override { return getHandle(handle); }
    HRESULT __stdcall GetHandle(d3d7::IDirect3DDevice2*, DWORD* handle) override { return getHandle(handle); }
    HRESULT __stdcall GetHandle(d3d7::IDirect3DDevice3*, DWORD* handle) override { return getHandle(handle); }
    HRESULT __stdcall Reserve() override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall Unreserve() override { return DDERR_UNSUPPORTED; }

private:
    HRESULT getHandle(DWORD* handle) const;

    ComPtr<DirectDraw> m_directDraw;
    d3d7::D3DMATERIAL m_desc = {sizeof(m_desc)};
};

class Viewport3 final : public ComObject<d3d7::IDirect3DViewport3, d3d7::IID_IDirect3DViewport3>
{
public:
    Viewport3(DirectDraw& directDraw) : m_directDraw(&directDraw) { }
    ~Viewport3() override;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;

    HRESULT __stdcall Initialize(d3d7::IDirect3D*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall GetViewport(d3d7::D3DVIEWPORT* viewport) override;
    HRESULT __stdcall SetViewport(d3d7::D3DVIEWPORT* viewport) override;
    HRESULT __stdcall GetViewport2(d3d7::D3DVIEWPORT2* viewport) override;
    HRESULT __stdcall SetViewport2(d3d7::D3DVIEWPORT2* viewport) override;
    HRESULT __stdcall TransformVertices(DWORD count, d3d7::D3DTRANSFORMDATA* data, DWORD flags, DWORD* offscreen) override;
    HRESULT __stdcall LightElements(DWORD, d3d7::D3DLIGHTDATA*) override { return DDERR_UNSUPPORTED; }

    HRESULT __stdcall SetBackground(DWORD material) override;
    HRESULT __stdcall GetBackground(DWORD* material, BOOL* valid) override;
    HRESULT __stdcall SetBackgroundDepth(IDirectDrawSurface*) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetBackgroundDepth(IDirectDrawSurface**, BOOL*) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall SetBackgroundDepth2(IDirectDrawSurface4*) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetBackgroundDepth2(IDirectDrawSurface4**, BOOL*) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall Clear(DWORD count, D3DRECT* areas, DWORD flags) override;
    HRESULT __stdcall Clear2(DWORD count, D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override;

    HRESULT __stdcall AddLight(d3d7::IDirect3DLight* light) override;
    HRESULT __stdcall DeleteLight(d3d7::IDirect3DLight* light) override;
    HRESULT __stdcall NextLight(d3d7::IDirect3DLight* light, d3d7::IDirect3DLight** next, DWORD flags) override;

    // tells the device that the viewport or one of its lights has changed
    void changed();
    // returns a matrix which moves the clip volume of the game to the one of Direct3D 9
    D3DMATRIX getClipMatrix() const;
    D3DVIEWPORT9 toViewport9() const { return {m_desc.dwX, m_desc.dwY, m_desc.dwWidth, m_desc.dwHeight, 0.0f, 1.0f}; }
    void setDevice(Device7* device) { m_device = device; }
    const std::vector<ComPtr<Light1>>& getLights() const { return m_lights; }

private:
    ComPtr<DirectDraw> m_directDraw;
    Device7* m_device = nullptr;
    d3d7::D3DVIEWPORT2 m_desc = {.dwSize = sizeof(m_desc), .dvClipX = -1.0f, .dvClipY = 1.0f, .dvClipWidth = 2.0f, .dvClipHeight = 2.0f, .dvMaxZ = 1.0f};
    std::vector<ComPtr<Light1>> m_lights;
    DWORD m_background = 0; // handle of a material
};

namespace viewport3
{
    // passes on to the next object of a list like the old versions do it, which tell with flags where to start
    template<typename T, typename Interface>
    HRESULT findNext(const std::vector<ComPtr<T>>& list, Interface* object, Interface** next, DWORD flags) {
        size_t index = flags & D3DNEXT_TAIL ? list.size() - 1 : 0;
        if(flags & D3DNEXT_NEXT) {
            while(index < list.size() && list[index].Get() != object)
                index++;

            index++;
        }

        *next = index < list.size() ? list[index].Get() : nullptr;
        if(!*next)
            return DDERR_INVALIDPARAMS;

        (*next)->AddRef();
        return D3D_OK;
    }
}

#endif
