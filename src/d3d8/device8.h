/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICE8_H
#define DEVICE8_H

#include "resource8.h"
#include <d3d9/device.h>

#include <map>

class SwapChain8 : public Wrapper8<IDirect3DSwapChain8, SwapChain, IDirect3DSwapChain9>
{
public:
    using Wrapper8::Wrapper8;

    HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region) override { return m_native->Present(source, destination, window, region, 0); }
    HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** surface) override { return m_native->GetBackBuffer(index, type, Wrapped<Surface8>(surface)); }
};

// a description of vertices with the function which reads them
struct VertexShader8
{
    std::vector<DWORD> tokens; // of the game
    std::map<uint, float4> constants; // which the tokens set
    Use<VertexDeclaration> declaration;
    Use<VertexShader> shader; // nothing for the fixed pipeline
};

// translates the calls for the device of Direct3D 8 into those of Direct3D 9
class Device8 : public Wrapper8<IDirect3DDevice8, Device, IDirect3DDevice9>
{
public:
    using Wrapper8::Wrapper8;

    static D3DCAPS8 toCaps8(D3DCAPS9 caps);
    // of everything which Direct3D 9 completes in them, the game only gets the number of back buffers back
    static D3DPRESENT_PARAMETERS toParameters9(const D3DPRESENT_PARAMETERS8& parameters);

