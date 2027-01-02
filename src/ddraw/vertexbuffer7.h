/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VERTEXBUFFER7_H
#define VERTEXBUFFER7_H

#include "direct3d7.h"
#include <core/comobject.h>
#include <d3d9/buffer.h>

class Device7;
class DirectDraw;

// vertices which a game keeps for several draws
class VertexBuffer7 final : public ComObject<d3d7::IDirect3DVertexBuffer7, d3d7::IID_IDirect3DVertexBuffer7>, public d3d7::IDirect3DVertexBuffer
{
public:
    VertexBuffer7(DirectDraw& directDraw, const d3d7::D3DVERTEXBUFFERDESC& desc);
    ~VertexBuffer7() override;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;
    ULONG __stdcall AddRef() override { return ComObject::AddRef(); }
    ULONG __stdcall Release() override { return ComObject::Release(); }

    HRESULT __stdcall Lock(DWORD flags, void** data, DWORD* size) override;
    HRESULT __stdcall Unlock() override { return m_native->Unlock(); }
    HRESULT __stdcall ProcessVertices(DWORD operation, DWORD start, DWORD count, d3d7::IDirect3DVertexBuffer7* source, DWORD first, d3d7::IDirect3DDevice7* device, DWORD flags) override;
    HRESULT __stdcall ProcessVertices(DWORD operation, DWORD start, DWORD count, d3d7::IDirect3DVertexBuffer* source, DWORD first, d3d7::IDirect3DDevice3* device, DWORD flags) override;
    HRESULT __stdcall ProcessVerticesStrided(DWORD, DWORD, DWORD, d3d7::D3DDRAWPRIMITIVESTRIDEDDATA*, DWORD, d3d7::IDirect3DDevice7*, DWORD) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall GetVertexBufferDesc(d3d7::D3DVERTEXBUFFERDESC* desc) override;
    HRESULT __stdcall Optimize(d3d7::IDirect3DDevice7*, DWORD) override { return D3D_OK; }
    HRESULT __stdcall Optimize(d3d7::IDirect3DDevice3*, DWORD) override { return D3D_OK; }

    VertexBuffer& getNative() const { return *m_native.get(); }
    DWORD getFvf() const { return m_desc.dwFVF; }

private:
    HRESULT process(DWORD operation, DWORD start, DWORD count, const VertexBuffer7& source, DWORD first, Device7& device, DWORD flags);

    ComPtr<DirectDraw> m_directDraw;
    d3d7::D3DVERTEXBUFFERDESC m_desc;
    uint m_stride;
    Use<VertexBuffer> m_native;
};

#endif
