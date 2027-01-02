/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECT3DINTERFACE_H
#define DIRECT3DINTERFACE_H

#include "deviceinterface.h"

// one version of the interface which creates the devices and tells what they can do, it belongs to a DirectDraw object
template<typename Types>
class Direct3DInterface : public Types::Interface
{
public:
    typedef typename Types::DirectDraw DirectDraw;
    typedef typename Types::Device Device;
    static constexpr const IID& ID = Types::ID;

    Direct3DInterface(DirectDraw& directDraw) : m_directDraw(directDraw) { }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) { return m_directDraw->QueryInterface(id, object); }
    ULONG __stdcall AddRef() { return m_directDraw->AddRef(); }
    ULONG __stdcall Release() { return m_directDraw->Release(); }

    HRESULT __stdcall Initialize(REFCLSID) { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall EnumDevices(typename Types::DeviceCallback callback, void* context) {
        // the game gets copies of the names, which it could change
        for(auto [id, name, description] : DEVICES) {
            HRESULT result = D3DENUMRET_OK;
            if constexpr(Types::VERSION == 7) {
                d3d7::D3DDEVICEDESC7 desc = Device::createDesc(id);
                result = callback(description, name, &desc, context);
            } else if(id != d3d7::IID_IDirect3DTnLHalDevice) {
                GUID guid = id;
                d3d7::D3DDEVICEDESC hardware = Device::createOldDesc(id, true, Types::VERSION);
                d3d7::D3DDEVICEDESC software = Device::createOldDesc(id, false, Types::VERSION);
                result = callback(&guid, description, name, &hardware, &software, context);
            }

            if(result != D3DENUMRET_OK)
                break;
        }

        return D3D_OK;
    }
    HRESULT __stdcall FindDevice(d3d7::D3DFINDDEVICESEARCH* search, d3d7::D3DFINDDEVICERESULT* result) {
        const GUID& id = search->dwFlags & D3DFDS_GUID ? search->guid : d3d7::IID_IDirect3DHALDevice;
        if(!Device::isDevice(id))
            return DDERR_NOTFOUND;

        // both descriptions have the size which the game knows
        static constexpr size_t DESC_OFFSET = offsetof(d3d7::D3DFINDDEVICERESULT, ddHwDesc);
        const size_t size = (result->dwSize - DESC_OFFSET) / 2;
        if(size > sizeof(d3d7::D3DDEVICEDESC))
            return DDERR_INVALIDPARAMS;

        const d3d7::D3DDEVICEDESC hardware = Device::createOldDesc(id, true, Types::VERSION);
        const d3d7::D3DDEVICEDESC software = Device::createOldDesc(id, false, Types::VERSION);
        result->guid = id;
        std::memcpy(reinterpret_cast<uint8*>(result) + DESC_OFFSET, &hardware, size);
        std::memcpy(reinterpret_cast<uint8*>(result) + DESC_OFFSET + size, &software, size);
        return D3D_OK;
    }

    HRESULT __stdcall CreateDevice(REFCLSID id, typename Types::Surface::Interface* target, typename Types::DeviceInterface** result) {
        *result = nullptr;
        ComPtr<Device> device;
        const HRESULT error = m_directDraw->createDevice(SurfaceInterface<typename Types::Surface>::getSurface(target), id, Types::VERSION, &device);
        if(SUCCEEDED(error))
            *result = device.Detach()->template getInterface<Types>();

        return error;
    }
    HRESULT __stdcall CreateDevice(REFCLSID id, typename Types::Surface::Interface* target, typename Types::DeviceInterface** result, IUnknown*) { return CreateDevice(id, target, result); }
    HRESULT __stdcall CreateLight(d3d7::IDirect3DLight** light, IUnknown*) {
        *light = new Light1;
        return D3D_OK;
    }
    HRESULT __stdcall CreateMaterial(typename Types::Material** material, IUnknown*) {
        *material = new Material3(*m_directDraw.get());
        return D3D_OK;
    }
    HRESULT __stdcall CreateViewport(typename Types::Viewport** viewport, IUnknown*) {
        *viewport = new Viewport3(*m_directDraw.get());
        return D3D_OK;
    }
    HRESULT __stdcall CreateVertexBuffer(d3d7::D3DVERTEXBUFFERDESC* desc, typename Types::VertexBuffer** buffer, DWORD) {
        const std::lock_guard lock(g_renderer);
        *buffer = new VertexBuffer7(*m_directDraw.get(), *desc);
        return D3D_OK;
    }
    HRESULT __stdcall CreateVertexBuffer(d3d7::D3DVERTEXBUFFERDESC* desc, typename Types::VertexBuffer** buffer, DWORD flags, IUnknown*) { return CreateVertexBuffer(desc, buffer, flags); }
    HRESULT __stdcall EnumZBufferFormats(REFCLSID, d3d7::LPD3DENUMPIXELFORMATSCALLBACK callback, void* context) {
        for(const DrawFormat& format : ddrawformat::getDepthFormats()) {
            DDPIXELFORMAT desc = format.desc;
            if(callback(&desc, context) != D3DENUMRET_OK)
                break;
        }

        return D3D_OK;
    }
    HRESULT __stdcall EvictManagedTextures() { return D3D_OK; }

private:
    // a game can choose any of them, all draw with the graphics card
    static constexpr struct
    {
        const GUID& id;
        char name[32];
        char description[80];
    } DEVICES[] = {
        {d3d7::IID_IDirect3DRGBDevice, "RGB Emulation", "Microsoft Direct3D RGB Software Emulation"},
        {d3d7::IID_IDirect3DHALDevice, "Direct3D HAL", "Microsoft Direct3D Hardware acceleration through Direct3D HAL"},
        {d3d7::IID_IDirect3DTnLHalDevice, "Direct3D T&L HAL", "Microsoft Direct3D Hardware Transform and Lighting acceleration capable device"},
    };

    Exclusive<DirectDraw> m_directDraw;
};

#endif