    HRESULT __stdcall TestCooperativeLevel() override { return m_native->TestCooperativeLevel(); }
    UINT __stdcall GetAvailableTextureMem() override { return m_native->GetAvailableTextureMem(); }
    HRESULT __stdcall ResourceManagerDiscardBytes(DWORD) override { return m_native->EvictManagedResources(); }
    HRESULT __stdcall GetDirect3D(IDirect3D8** direct3D) override;
    HRESULT __stdcall GetDeviceCaps(D3DCAPS8* caps) override;
    HRESULT __stdcall GetDisplayMode(D3DDISPLAYMODE* mode) override { return m_native->GetDisplayMode(0, mode); }
    HRESULT __stdcall GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) override { return m_native->GetCreationParameters(parameters); }
    HRESULT __stdcall SetCursorProperties(UINT x, UINT y, IDirect3DSurface8* bitmap) override { return m_native->SetCursorProperties(x, y, wrapper8::unwrap<Surface8>(bitmap)); }
    void __stdcall SetCursorPosition(UINT x, UINT y, DWORD flags) override { m_native->SetCursorPosition(x, y, flags); }
    BOOL __stdcall ShowCursor(BOOL show) override { return m_native->ShowCursor(show); }

    HRESULT __stdcall CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8* parameters, IDirect3DSwapChain8** chain) override;
    HRESULT __stdcall Reset(D3DPRESENT_PARAMETERS8* parameters) override;
    HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region) override { return m_native->Present(source, destination, window, region); }
    HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** surface) override { return m_native->GetBackBuffer(0, index, type, Wrapped<Surface8>(surface)); }
    HRESULT __stdcall GetRasterStatus(D3DRASTER_STATUS* status) override { return m_native->GetRasterStatus(0, status); }
    void __stdcall SetGammaRamp(DWORD flags, const D3DGAMMARAMP* ramp) override { m_native->SetGammaRamp(0, flags, ramp); }
    void __stdcall GetGammaRamp(D3DGAMMARAMP* ramp) override { m_native->GetGammaRamp(0, ramp); }

    HRESULT __stdcall CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DTexture8** texture) override { return m_native->CreateTexture(width, height, levels, usage, format, pool, Wrapped<Texture8>(texture), nullptr); }
    HRESULT __stdcall CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture8** texture) override { return m_native->CreateVolumeTexture(width, height, depth, levels, usage, format, pool, Wrapped<VolumeTexture8>(texture), nullptr); }
    HRESULT __stdcall CreateCubeTexture(UINT size, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture8** texture) override { return m_native->CreateCubeTexture(size, levels, usage, format, pool, Wrapped<CubeTexture8>(texture), nullptr); }
    HRESULT __stdcall CreateVertexBuffer(UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** buffer) override { return m_native->CreateVertexBuffer(size, usage, fvf, pool, Wrapped<VertexBuffer8>(buffer), nullptr); }
    HRESULT __stdcall CreateIndexBuffer(UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** buffer) override { return m_native->CreateIndexBuffer(size, usage, format, pool, Wrapped<IndexBuffer8>(buffer), nullptr); }
    HRESULT __stdcall CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, BOOL lockable, IDirect3DSurface8** surface) override { return m_native->CreateRenderTarget(width, height, format, samples, 0, lockable, Wrapped<Surface8>(surface), nullptr); }
    HRESULT __stdcall CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, IDirect3DSurface8** surface) override { return m_native->CreateDepthStencilSurface(width, height, format, samples, 0, FALSE, Wrapped<Surface8>(surface), nullptr); }
    HRESULT __stdcall CreateImageSurface(UINT width, UINT height, D3DFORMAT format, IDirect3DSurface8** surface) override { return m_native->CreateOffscreenPlainSurface(width, height, format, D3DPOOL_SYSTEMMEM, Wrapped<Surface8>(surface), nullptr); }

    HRESULT __stdcall CopyRects(IDirect3DSurface8* source, const RECT* areas, UINT count, IDirect3DSurface8* destination, const POINT* positions) override;
    HRESULT __stdcall UpdateTexture(IDirect3DBaseTexture8* source, IDirect3DBaseTexture8* destination) override { return m_native->UpdateTexture(resource8::unwrapTexture(source), resource8::unwrapTexture(destination)); }
    HRESULT __stdcall GetFrontBuffer(IDirect3DSurface8* destination) override { return m_native->GetFrontBufferData(0, wrapper8::unwrap<Surface8>(destination)); }

    HRESULT __stdcall SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth) override;
    HRESULT __stdcall GetRenderTarget(IDirect3DSurface8** target) override { return m_native->GetRenderTarget(0, Wrapped<Surface8>(target)); }
    HRESULT __stdcall GetDepthStencilSurface(IDirect3DSurface8** depth) override { return m_native->GetDepthStencilSurface(Wrapped<Surface8>(depth)); }
    HRESULT __stdcall BeginScene() override { return m_native->BeginScene(); }
    HRESULT __stdcall EndScene() override { return m_native->EndScene(); }
    HRESULT __stdcall Clear(DWORD count, const D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override { return m_native->Clear(count, areas, flags, color, z, stencil); }

    HRESULT __stdcall SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) override { return m_native->SetTransform(type, matrix); }
    HRESULT __stdcall GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) override { return m_native->GetTransform(type, matrix); }
    HRESULT __stdcall MultiplyTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) override { return m_native->MultiplyTransform(type, matrix); }
    HRESULT __stdcall SetViewport(const D3DVIEWPORT9* viewport) override { return m_native->SetViewport(viewport); }
    HRESULT __stdcall GetViewport(D3DVIEWPORT9* viewport) override { return m_native->GetViewport(viewport); }
    HRESULT __stdcall SetMaterial(const D3DMATERIAL9* material) override { return m_native->SetMaterial(material); }
    HRESULT __stdcall GetMaterial(D3DMATERIAL9* material) override { return m_native->GetMaterial(material); }
    HRESULT __stdcall SetLight(DWORD index, const D3DLIGHT9* light) override { return m_native->SetLight(index, light); }
    HRESULT __stdcall GetLight(DWORD index, D3DLIGHT9* light) override { return m_native->GetLight(index, light); }
    HRESULT __stdcall LightEnable(DWORD index, BOOL enable) override { return m_native->LightEnable(index, enable); }
    HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) override { return m_native->GetLightEnable(index, enable); }
    HRESULT __stdcall SetClipPlane(DWORD index, const float* plane) override { return m_native->SetClipPlane(index, plane); }
    HRESULT __stdcall GetClipPlane(DWORD index, float* plane) override { return m_native->GetClipPlane(index, plane); }
    HRESULT __stdcall SetRenderState(D3DRENDERSTATETYPE type, DWORD value) override { return m_native->SetRenderState(type, value); }
    HRESULT __stdcall GetRenderState(D3DRENDERSTATETYPE type, DWORD* value) override { return m_native->GetRenderState(type, value); }

    HRESULT __stdcall BeginStateBlock() override { return m_native->BeginStateBlock(); }
    HRESULT __stdcall EndStateBlock(DWORD* handle) override;
    HRESULT __stdcall ApplyStateBlock(DWORD handle) override;
    HRESULT __stdcall CaptureStateBlock(DWORD handle) override;
    HRESULT __stdcall DeleteStateBlock(DWORD handle) override { return erase(m_blocks, handle); }
    HRESULT __stdcall CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* handle) override;
    HRESULT __stdcall SetClipStatus(const D3DCLIPSTATUS9* status) override { return m_native->SetClipStatus(status); }
    HRESULT __stdcall GetClipStatus(D3DCLIPSTATUS9* status) override { return m_native->GetClipStatus(status); }
    HRESULT __stdcall GetTexture(DWORD stage, IDirect3DBaseTexture8** texture) override;
    HRESULT __stdcall SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) override { return m_native->SetTexture(stage, resource8::unwrapTexture(texture)); }
    HRESULT __stdcall GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) override;
    HRESULT __stdcall SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override;
    HRESULT __stdcall ValidateDevice(DWORD* passes) override { return m_native->ValidateDevice(passes); }
    HRESULT __stdcall GetInfo(DWORD, void*, DWORD) override { return S_FALSE; }
    HRESULT __stdcall SetPaletteEntries(UINT number, const PALETTEENTRY* entries) override { return m_native->SetPaletteEntries(number, entries); }
    HRESULT __stdcall GetPaletteEntries(UINT number, PALETTEENTRY* entries) override { return m_native->GetPaletteEntries(number, entries); }
    HRESULT __stdcall SetCurrentTexturePalette(UINT number) override { return m_native->SetCurrentTexturePalette(number); }
    HRESULT __stdcall GetCurrentTexturePalette(UINT* number) override { return m_native->GetCurrentTexturePalette(number); }

    HRESULT __stdcall DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) override { return m_native->DrawPrimitive(type, start, count); }
    HRESULT __stdcall DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT start, UINT count) override { return m_native->DrawIndexedPrimitive(type, m_native->getState().baseVertex, firstVertex, vertexCount, start, count); }
    HRESULT __stdcall DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) override { return m_native->DrawPrimitiveUP(type, count, vertices, stride); }
    HRESULT __stdcall DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT count, const void* indices, D3DFORMAT format, const void* vertices, UINT stride) override { return m_native->DrawIndexedPrimitiveUP(type, firstVertex, vertexCount, count, indices, format, vertices, stride); }
    HRESULT __stdcall ProcessVertices(UINT source, UINT destination, UINT count, IDirect3DVertexBuffer8* buffer, DWORD flags) override { return m_native->ProcessVertices(source, destination, count, wrapper8::unwrap<VertexBuffer8>(buffer), nullptr, flags); }

    HRESULT __stdcall CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD) override;
    HRESULT __stdcall SetVertexShader(DWORD handle) override;
    HRESULT __stdcall GetVertexShader(DWORD* handle) override;
    HRESULT __stdcall DeleteVertexShader(DWORD handle) override { return erase(m_vertexShaders, handle); }
    HRESULT __stdcall SetVertexShaderConstant(DWORD start, const void* data, DWORD count) override { return m_native->SetVertexShaderConstantF(start, static_cast<const float*>(data), count); }
    HRESULT __stdcall GetVertexShaderConstant(DWORD start, void* data, DWORD count) override { return m_native->GetVertexShaderConstantF(start, static_cast<float*>(data), count); }
    HRESULT __stdcall GetVertexShaderDeclaration(DWORD handle, void* data, DWORD* size) override;
    HRESULT __stdcall GetVertexShaderFunction(DWORD handle, void* data, DWORD* size) override;
    HRESULT __stdcall SetStreamSource(UINT index, IDirect3DVertexBuffer8* buffer, UINT stride) override { return m_native->SetStreamSource(index, wrapper8::unwrap<VertexBuffer8>(buffer), 0, stride); }
    HRESULT __stdcall GetStreamSource(UINT index, IDirect3DVertexBuffer8** buffer, UINT* stride) override;
    HRESULT __stdcall SetIndices(IDirect3DIndexBuffer8* buffer, UINT base) override { return m_native->setIndices(wrapper8::unwrap<IndexBuffer8>(buffer), base); }
    HRESULT __stdcall GetIndices(IDirect3DIndexBuffer8** buffer, UINT* base) override;
    HRESULT __stdcall CreatePixelShader(const DWORD* function, DWORD* handle) override;
    HRESULT __stdcall SetPixelShader(DWORD handle) override;
    HRESULT __stdcall GetPixelShader(DWORD* handle) override;
    HRESULT __stdcall DeletePixelShader(DWORD handle) override { return erase(m_pixelShaders, handle); }
    HRESULT __stdcall SetPixelShaderConstant(DWORD start, const void* data, DWORD count) override { return m_native->SetPixelShaderConstantF(start, static_cast<const float*>(data), count); }
    HRESULT __stdcall GetPixelShaderConstant(DWORD start, void* data, DWORD count) override { return m_native->GetPixelShaderConstantF(start, static_cast<float*>(data), count); }
    HRESULT __stdcall GetPixelShaderFunction(DWORD handle, void* data, DWORD* size) override;

    HRESULT __stdcall DrawRectPatch(UINT handle, const float* segments, const D3DRECTPATCH_INFO* info) override { return m_native->DrawRectPatch(handle, segments, info); }
    HRESULT __stdcall DrawTriPatch(UINT handle, const float* segments, const D3DTRIPATCH_INFO* info) override { return m_native->DrawTriPatch(handle, segments, info); }
    HRESULT __stdcall DeletePatch(UINT handle) override { return m_native->DeletePatch(handle); }

private:
    // some games create their objects in a thread of their own while another one draws, so the functions for the handles hold the lock,
    // this one returns nothing for an unknown handle
    template<typename T>
    static const T* find(const std::map<DWORD, T>& objects, DWORD handle);
    template<typename T>
    static HRESULT erase(std::map<DWORD, T>& objects, DWORD handle);

    // the game knows an object by an odd number, an even one describes vertices with flags
    template<typename T>
    DWORD store(std::map<DWORD, T>& objects, std::type_identity_t<T> object);

    std::map<DWORD, VertexShader8> m_vertexShaders;
    std::map<DWORD, Use<PixelShader>> m_pixelShaders;
    std::map<DWORD, Use<StateBlock>> m_blocks;
    DWORD m_lastHandle = 1;
};

template<typename T>
HRESULT Device8::erase(std::map<DWORD, T>& objects, DWORD handle) {
    const std::lock_guard lock(g_renderer);
    return objects.erase(handle) ? D3D_OK : D3DERR_INVALIDCALL;
}

#endif
