/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICE7_H
#define DEVICE7_H

#include "deviceinterface.h"
#include "surface7.h"
#include "viewport3.h"
#include <d3d9/device.h>

// a device with everything which the versions of its interface share, it translates the calls into those of Direct3D 9
class Device7
{
public:
    // the version decides about a few rules, the identifier of the device makes no difference for the graphics card
    Device7(DirectDraw& directDraw, Surface7& target, const GUID& id, DWORD version);
    ~Device7();

    // tell the game which devices there are and what they can do
    static d3d7::D3DDEVICEDESC7 createDesc(const GUID& id);
    static d3d7::D3DDEVICEDESC createOldDesc(const GUID& id, bool hardware, DWORD version);
    static bool isDevice(const GUID& id);

    HRESULT QueryInterface(REFIID id, void** object);
    ULONG AddRef() { return ++m_references; }
    ULONG Release();

    HRESULT setRenderTarget(Surface7* target);
    // finds the depth buffer which is attached to the target, a game can exchange it between two images
    void updateDepth();
    HRESULT clear(std::span<const D3DRECT> areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil);

    // the numbers of the states contain those which Direct3D 9 does not have any more
    HRESULT setRenderState(DWORD type, DWORD value);
    HRESULT setStageState(DWORD stage, DWORD type, DWORD value);
    HRESULT getStageState(DWORD stage, DWORD type, DWORD* value) const;
    HRESULT setLightState(DWORD type, DWORD value);
    HRESULT getLightState(DWORD type, DWORD* value) const;
    HRESULT setTexture(DWORD stage, Surface7* texture);
    Surface7* getTexture(DWORD stage) const;
    HRESULT setTransform(DWORD type, const D3DMATRIX* matrix);
    HRESULT getTransform(DWORD type, D3DMATRIX* matrix) const;
    HRESULT multiplyTransform(DWORD type, const D3DMATRIX* matrix);

    HRESULT addViewport(Viewport3* viewport);
    HRESULT deleteViewport(Viewport3* viewport);
    HRESULT setCurrentViewport(Viewport3* viewport);
    void viewportChanged(const Viewport3& viewport);

    // selects the material for vertices with the given flags and returns the state of their lighting
    DWORD prepareLighting(DWORD fvf, DWORD flags);
    // sets what vertices with the given flags need to be drawn
    void prepare(DWORD fvf, DWORD flags);
    // draw vertices from memory, whose flags tell what they contain
    HRESULT draw(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, const void* vertices, DWORD vertexCount, DWORD flags, std::span<const WORD> indices = {});
    HRESULT drawStrided(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, const d3d7::D3DDRAWPRIMITIVESTRIDEDDATA& data, DWORD vertexCount, DWORD flags, std::span<const WORD> indices = {});
    HRESULT drawBuffer(d3d7::D3DPRIMITIVETYPE type, VertexBuffer7& buffer, DWORD start, DWORD vertexCount, DWORD flags, std::span<const WORD> indices = {});

    // collect the vertices which the game passes one by one
    HRESULT begin(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, DWORD flags, std::vector<uint8> vertices = {});
    HRESULT addVertex(const void* vertex);
    HRESULT addIndex(WORD index);
    HRESULT end();

    HRESULT createMatrix(DWORD* handle);
    HRESULT deleteMatrix(DWORD handle) { return m_matrices.erase(handle) ? D3D_OK : DDERR_INVALIDPARAMS; }
    const D3DMATRIX* findMatrix(DWORD handle) const;
    // a matrix which a transform uses stays connected to it
    HRESULT setMatrix(DWORD handle, const D3DMATRIX* matrix);
    void useMatrix(DWORD transform, DWORD handle);

    HRESULT addStateBlock(IDirect3DStateBlock9* block, DWORD* handle);
    HRESULT applyStateBlock(DWORD handle);
    HRESULT captureStateBlock(DWORD handle);
    HRESULT deleteStateBlock(DWORD handle) { return m_blocks.erase(handle) ? D3D_OK : D3DERR_INVALIDCALL; }

    template<typename Types>
    typename Types::DeviceInterface* getInterface() { return &std::get<DeviceInterface<Types>>(m_interfaces); }
    DirectDraw& getDirectDraw() const { return *m_directDraw.Get(); }
    Device& getNative() const { return *m_native.Get(); }
    Surface7* getRenderTarget() const { return m_target.Get(); }
    Viewport3* getCurrentViewport() const { return m_viewport; }
    const std::vector<ComPtr<Viewport3>>& getViewports() const { return m_viewports; }
    const GUID& getId() const { return m_id; }
    HRESULT getRenderState(DWORD type, DWORD* value) const { return m_native->GetRenderState(static_cast<D3DRENDERSTATETYPE>(type), value); }

private:
    struct Batch
    {
        d3d7::D3DPRIMITIVETYPE type;
        DWORD fvf;
        DWORD flags;
        uint stride;
        std::vector<uint8> vertices;
        std::vector<WORD> indices;
    };

    // sets the operations of the first stage which a blend mode of the first versions stands for
    void updateBlending();
    // hands the projection of the game over, combined with the clip volume of the viewport
    void updateProjection();
    void updateLights();
    // tells that the blend mode hides a state of the game
    bool isHidden(DWORD stage, DWORD type) const { return m_hiddenStage && stage == 0 && type <= D3DTSS_ALPHAARG2; }

    std::atomic<ULONG> m_references = 1;
    ComPtr<DirectDraw> m_directDraw;
    ComPtr<Device> m_native;
    GUID m_id;
    DWORD m_version;
    std::tuple<DeviceInterface<Direct3DTypes1>, DeviceInterface<Direct3DTypes2>, DeviceInterface<Direct3DTypes3>, DeviceInterface<Direct3DTypes7>> m_interfaces;
    ComPtr<Surface7> m_target;
    std::map<DWORD, ComPtr<Surface7>> m_textures; // which stay alive while the device uses them
    std::vector<ComPtr<Viewport3>> m_viewports;
    Viewport3* m_viewport = nullptr;
    std::optional<std::array<DWORD, 33>> m_hiddenStage; // the first stage as the game has set it, while a blend mode takes its place
    D3DMATRIX m_projection; // of the game
    DWORD m_material = 0; // handle
    Batch m_batch = {};
    std::map<DWORD, D3DMATRIX> m_matrices;
    std::map<DWORD, DWORD> m_usedMatrices; // handles by the transforms which use them
    std::map<DWORD, Use<StateBlock>> m_blocks;
    DWORD m_lastHandle = 0; // of the matrices and the blocks
};

#endif
