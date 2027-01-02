/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICE_H
#define DEVICE_H

#include "devicestate.h"
#include "swapchain.h"
#include "videodevice.h"
#include <core/comobject.h>
#include <core/systemhook.h>

class Direct3D;

// draws with Direct3D 11 what a game asks Direct3D 9 for
class Device : public ComObject<IDirect3DDevice9Ex, IID_IDirect3DDevice9>, public Wrappable
{
public:
    static constexpr uint TARGET_COUNT = 4;

    Device(Direct3D* direct3D, const D3DDEVICE_CREATION_PARAMETERS& creation);
    ~Device() override;

    // sets the thread of the game to single precision and turns the exceptions of its calculations off, as the originals do it,
    // some games divide by zero and only go on for this reason
    static void setPrecision();
    // version 8 sets the number which is added to the indices together with them
    HRESULT setIndices(IDirect3DIndexBuffer9* buffer, uint baseVertex);
    // draws the vertices of the state with indices from the memory of the game, which only the versions before 8 do
    HRESULT drawIndexed(D3DPRIMITIVETYPE type, uint baseVertex, std::span<const uint16> indices);

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;

    HRESULT __stdcall TestCooperativeLevel() override { return D3D_OK; }
    UINT __stdcall GetAvailableTextureMem() override { return 512 << 20; }
    HRESULT __stdcall EvictManagedResources() override { return D3D_OK; }
    HRESULT __stdcall GetDirect3D(IDirect3D9** direct3D) override;
    HRESULT __stdcall GetDeviceCaps(D3DCAPS9* caps) override;
    HRESULT __stdcall GetDisplayMode(UINT, D3DDISPLAYMODE* mode) override { return m_chain->GetDisplayMode(mode); }
    HRESULT __stdcall GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) override;
    HRESULT __stdcall SetCursorProperties(UINT x, UINT y, IDirect3DSurface9* bitmap) override;
    void __stdcall SetCursorPosition(int x, int y, DWORD) override { systemhook::setCursorPos(x, y); }
    BOOL __stdcall ShowCursor(BOOL show) override;

    HRESULT __stdcall CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* parameters, IDirect3DSwapChain9** chain) override;
    HRESULT __stdcall GetSwapChain(UINT index, IDirect3DSwapChain9** chain) override;
    UINT __stdcall GetNumberOfSwapChains() override { return 1; }
    HRESULT __stdcall Reset(D3DPRESENT_PARAMETERS* parameters) override;
    HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region) override { return m_chain->Present(source, destination, window, region, 0); }
    HRESULT __stdcall GetBackBuffer(UINT, UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** surface) override { return m_chain->GetBackBuffer(index, type, surface); }
    HRESULT __stdcall GetRasterStatus(UINT, D3DRASTER_STATUS* status) override { return m_chain->GetRasterStatus(status); }
    HRESULT __stdcall SetDialogBoxMode(BOOL) override { return D3D_OK; }
    void __stdcall SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP* ramp) override { m_chain->setGammaRamp(*ramp); }
    void __stdcall GetGammaRamp(UINT, D3DGAMMARAMP* ramp) override { *ramp = m_chain->getGammaRamp(); }

    HRESULT __stdcall CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** texture, HANDLE*) override;
    HRESULT __stdcall CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture9** texture, HANDLE*) override;
    HRESULT __stdcall CreateCubeTexture(UINT size, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture9** texture, HANDLE*) override;
    HRESULT __stdcall CreateVertexBuffer(UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** buffer, HANDLE*) override;
    HRESULT __stdcall CreateIndexBuffer(UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** buffer, HANDLE*) override;
    HRESULT __stdcall CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD, BOOL, IDirect3DSurface9** surface, HANDLE*) override { return createSurface(width, height, format, samples, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, surface); }
    HRESULT __stdcall CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD, BOOL, IDirect3DSurface9** surface, HANDLE*) override { return createSurface(width, height, format, samples, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, surface); }
    HRESULT __stdcall CreateOffscreenPlainSurface(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface, HANDLE*) override { return createSurface(width, height, format, D3DMULTISAMPLE_NONE, 0, pool, surface); }

    HRESULT __stdcall UpdateSurface(IDirect3DSurface9* source, const RECT* sourceArea, IDirect3DSurface9* destination, const POINT* position) override;
    HRESULT __stdcall UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination) override;
    HRESULT __stdcall GetRenderTargetData(IDirect3DSurface9* source, IDirect3DSurface9* destination) override;
    HRESULT __stdcall GetFrontBufferData(UINT, IDirect3DSurface9* destination) override { return m_chain->GetFrontBufferData(destination); }
    HRESULT __stdcall StretchRect(IDirect3DSurface9* source, const RECT* sourceArea, IDirect3DSurface9* destination, const RECT* area, D3DTEXTUREFILTERTYPE filter) override;
    HRESULT __stdcall ColorFill(IDirect3DSurface9* surface, const RECT* area, D3DCOLOR color) override;

    HRESULT __stdcall SetRenderTarget(DWORD index, IDirect3DSurface9* surface) override;
    HRESULT __stdcall GetRenderTarget(DWORD index, IDirect3DSurface9** surface) override;
    HRESULT __stdcall SetDepthStencilSurface(IDirect3DSurface9* surface) override;
    HRESULT __stdcall GetDepthStencilSurface(IDirect3DSurface9** surface) override;
    HRESULT __stdcall BeginScene() override { return D3D_OK; }
    HRESULT __stdcall EndScene() override { return D3D_OK; }
    HRESULT __stdcall Clear(DWORD count, const D3DRECT* areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override;

    HRESULT __stdcall SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) override;
    HRESULT __stdcall GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix) override;
    HRESULT __stdcall MultiplyTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) override;
    HRESULT __stdcall SetViewport(const D3DVIEWPORT9* viewport) override;
    HRESULT __stdcall GetViewport(D3DVIEWPORT9* viewport) override;
    HRESULT __stdcall SetMaterial(const D3DMATERIAL9* material) override;
    HRESULT __stdcall GetMaterial(D3DMATERIAL9* material) override;
    HRESULT __stdcall SetLight(DWORD index, const D3DLIGHT9* light) override;
    HRESULT __stdcall GetLight(DWORD index, D3DLIGHT9* light) override;
    HRESULT __stdcall LightEnable(DWORD index, BOOL enable) override;
    HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) override;
    HRESULT __stdcall SetClipPlane(DWORD index, const float* plane) override;
    HRESULT __stdcall GetClipPlane(DWORD index, float* plane) override;
    HRESULT __stdcall SetRenderState(D3DRENDERSTATETYPE type, DWORD value) override;
    HRESULT __stdcall GetRenderState(D3DRENDERSTATETYPE type, DWORD* value) override;
    HRESULT __stdcall CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** block) override;
    HRESULT __stdcall BeginStateBlock() override;
    HRESULT __stdcall EndStateBlock(IDirect3DStateBlock9** block) override;
    HRESULT __stdcall SetClipStatus(const D3DCLIPSTATUS9*) override { return D3D_OK; }
    HRESULT __stdcall GetClipStatus(D3DCLIPSTATUS9* status) override;
    HRESULT __stdcall GetTexture(DWORD sampler, IDirect3DBaseTexture9** texture) override;
    HRESULT __stdcall SetTexture(DWORD sampler, IDirect3DBaseTexture9* texture) override;
    HRESULT __stdcall GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) override;
    HRESULT __stdcall SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override;
    HRESULT __stdcall GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) override;
    HRESULT __stdcall SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) override;
    HRESULT __stdcall ValidateDevice(DWORD* passes) override;
    HRESULT __stdcall SetPaletteEntries(UINT number, const PALETTEENTRY* entries) override;
    HRESULT __stdcall GetPaletteEntries(UINT number, PALETTEENTRY* entries) override;
    HRESULT __stdcall SetCurrentTexturePalette(UINT number) override;
    HRESULT __stdcall GetCurrentTexturePalette(UINT* number) override;
    HRESULT __stdcall SetScissorRect(const RECT* area) override;
    HRESULT __stdcall GetScissorRect(RECT* area) override;
    HRESULT __stdcall SetSoftwareVertexProcessing(BOOL) override { return D3D_OK; }
    BOOL __stdcall GetSoftwareVertexProcessing() override { return FALSE; }
    HRESULT __stdcall SetNPatchMode(float) override { return D3D_OK; }
    float __stdcall GetNPatchMode() override { return 0.0f; }

    HRESULT __stdcall DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) override;
    HRESULT __stdcall DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT base, UINT, UINT, UINT start, UINT count) override;
    HRESULT __stdcall DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) override;
    HRESULT __stdcall DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT firstVertex, UINT vertexCount, UINT count, const void* indices, D3DFORMAT format, const void* vertices, UINT stride) override;
    HRESULT __stdcall ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer9*, IDirect3DVertexDeclaration9*, DWORD) override { return D3DERR_INVALIDCALL; }
    HRESULT __stdcall DrawRectPatch(UINT, const float*, const D3DRECTPATCH_INFO*) override { return D3DERR_INVALIDCALL; }
    HRESULT __stdcall DrawTriPatch(UINT, const float*, const D3DTRIPATCH_INFO*) override { return D3DERR_INVALIDCALL; }
    HRESULT __stdcall DeletePatch(UINT) override { return D3DERR_INVALIDCALL; }

    HRESULT __stdcall CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** declaration) override;
    HRESULT __stdcall SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration) override;
    HRESULT __stdcall GetVertexDeclaration(IDirect3DVertexDeclaration9** declaration) override;
    HRESULT __stdcall SetFVF(DWORD fvf) override;
    HRESULT __stdcall GetFVF(DWORD* fvf) override;
    HRESULT __stdcall CreateVertexShader(const DWORD* function, IDirect3DVertexShader9** shader) override;
    HRESULT __stdcall SetVertexShader(IDirect3DVertexShader9* shader) override;
    HRESULT __stdcall GetVertexShader(IDirect3DVertexShader9** shader) override;
    HRESULT __stdcall CreatePixelShader(const DWORD* function, IDirect3DPixelShader9** shader) override;
    HRESULT __stdcall SetPixelShader(IDirect3DPixelShader9* shader) override;
    HRESULT __stdcall GetPixelShader(IDirect3DPixelShader9** shader) override;

    HRESULT __stdcall SetVertexShaderConstantF(UINT start, const float* data, UINT count) override;
    HRESULT __stdcall GetVertexShaderConstantF(UINT start, float* data, UINT count) override;
    HRESULT __stdcall SetVertexShaderConstantI(UINT start, const int* data, UINT count) override;
    HRESULT __stdcall GetVertexShaderConstantI(UINT start, int* data, UINT count) override;
    HRESULT __stdcall SetVertexShaderConstantB(UINT start, const BOOL* data, UINT count) override;
    HRESULT __stdcall GetVertexShaderConstantB(UINT start, BOOL* data, UINT count) override;
    HRESULT __stdcall SetPixelShaderConstantF(UINT start, const float* data, UINT count) override;
    HRESULT __stdcall GetPixelShaderConstantF(UINT start, float* data, UINT count) override;
    HRESULT __stdcall SetPixelShaderConstantI(UINT start, const int* data, UINT count) override;
    HRESULT __stdcall GetPixelShaderConstantI(UINT start, int* data, UINT count) override;
    HRESULT __stdcall SetPixelShaderConstantB(UINT start, const BOOL* data, UINT count) override;
    HRESULT __stdcall GetPixelShaderConstantB(UINT start, BOOL* data, UINT count) override;

    HRESULT __stdcall SetStreamSource(UINT index, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) override;
    HRESULT __stdcall GetStreamSource(UINT index, IDirect3DVertexBuffer9** buffer, UINT* offset, UINT* stride) override;
    HRESULT __stdcall SetStreamSourceFreq(UINT index, UINT frequency) override;
    HRESULT __stdcall GetStreamSourceFreq(UINT index, UINT* frequency) override;
    HRESULT __stdcall SetIndices(IDirect3DIndexBuffer9* buffer) override { return setIndices(buffer, 0); }
    HRESULT __stdcall GetIndices(IDirect3DIndexBuffer9** buffer) override;
    HRESULT __stdcall CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** query) override;

    // the methods of the extended interface
    HRESULT __stdcall SetConvolutionMonoKernel(UINT, UINT, float*, float*) override { return D3DERR_INVALIDCALL; }
    HRESULT __stdcall ComposeRects(IDirect3DSurface9*, IDirect3DSurface9*, IDirect3DVertexBuffer9*, UINT, IDirect3DVertexBuffer9*, D3DCOMPOSERECTSOP, int, int) override { return D3DERR_INVALIDCALL; }
    HRESULT __stdcall PresentEx(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region, DWORD flags) override { return m_chain->Present(source, destination, window, region, flags); }
    HRESULT __stdcall GetGPUThreadPriority(INT* priority) override;
    HRESULT __stdcall SetGPUThreadPriority(INT) override { return D3D_OK; }
    HRESULT __stdcall WaitForVBlank(UINT) override { return D3D_OK; }
    HRESULT __stdcall CheckResourceResidency(IDirect3DResource9**, UINT32) override { return D3D_OK; }
    HRESULT __stdcall SetMaximumFrameLatency(UINT) override { return D3D_OK; }
    HRESULT __stdcall GetMaximumFrameLatency(UINT* latency) override;
    HRESULT __stdcall CheckDeviceState(HWND) override { return D3D_OK; }
    HRESULT __stdcall CreateRenderTargetEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD quality, BOOL lockable, IDirect3DSurface9** surface, HANDLE* handle, DWORD) override { return CreateRenderTarget(width, height, format, samples, quality, lockable, surface, handle); }
    HRESULT __stdcall CreateOffscreenPlainSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface, HANDLE* handle, DWORD) override { return CreateOffscreenPlainSurface(width, height, format, pool, surface, handle); }
    HRESULT __stdcall CreateDepthStencilSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD quality, BOOL discard, IDirect3DSurface9** surface, HANDLE* handle, DWORD) override { return CreateDepthStencilSurface(width, height, format, samples, quality, discard, surface, handle); }
    HRESULT __stdcall ResetEx(D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX*) override { return createBuffers(parameters); }
    HRESULT __stdcall GetDisplayModeEx(UINT chain, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) override;

    // returns the declaration which stands for flags
    VertexDeclaration& getDeclaration(DWORD fvf);
    // returns how many samples of the current target make one which the game knows
    uint getRefinement() const;
    DeviceState& getState() { return m_state; }
    // returns the size of the drawn images as a multiple of those which the game knows
    uint getScale() const { return m_chain ? m_chain->getBuffer()->getPixels().getDesc().scale : 1; }

