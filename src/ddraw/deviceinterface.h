/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICEINTERFACE_H
#define DEVICEINTERFACE_H

#include "ddrawformat.h"
#include "direct3dtypes.h"
#include "executebuffer.h"
#include "vertexbuffer7.h"
#include "viewport3.h"

// one version of the interface to a device, it has the methods of all versions and every one uses those which it knows
template<typename Types>
class DeviceInterface : public Types::DeviceInterface
{
public:
    typedef typename Types::Device Device;
    typedef typename Types::VertexFormat VertexFormat;
    static constexpr const IID& ID = Types::DEVICE_ID;

    DeviceInterface(Device& device) : m_device(device) { }

    // returns the device behind an interface which the game passes
    static Device& getDevice(typename Types::DeviceInterface* device) { return *static_cast<DeviceInterface*>(device)->m_device.get(); }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) { return m_device->QueryInterface(id, object); }
    ULONG __stdcall AddRef() { return m_device->AddRef(); }
    ULONG __stdcall Release() { return m_device->Release(); }

    HRESULT __stdcall Initialize(d3d7::IDirect3D*, GUID*, d3d7::D3DDEVICEDESC*) { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall GetDirect3D(typename Types::Interface** direct3D) { return m_device->getDirectDraw().QueryInterface(Types::ID, reinterpret_cast<void**>(direct3D)); }
    HRESULT __stdcall GetCaps(d3d7::D3DDEVICEDESC7* desc) {
        *desc = Device::createDesc(m_device->getId());
        return D3D_OK;
    }
    HRESULT __stdcall GetCaps(d3d7::D3DDEVICEDESC* hardware, d3d7::D3DDEVICEDESC* software) {
        for(d3d7::D3DDEVICEDESC* desc : {hardware, software}) {
            if(desc) {
                const d3d7::D3DDEVICEDESC source = Device::createOldDesc(m_device->getId(), desc == hardware, Types::VERSION);
                std::memcpy(&desc->dwFlags, &source.dwFlags, std::min<size_t>(desc->dwSize, sizeof(source)) - sizeof(DWORD));
            }
        }

        return D3D_OK;
    }
    HRESULT __stdcall EnumTextureFormats(typename Types::FormatCallback callback, void* context) {
        for(const DrawFormat& format : ddrawformat::getTextureFormats()) {
            // the first versions pass the description of a surface and only know simple colors
            if constexpr(Types::VERSION < 3) {
                DDSURFACEDESC desc = {
                    .dwSize = sizeof(desc),
                    .dwFlags = DDSD_CAPS | DDSD_PIXELFORMAT,
                    .ddpfPixelFormat = format.desc,
                    .ddsCaps = {DDSCAPS_TEXTURE},
                };

                if(format.desc.dwFlags & DDPF_RGB && callback(&desc, context) != D3DENUMRET_OK)
                    break;
            } else {
                DDPIXELFORMAT desc = format.desc;
                if(callback(&desc, context) != D3DENUMRET_OK)
                    break;
            }
        }

        return D3D_OK;
    }
    HRESULT __stdcall GetStats(d3d7::D3DSTATS*) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetInfo(DWORD, void*, DWORD) { return S_FALSE; }
    HRESULT __stdcall ValidateDevice(DWORD* passes) { return m_device->getNative().ValidateDevice(passes); }

    HRESULT __stdcall BeginScene() {
        m_device->updateDepth();
        return D3D_OK;
    }
    HRESULT __stdcall EndScene() { return D3D_OK; }
    HRESULT __stdcall Clear(DWORD count, D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil) { return m_device->clear({areas, count}, flags, color, z, stencil); }
    HRESULT __stdcall SetRenderTarget(typename Types::Surface::Interface* target, DWORD) { return m_device->setRenderTarget(getSurface(target)); }
    HRESULT __stdcall GetRenderTarget(typename Types::Surface::Interface** target) {
        *target = m_device->getRenderTarget()->template getInterface<typename Types::Surface>();
        (*target)->AddRef();
        return D3D_OK;
    }

    // the viewports of the old versions are objects
    HRESULT __stdcall AddViewport(typename Types::Viewport* viewport) { return m_device->addViewport(static_cast<Viewport3*>(viewport)); }
    HRESULT __stdcall DeleteViewport(typename Types::Viewport* viewport) { return m_device->deleteViewport(static_cast<Viewport3*>(viewport)); }
    HRESULT __stdcall NextViewport(typename Types::Viewport* viewport, typename Types::Viewport** next, DWORD flags) { return viewport3::findNext(m_device->getViewports(), viewport, next, flags); }
    HRESULT __stdcall SetCurrentViewport(typename Types::Viewport* viewport) { return m_device->setCurrentViewport(static_cast<Viewport3*>(viewport)); }
    HRESULT __stdcall GetCurrentViewport(typename Types::Viewport** viewport) {
        *viewport = m_device->getCurrentViewport();
        if(!*viewport)
            return D3DERR_NOCURRENTVIEWPORT;

        (*viewport)->AddRef();
        return D3D_OK;
    }
    HRESULT __stdcall SetViewport(d3d7::D3DVIEWPORT7* viewport) { return m_device->getNative().SetViewport(reinterpret_cast<const D3DVIEWPORT9*>(viewport)); }
    HRESULT __stdcall GetViewport(d3d7::D3DVIEWPORT7* viewport) { return m_device->getNative().GetViewport(reinterpret_cast<D3DVIEWPORT9*>(viewport)); }

    HRESULT __stdcall SetRenderState(d3d7::D3DRENDERSTATETYPE type, DWORD value) { return m_device->setRenderState(type, value); }
    HRESULT __stdcall GetRenderState(d3d7::D3DRENDERSTATETYPE type, DWORD* value) { return m_device->getRenderState(type, value); }
    HRESULT __stdcall SetLightState(d3d7::D3DLIGHTSTATETYPE type, DWORD value) { return m_device->setLightState(type, value); }
    HRESULT __stdcall GetLightState(d3d7::D3DLIGHTSTATETYPE type, DWORD* value) { return m_device->getLightState(type, value); }
    HRESULT __stdcall SetTextureStageState(DWORD stage, d3d7::D3DTEXTURESTAGESTATETYPE type, DWORD value) { return m_device->setStageState(stage, type, value); }
    HRESULT __stdcall GetTextureStageState(DWORD stage, d3d7::D3DTEXTURESTAGESTATETYPE type, DWORD* value) { return m_device->getStageState(stage, type, value); }
    HRESULT __stdcall SetTransform(d3d7::D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) { return m_device->setTransform(type, matrix); }
    HRESULT __stdcall GetTransform(d3d7::D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) { return m_device->getTransform(type, matrix); }
    HRESULT __stdcall MultiplyTransform(d3d7::D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) { return m_device->multiplyTransform(type, matrix); }
    HRESULT __stdcall SetClipStatus(d3d7::D3DCLIPSTATUS*) { return D3D_OK; }
    HRESULT __stdcall GetClipStatus(d3d7::D3DCLIPSTATUS* status) {
        *status = {};
        return D3D_OK;
    }

    // version 7 has the same materials and lights as Direct3D 9
    HRESULT __stdcall SetMaterial(d3d7::D3DMATERIAL7* material) { return m_device->getNative().SetMaterial(reinterpret_cast<const D3DMATERIAL9*>(material)); }
    HRESULT __stdcall GetMaterial(d3d7::D3DMATERIAL7* material) { return m_device->getNative().GetMaterial(reinterpret_cast<D3DMATERIAL9*>(material)); }
    HRESULT __stdcall SetLight(DWORD index, d3d7::D3DLIGHT7* light) { return m_device->getNative().SetLight(index, reinterpret_cast<const D3DLIGHT9*>(light)); }
    HRESULT __stdcall GetLight(DWORD index, d3d7::D3DLIGHT7* light) { return m_device->getNative().GetLight(index, reinterpret_cast<D3DLIGHT9*>(light)); }
    HRESULT __stdcall LightEnable(DWORD index, BOOL enable) { return m_device->getNative().LightEnable(index, enable); }
    HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) { return m_device->getNative().GetLightEnable(index, enable); }
    HRESULT __stdcall SetClipPlane(DWORD index, float* plane) { return m_device->getNative().SetClipPlane(index, plane); }
    HRESULT __stdcall GetClipPlane(DWORD index, float* plane) { return m_device->getNative().GetClipPlane(index, plane); }

    HRESULT __stdcall SetTexture(DWORD stage, typename Types::Texture* texture) { return m_device->setTexture(stage, getSurface(texture)); }
    HRESULT __stdcall GetTexture(DWORD stage, typename Types::Texture** texture) {
        auto* surface = m_device->getTexture(stage);
        *texture = nullptr;
        return surface ? surface->QueryInterface(Types::TEXTURE_ID, reinterpret_cast<void**>(texture)) : D3D_OK;
    }
    HRESULT __stdcall SwapTextureHandles(typename Types::Texture*, typename Types::Texture*) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall PreLoad(typename Types::Texture*) { return D3D_OK; }
    HRESULT __stdcall Load(typename Types::Texture* destination, POINT* position, typename Types::Texture* source, RECT* area, DWORD) {
        const std::lock_guard lock(g_renderer);
        auto* surface = getSurface(destination);

        // the color key goes, also when the source brings no other one along
        surface->setColorKey(DDCKEY_SRCBLT, nullptr);
        return surface->load(*getSurface(source), position, area);
    }

    HRESULT __stdcall DrawPrimitive(d3d7::D3DPRIMITIVETYPE type, VertexFormat format, void* vertices, DWORD count, DWORD flags) { return m_device->draw(type, toFvf(format), vertices, count, flags); }
    HRESULT __stdcall DrawIndexedPrimitive(d3d7::D3DPRIMITIVETYPE type, VertexFormat format, void* vertices, DWORD count, WORD* indices, DWORD indexCount, DWORD flags) { return m_device->draw(type, toFvf(format), vertices, count, flags, {indices, indexCount}); }
    HRESULT __stdcall DrawPrimitiveStrided(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, d3d7::D3DDRAWPRIMITIVESTRIDEDDATA* data, DWORD count, DWORD flags) { return m_device->drawStrided(type, fvf, *data, count, flags); }
    HRESULT __stdcall DrawIndexedPrimitiveStrided(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, d3d7::D3DDRAWPRIMITIVESTRIDEDDATA* data, DWORD count, WORD* indices, DWORD indexCount, DWORD flags) { return m_device->drawStrided(type, fvf, *data, count, flags, {indices, indexCount}); }
    HRESULT __stdcall DrawPrimitiveVB(d3d7::D3DPRIMITIVETYPE type, typename Types::VertexBuffer* buffer, DWORD start, DWORD count, DWORD flags) { return m_device->drawBuffer(type, *static_cast<VertexBuffer7*>(buffer), start, count, flags); }
    HRESULT __stdcall DrawIndexedPrimitiveVB(d3d7::D3DPRIMITIVETYPE type, typename Types::VertexBuffer* buffer, WORD* indices, DWORD count, DWORD flags) { return m_device->drawBuffer(type, *static_cast<VertexBuffer7*>(buffer), 0, 0, flags, {indices, count}); }
    HRESULT __stdcall DrawIndexedPrimitiveVB(d3d7::D3DPRIMITIVETYPE type, typename Types::VertexBuffer* buffer, DWORD start, DWORD count, WORD* indices, DWORD indexCount, DWORD flags) { return m_device->drawBuffer(type, *static_cast<VertexBuffer7*>(buffer), start, count, flags, {indices, indexCount}); }
    HRESULT __stdcall Begin(d3d7::D3DPRIMITIVETYPE type, VertexFormat format, DWORD flags) { return m_device->begin(type, toFvf(format), flags); }
    HRESULT __stdcall BeginIndexed(d3d7::D3DPRIMITIVETYPE type, VertexFormat format, void* vertices, DWORD count, DWORD flags) {
        const auto* data = static_cast<const uint8*>(vertices);
        return m_device->begin(type, toFvf(format), flags, {data, data + count * m_device->getNative().getDeclaration(toFvf(format)).getStride()});
    }
    HRESULT __stdcall Vertex(void* vertex) { return m_device->addVertex(vertex); }
    HRESULT __stdcall Index(WORD index) { return m_device->addIndex(index); }
    HRESULT __stdcall End(DWORD) { return m_device->end(); }
    HRESULT __stdcall ComputeSphereVisibility(D3DVECTOR*, float*, DWORD count, DWORD, DWORD* visibility) {
        // everything counts as visible, the graphics card finds out what is not
        std::fill_n(visibility, count, 0);
        return D3D_OK;
    }

    HRESULT __stdcall CreateExecuteBuffer(d3d7::D3DEXECUTEBUFFERDESC* desc, d3d7::IDirect3DExecuteBuffer** buffer, IUnknown*) {
        *buffer = new ExecuteBuffer1(*desc);
        return D3D_OK;
    }
    HRESULT __stdcall Execute(d3d7::IDirect3DExecuteBuffer* buffer, d3d7::IDirect3DViewport* viewport, DWORD) {
        const std::lock_guard lock(g_renderer);
        m_device->setCurrentViewport(static_cast<Viewport3*>(viewport));
        return static_cast<ExecuteBuffer1*>(buffer)->execute(*m_device.get());
    }
    HRESULT __stdcall Pick(d3d7::IDirect3DExecuteBuffer*, d3d7::IDirect3DViewport*, DWORD, D3DRECT*) { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetPickRecords(DWORD* count, d3d7::D3DPICKRECORD*) {
        *count = 0;
        return D3D_OK;
    }
    HRESULT __stdcall CreateMatrix(DWORD* handle) { return m_device->createMatrix(handle); }
    HRESULT __stdcall SetMatrix(DWORD handle, D3DMATRIX* matrix) { return m_device->setMatrix(handle, matrix); }
    HRESULT __stdcall GetMatrix(DWORD handle, D3DMATRIX* matrix) {
        const D3DMATRIX* source = m_device->findMatrix(handle);
        if(!source)
            return DDERR_INVALIDPARAMS;

        *matrix = *source;
        return D3D_OK;
    }
    HRESULT __stdcall DeleteMatrix(DWORD handle) { return m_device->deleteMatrix(handle); }

    HRESULT __stdcall BeginStateBlock() { return m_device->getNative().BeginStateBlock(); }
    HRESULT __stdcall EndStateBlock(DWORD* handle) {
        ComPtr<IDirect3DStateBlock9> block;
        const HRESULT result = m_device->getNative().EndStateBlock(&block);
        return FAILED(result) ? result : m_device->addStateBlock(block.Get(), handle);
    }
    HRESULT __stdcall CreateStateBlock(d3d7::D3DSTATEBLOCKTYPE type, DWORD* handle) {
        ComPtr<IDirect3DStateBlock9> block;
        m_device->getNative().CreateStateBlock(static_cast<D3DSTATEBLOCKTYPE>(type), &block);
        return m_device->addStateBlock(block.Get(), handle);
    }
    HRESULT __stdcall ApplyStateBlock(DWORD handle) { return m_device->applyStateBlock(handle); }
    HRESULT __stdcall CaptureStateBlock(DWORD handle) { return m_device->captureStateBlock(handle); }
    HRESULT __stdcall DeleteStateBlock(DWORD handle) { return m_device->deleteStateBlock(handle); }

private:
    // the vertices of the first versions have three fixed kinds
    static DWORD toFvf(d3d7::D3DVERTEXTYPE type) { return type == d3d7::D3DVT_VERTEX ? D3DFVF_VERTEX : type == d3d7::D3DVT_LVERTEX ? D3DFVF_LVERTEX : D3DFVF_TLVERTEX; }
    static DWORD toFvf(DWORD fvf) { return fvf; }
    static auto* getSurface(typename Types::Surface::Interface* surface) { return SurfaceInterface<typename Types::Surface>::getSurface(surface); }
    static auto* getSurface(d3d7::IDirect3DTexture2* texture) { return TextureInterface::getSurface(texture); }

    Exclusive<Device> m_device;
};

#endif
