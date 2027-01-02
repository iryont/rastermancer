/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef D3D8_H
#define D3D8_H

#include <core/types.h>

#include <d3d9.h>

// the interfaces of Direct3D 8, which are no longer in the headers of Windows,
// types which Direct3D 9 has not changed come from there

struct IDirect3DDevice8;
struct IDirect3DSurface8;
struct IDirect3DVolume8;

// states which Direct3D 9 does not have or does not have at this place
constexpr auto D3DRS_ZBIAS = static_cast<D3DRENDERSTATETYPE>(47);
constexpr auto D3DTSS_ADDRESSU = static_cast<D3DTEXTURESTAGESTATETYPE>(13);
constexpr auto D3DTSS_ADDRESSW = static_cast<D3DTEXTURESTAGESTATETYPE>(25);
constexpr auto D3DSWAPEFFECT_COPY_VSYNC = static_cast<D3DSWAPEFFECT>(4);
constexpr DWORD D3DCAPS2_CANRENDERWINDOWED = 0x00080000;
constexpr DWORD D3DPRASTERCAPS_ZBIAS = 0x00004000;

// kinds of the numbers which describe the vertices for a shader
enum D3DVSD_TOKENTYPE : uint8
{
    D3DVSD_TOKEN_STREAM = 1,
    D3DVSD_TOKEN_STREAMDATA = 2,
    D3DVSD_TOKEN_CONSTMEM = 4,
    D3DVSD_TOKEN_EXT = 5,
};

// the first members of D3DCAPS9
struct D3DCAPS8
{
    uint8 data[offsetof(D3DCAPS9, DevCaps2)];
};

// the headers of the time align nothing to 8 bytes
#pragma pack(push, 4)
struct D3DADAPTER_IDENTIFIER8
{
    char driver[MAX_DEVICE_IDENTIFIER_STRING];
    char description[MAX_DEVICE_IDENTIFIER_STRING];
    LARGE_INTEGER driverVersion;
    DWORD vendorId, deviceId, subSysId, revision;
    GUID deviceIdentifier;
    DWORD whqlLevel;
};
#pragma pack(pop)

struct D3DPRESENT_PARAMETERS8
{
    UINT width, height;
    D3DFORMAT format;
    UINT count;
    D3DMULTISAMPLE_TYPE samples;
    D3DSWAPEFFECT swapEffect;
    HWND window;
    BOOL windowed;
    BOOL enableDepth;
    D3DFORMAT depthFormat;
    DWORD flags;
    UINT refreshRate;
    UINT interval;
};

struct D3DSURFACE_DESC8
{
    D3DFORMAT format;
    D3DRESOURCETYPE type;
    DWORD usage;
    D3DPOOL pool;
    UINT size;
    D3DMULTISAMPLE_TYPE samples;
    UINT width, height;
};

struct D3DVOLUME_DESC8
{
    D3DFORMAT format;
    D3DRESOURCETYPE type;
    DWORD usage;
    D3DPOOL pool;
    UINT size;
    UINT width, height, depth;
};

struct __declspec(uuid("1DD9E8DA-1C77-4D40-B0CF-98FEFDFF9512")) IDirect3D8 : IUnknown
{
    virtual HRESULT __stdcall RegisterSoftwareDevice(void* function) = 0;
    virtual UINT __stdcall GetAdapterCount() = 0;
    virtual HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER8* identifier) = 0;
    virtual UINT __stdcall GetAdapterModeCount(UINT adapter) = 0;
    virtual HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT index, D3DDISPLAYMODE* mode) = 0;
    virtual HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) = 0;
    virtual HRESULT __stdcall CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT buffer, BOOL windowed) = 0;
    virtual HRESULT __stdcall CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format) = 0;
    virtual HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed, D3DMULTISAMPLE_TYPE samples) = 0;
    virtual HRESULT __stdcall CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT target, D3DFORMAT depth) = 0;
    virtual HRESULT __stdcall GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps) = 0;
    virtual HMONITOR __stdcall GetAdapterMonitor(UINT adapter) = 0;
    virtual HRESULT __stdcall CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS8* parameters, IDirect3DDevice8** device) = 0;
};