private:
    // parts of the state which have to be handed to the graphics card again
    enum Change : uint
    {
        CHANGED_TARGETS = 1 << 0,
        CHANGED_BLENDING = 1 << 1,
        CHANGED_DEPTH = 1 << 2, // and stencil
        CHANGED_RASTERIZER = 1 << 3,
        CHANGED_SAMPLERS = 1 << 4,
        CHANGED_LAYOUT = 1 << 5, // of the vertices, with the vertex shader which reads them
        CHANGED_VERTEX = 1 << 6, // constants of the vertex shader
        CHANGED_PIXEL = 1 << 7, // the pixel shader and its constants
        CHANGED_ALL = (1 << 8) - 1,
    };

    // a call of the game in the form which Direct3D 11 needs
    struct Draw
    {
        D3DPRIMITIVETYPE type;
        uint count; // of the vertices or of the indices
        uint start = 0;
        int base = 0;
        // the vertices which the call reads as far as that is known
        uint firstVertex = 0;
        uint lastVertex = UINT_MAX;
        // vertices and indices which do not come from the buffers of the state
        ID3D11Buffer* vertices = nullptr;
        const uint8* memory = nullptr; // where the game has these vertices
        uint vertexStride = 0;
        uint vertexOffset = 0;
        ID3D11Buffer* indices = nullptr;
        DXGI_FORMAT indexFormat = DXGI_FORMAT_UNKNOWN;
        uint indexOffset = 0;
    };

    // what differs between the kinds of primitives
    struct DrawMode
    {
        bool operator==(const DrawMode&) const = default;

        bool points = false; // become squares
        bool wideLines = false; // become rectangles as wide as a pixel of the game, which has several ones or samples in a refined image
        bool keepsCorners = false; // stay at the edges of the pixels of a refined image
    };

    // every sampler has a slot for each kind of texture, those of the vertex shader follow the ones of the pixel shader
    static constexpr uint VERTEX_VIEW = 48;
    typedef std::array<ID3D11ShaderResourceView*, 2 * VERTEX_VIEW> ViewList;

    // returns what depends on a render state
    static uint getChanges(D3DRENDERSTATETYPE type);

    // creates the buffers which belong to the window
    HRESULT createBuffers(D3DPRESENT_PARAMETERS* parameters);
    // returns the state in which a setter changes the value with the key, the changes tell what depends on it
    DeviceState& change(const StateKey& key, uint changes);
    template<typename T, size_t N>
    HRESULT setConstants(StateKind kind, std::array<T, N>& values, uint start, const void* data, uint count);
    HRESULT createSurface(uint width, uint height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD usage, D3DPOOL pool, IDirect3DSurface9** surface);

    // looks for the vertices which the indices use when a buffer or their distances need that,
    // what the game tells about them can be wrong
    void findVertices(Draw& call, const void* indices, bool wide) const;
    // hands vertices from memory to the graphics card, they take the place of the first stream
    void streamVertices(Draw& call, const void* vertices, uint count);
    // hands indices from memory to the graphics card and turns a fan into single triangles, because Direct3D 11 has no fans,
    // one without indices has consecutive vertices
    void streamIndices(Draw& call, const void* indices = nullptr, bool wide = false);
    HRESULT draw(const Draw& call);
    DrawMode getMode(const Draw& call) const;
    // tells whether the transformed vertices are all as far away as the first one, which makes them a picture
    bool hasEqualDistances(const Draw& call) const;
    // returns how many times the vertices are drawn
    uint bindStreams(const Draw& call);
    void bindVertexShader();
    void bindTargets(ID3D11DepthStencilView* depth);
    void bindBlending();
    void bindDepth();
    void bindRasterizer();
    void bindSamplers();
    // returns the views of the textures with their newest images
    ViewList updateTextures();
    void bindViews(const ViewList& views);
    // returns the depth buffer for the first target, whose memory is outdated after the next draw
    ID3D11DepthStencilView* useDepth();
    // returns the area which the viewport and the scissor leave
    RECT getVisibleArea() const;
    void bindVertexConstants();
    void bindPixelShader();
    // clears the whole targets and the whole depth buffer, which leaves everything that is bound as it is
    void clearImages(DWORD flags, D3DCOLOR color, float z, DWORD stencil);
    // returns the state which the setters change, that of a block while the game records one
    DeviceState& getChangedState() { return m_recorded ? m_recorded->getState() : m_state; }

    ComPtr<Direct3D> m_direct3D;
    D3DDEVICE_CREATION_PARAMETERS m_creation;
    VideoDevice m_videoDevice{*this};
    DeviceState m_state;
    uint m_changes = CHANGED_ALL;
    DrawMode m_mode;
    ComPtr<StateBlock> m_recorded;
    Use<SwapChain> m_chain;
    Use<Surface> m_targets[TARGET_COUNT];
    Use<Surface> m_depth;
    std::map<DWORD, Use<VertexDeclaration>> m_declarations; // those which stand for flags
    std::map<uint, Pixels::ColorTable> m_palettes;
    ViewList m_views = {}; // which are bound
    StreamBuffer m_streamedVertices = D3D11_BIND_VERTEX_BUFFER;
    StreamBuffer m_streamedIndices = D3D11_BIND_INDEX_BUFFER;
    ComPtr<ID3D11Buffer> m_defaults; // values for inputs which the vertices do not have
    ComPtr<ID3D11GeometryShader> m_lineShader;
    ComPtr<ID3D11VertexShader> m_vertexShader; // of the fixed pipeline
    ComPtr<ID3D11PixelShader> m_pixelShader;
    HCURSOR m_cursor = nullptr;
};

#endif
