/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "vertexbuffer7.h"
#include "device7.h"
#include "directdraw.h"
#include "vertexprocessing.h"

VertexBuffer7::VertexBuffer7(DirectDraw& directDraw, const d3d7::D3DVERTEXBUFFERDESC& desc) : m_directDraw(&directDraw), m_desc(desc), m_stride(directDraw.getDevice()->getDeclaration(desc.dwFVF).getStride())
{
    m_native.attach(new VertexBuffer(directDraw.getDevice(), {
        .Format = D3DFMT_VERTEXDATA,
        .Type = D3DRTYPE_VERTEXBUFFER,
        .Usage = 0,
        .Pool = D3DPOOL_DEFAULT,
        .Size = m_desc.dwNumVertices * m_stride,
        .FVF = m_desc.dwFVF,
    }));
}

VertexBuffer7::~VertexBuffer7() = default;

HRESULT VertexBuffer7::QueryInterface(REFIID id, void** object)
{
    if(id != d3d7::IID_IDirect3DVertexBuffer)
        return ComObject::QueryInterface(id, object);

    *object = static_cast<d3d7::IDirect3DVertexBuffer*>(this);
    AddRef();
    return S_OK;
}

HRESULT VertexBuffer7::Lock(DWORD flags, void** data, DWORD* size)
{
    if(size)
        *size = m_native->getDesc().Size;

    // these flags have the same numbers in Direct3D 9
    return m_native->Lock(0, 0, data, flags & (DDLOCK_READONLY | DDLOCK_DISCARDCONTENTS | DDLOCK_NOOVERWRITE));
}

HRESULT VertexBuffer7::ProcessVertices(DWORD operation, DWORD start, DWORD count, d3d7::IDirect3DVertexBuffer7* source, DWORD first, d3d7::IDirect3DDevice7* device, DWORD flags)
{
    return process(operation, start, count, *static_cast<VertexBuffer7*>(source), first, DeviceInterface<Direct3DTypes7>::getDevice(device), flags);
}

HRESULT VertexBuffer7::ProcessVertices(DWORD operation, DWORD start, DWORD count, d3d7::IDirect3DVertexBuffer* source, DWORD first, d3d7::IDirect3DDevice3* device, DWORD flags)
{
    return process(operation, start, count, *static_cast<VertexBuffer7*>(source), first, DeviceInterface<Direct3DTypes3>::getDevice(device), flags);
}

HRESULT VertexBuffer7::process(DWORD operation, DWORD start, DWORD count, const VertexBuffer7& source, DWORD first, Device7& device, DWORD flags)
{
    const std::lock_guard lock(g_renderer);
    void* data = nullptr;

    // a lock counts its part as changed at once, so nothing has to end it
    m_native->Lock(start * m_stride, count * m_stride, &data, 0);
    device.prepareLighting(source.getFvf(), 0);
    vertexprocessing::processVertices(device.getNative(), operation & D3DVOP_LIGHT, source.getFvf(), source.m_native->getData() + first * source.m_stride, getFvf(), static_cast<uint8*>(data), count, !(flags & D3DPV_DONOTCOPYDATA));
    return D3D_OK;
}

HRESULT VertexBuffer7::GetVertexBufferDesc(d3d7::D3DVERTEXBUFFERDESC* desc)
{
    *desc = m_desc;
    return D3D_OK;
}