struct __declspec(uuid("1B36BB7B-09B7-410A-B445-7D1430D7B33F")) IDirect3DResource8 : IUnknown
{
    virtual HRESULT __stdcall GetDevice(IDirect3DDevice8** device) = 0;
    virtual HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD flags) = 0;
    virtual HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall FreePrivateData(REFGUID id) = 0;
    virtual DWORD __stdcall SetPriority(DWORD priority) = 0;
    virtual DWORD __stdcall GetPriority() = 0;
    virtual void __stdcall PreLoad() = 0;
    virtual D3DRESOURCETYPE __stdcall GetType() = 0;
};

struct __declspec(uuid("8AEEEAC7-05F9-44D4-B591-000B0DF1CB95")) IDirect3DVertexBuffer8 : IDirect3DResource8
{
    virtual HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
    virtual HRESULT __stdcall GetDesc(D3DVERTEXBUFFER_DESC* desc) = 0;
};

struct __declspec(uuid("0E689C9A-053D-44A0-9D92-DB0E3D750F86")) IDirect3DIndexBuffer8 : IDirect3DResource8
{
    virtual HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
    virtual HRESULT __stdcall GetDesc(D3DINDEXBUFFER_DESC* desc) = 0;
};

struct __declspec(uuid("B4211CFA-51B9-4A9F-AB78-DB99B2BB678E")) IDirect3DBaseTexture8 : IDirect3DResource8
{
    virtual DWORD __stdcall SetLOD(DWORD level) = 0;
    virtual DWORD __stdcall GetLOD() = 0;
    virtual DWORD __stdcall GetLevelCount() = 0;
};

struct __declspec(uuid("E4CDD575-2866-4F01-B12E-7EECE1EC9358")) IDirect3DTexture8 : IDirect3DBaseTexture8
{
    virtual HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall GetSurfaceLevel(UINT level, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect(UINT level) = 0;
    virtual HRESULT __stdcall AddDirtyRect(const RECT* area) = 0;
};

struct __declspec(uuid("4B8AAAFA-140F-42BA-9131-597EAFAA2EAD")) IDirect3DVolumeTexture8 : IDirect3DBaseTexture8
{
    virtual HRESULT __stdcall GetLevelDesc(UINT level, D3DVOLUME_DESC8* desc) = 0;
    virtual HRESULT __stdcall GetVolumeLevel(UINT level, IDirect3DVolume8** volume) = 0;
    virtual HRESULT __stdcall LockBox(UINT level, D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockBox(UINT level) = 0;
    virtual HRESULT __stdcall AddDirtyBox(const D3DBOX* area) = 0;
};

struct __declspec(uuid("3EE5B968-2ACA-4C34-8BB5-7E0C3D19B750")) IDirect3DCubeTexture8 : IDirect3DBaseTexture8
{
    virtual HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect(D3DCUBEMAP_FACES face, UINT level) = 0;
    virtual HRESULT __stdcall AddDirtyRect(D3DCUBEMAP_FACES face, const RECT* area) = 0;
};

struct __declspec(uuid("B96EEBCA-B326-4EA5-882F-2FF5BAE021DD")) IDirect3DSurface8 : IUnknown
{
    virtual HRESULT __stdcall GetDevice(IDirect3DDevice8** device) = 0;
    virtual HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD flags) = 0;
    virtual HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall FreePrivateData(REFGUID id) = 0;
    virtual HRESULT __stdcall GetContainer(REFIID id, void** container) = 0;
    virtual HRESULT __stdcall GetDesc(D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall LockRect(D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect() = 0;
};

struct __declspec(uuid("BD7349F5-14F1-42E4-9C79-972380DB40C0")) IDirect3DVolume8 : IUnknown
{
    virtual HRESULT __stdcall GetDevice(IDirect3DDevice8** device) = 0;
    virtual HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD flags) = 0;
    virtual HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall FreePrivateData(REFGUID id) = 0;
    virtual HRESULT __stdcall GetContainer(REFIID id, void** container) = 0;
    virtual HRESULT __stdcall GetDesc(D3DVOLUME_DESC8* desc) = 0;
    virtual HRESULT __stdcall LockBox(D3DLOCKED_BOX* locked, const D3DBOX* area, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockBox() = 0;
};

struct __declspec(uuid("928C088B-76B9-4C6B-A536-A590853876CD")) IDirect3DSwapChain8 : IUnknown
{
    virtual HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region) = 0;
    virtual HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** surface) = 0;
};

struct __declspec(uuid("7385E5DF-8FE8-41D5-86B6-D7B48547B6CF")) IDirect3DDevice8 : IUnknown
{
    virtual HRESULT __stdcall TestCooperativeLevel() = 0;
    virtual UINT __stdcall GetAvailableTextureMem() = 0;
    virtual HRESULT __stdcall ResourceManagerDiscardBytes(DWORD bytes) = 0;
    virtual HRESULT __stdcall GetDirect3D(IDirect3D8** direct3D) = 0;
    virtual HRESULT __stdcall GetDeviceCaps(D3DCAPS8* caps) = 0;
    virtual HRESULT __stdcall GetDisplayMode(D3DDISPLAYMODE* mode) = 0;
    virtual HRESULT __stdcall GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) = 0;
    virtual HRESULT __stdcall SetCursorProperties(UINT x, UINT y, IDirect3DSurface8* bitmap) = 0;
    virtual void __stdcall SetCursorPosition(UINT x, UINT y, DWORD flags) = 0;
    virtual BOOL __stdcall ShowCursor(BOOL show) = 0;
    virtual HRESULT __stdcall CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8* parameters, IDirect3DSwapChain8** chain) = 0;
    virtual HRESULT __stdcall Reset(D3DPRESENT_PARAMETERS8* parameters) = 0;
    virtual HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region) = 0;
    virtual HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall GetRasterStatus(D3DRASTER_STATUS* status) = 0;
    virtual void __stdcall SetGammaRamp(DWORD flags, const D3DGAMMARAMP* ramp) = 0;
    virtual void __stdcall GetGammaRamp(D3DGAMMARAMP* ramp) = 0;
    virtual HRESULT __stdcall CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DTexture8** texture) = 0;
    virtual HRESULT __stdcall CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture8** texture) = 0;
    virtual HRESULT __stdcall CreateCubeTexture(UINT size, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture8** texture) = 0;
    virtual HRESULT __stdcall CreateVertexBuffer(UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** buffer) = 0;
    virtual HRESULT __stdcall CreateIndexBuffer(UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** buffer) = 0;
    virtual HRESULT __stdcall CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, BOOL lockable, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall CreateImageSurface(UINT width, UINT height, D3DFORMAT format, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall CopyRects(IDirect3DSurface8* source, const RECT* areas, UINT count, IDirect3DSurface8* destination, const POINT* positions) = 0;
    virtual HRESULT __stdcall UpdateTexture(IDirect3DBaseTexture8* source, IDirect3DBaseTexture8* destination) = 0;
    virtual HRESULT __stdcall GetFrontBuffer(IDirect3DSurface8* destination) = 0;
    virtual HRESULT __stdcall SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth) = 0;
    virtual HRESULT __stdcall GetRenderTarget(IDirect3DSurface8** target) = 0;
    virtual HRESULT __stdcall GetDepthStencilSurface(IDirect3DSurface8** depth) = 0;
    virtual HRESULT __stdcall BeginScene() = 0;
    virtual HRESULT __stdcall EndScene() = 0;
    virtual HRESULT __stdcall Clear(DWORD count, const D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil) = 0;
    virtual HRESULT __stdcall SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall MultiplyTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall SetViewport(const D3DVIEWPORT9* viewport) = 0;
    virtual HRESULT __stdcall GetViewport(D3DVIEWPORT9* viewport) = 0;
    virtual HRESULT __stdcall SetMaterial(const D3DMATERIAL9* material) = 0;
    virtual HRESULT __stdcall GetMaterial(D3DMATERIAL9* material) = 0;
    virtual HRESULT __stdcall SetLight(DWORD index, const D3DLIGHT9* light) = 0;
    virtual HRESULT __stdcall GetLight(DWORD index, D3DLIGHT9* light) = 0;
    virtual HRESULT __stdcall LightEnable(DWORD index, BOOL enable) = 0;
    virtual HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) = 0;
    virtual HRESULT __stdcall SetClipPlane(DWORD index, const float* plane) = 0;
    virtual HRESULT __stdcall GetClipPlane(DWORD index, float* plane) = 0;
    virtual HRESULT __stdcall SetRenderState(D3DRENDERSTATETYPE type, DWORD value) = 0;
    virtual HRESULT __stdcall GetRenderState(D3DRENDERSTATETYPE type, DWORD* value) = 0;
    virtual HRESULT __stdcall BeginStateBlock() = 0;
    virtual HRESULT __stdcall EndStateBlock(DWORD* handle) = 0;
    virtual HRESULT __stdcall ApplyStateBlock(DWORD handle) = 0;
    virtual HRESULT __stdcall CaptureStateBlock(DWORD handle) = 0;
    virtual HRESULT __stdcall DeleteStateBlock(DWORD handle) = 0;
    virtual HRESULT __stdcall CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* handle) = 0;
    virtual HRESULT __stdcall SetClipStatus(const D3DCLIPSTATUS9* status) = 0;
    virtual HRESULT __stdcall GetClipStatus(D3DCLIPSTATUS9* status) = 0;
    virtual HRESULT __stdcall GetTexture(DWORD stage, IDirect3DBaseTexture8** texture) = 0;
    virtual HRESULT __stdcall SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) = 0;
    virtual HRESULT __stdcall GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) = 0;
    virtual HRESULT __stdcall SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) = 0;
    virtual HRESULT __stdcall ValidateDevice(DWORD* passes) = 0;
    virtual HRESULT __stdcall GetInfo(DWORD id, void* info, DWORD size) = 0;
    virtual HRESULT __stdcall SetPaletteEntries(UINT number, const PALETTEENTRY* entries) = 0;
    virtual HRESULT __stdcall GetPaletteEntries(UINT number, PALETTEENTRY* entries) = 0;
    virtual HRESULT __stdcall SetCurrentTexturePalette(UINT number) = 0;
    virtual HRESULT __stdcall GetCurrentTexturePalette(UINT* number) = 0;
    virtual HRESULT __stdcall DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) = 0;
    virtual HRESULT __stdcall DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT start, UINT count) = 0;
    virtual HRESULT __stdcall DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) = 0;
    virtual HRESULT __stdcall DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT count, const void* indices, D3DFORMAT format, const void* vertices, UINT stride) = 0;
    virtual HRESULT __stdcall ProcessVertices(UINT source, UINT destination, UINT count, IDirect3DVertexBuffer8* buffer, DWORD flags) = 0;
    virtual HRESULT __stdcall CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD usage) = 0;
    virtual HRESULT __stdcall SetVertexShader(DWORD handle) = 0;
    virtual HRESULT __stdcall GetVertexShader(DWORD* handle) = 0;
    virtual HRESULT __stdcall DeleteVertexShader(DWORD handle) = 0;
    virtual HRESULT __stdcall SetVertexShaderConstant(DWORD start, const void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetVertexShaderConstant(DWORD start, void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetVertexShaderDeclaration(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall GetVertexShaderFunction(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall SetStreamSource(UINT index, IDirect3DVertexBuffer8* buffer, UINT stride) = 0;
    virtual HRESULT __stdcall GetStreamSource(UINT index, IDirect3DVertexBuffer8** buffer, UINT* stride) = 0;
    virtual HRESULT __stdcall SetIndices(IDirect3DIndexBuffer8* buffer, UINT base) = 0;
    virtual HRESULT __stdcall GetIndices(IDirect3DIndexBuffer8** buffer, UINT* base) = 0;
    virtual HRESULT __stdcall CreatePixelShader(const DWORD* function, DWORD* handle) = 0;
    virtual HRESULT __stdcall SetPixelShader(DWORD handle) = 0;
    virtual HRESULT __stdcall GetPixelShader(DWORD* handle) = 0;
    virtual HRESULT __stdcall DeletePixelShader(DWORD handle) = 0;
    virtual HRESULT __stdcall SetPixelShaderConstant(DWORD start, const void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetPixelShaderConstant(DWORD start, void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetPixelShaderFunction(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall DrawRectPatch(UINT handle, const float* segments, const D3DRECTPATCH_INFO* info) = 0;
    virtual HRESULT __stdcall DrawTriPatch(UINT handle, const float* segments, const D3DTRIPATCH_INFO* info) = 0;
    virtual HRESULT __stdcall DeletePatch(UINT handle) = 0;
};

#endif
