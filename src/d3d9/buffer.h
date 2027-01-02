/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef BUFFER_H
#define BUFFER_H

#include "devicechild.h"
#include <core/renderer.h>

#include <memory>

// memory of vertices or indices with a copy on the graphics card, which gets the changes when it is used
class BufferMemory
{
public:
    BufferMemory(uint size, D3D11_BIND_FLAG binding) : m_memory(std::make_unique<uint8[]>(size + MEMORY_RESERVE)), m_size(size), m_binding(binding), m_changedEnd(size) { }

    HRESULT lock(uint offset, uint size, void** data, DWORD flags);
    void unlock();
    // returns the buffer with the changes between two offsets, further ones can stay for later
    ID3D11Buffer* getBuffer(uint start = 0, uint end = UINT_MAX);
    const uint8* getData() const { return m_memory.get(); }
    // tells that it helps to know which part a draw call reads
    bool isStreamed() const { return m_streamedBytes && m_changedStart < m_changedEnd; }

private:
    std::unique_ptr<uint8[]> m_memory;
    uint m_size;
    D3D11_BIND_FLAG m_binding;
    ComPtr<ID3D11Buffer> m_buffer;
    uint m_changedStart = 0;
    uint m_changedEnd;
    uint m_lockedStart = 0; // the part which the game writes to
    uint m_lockedEnd = 0;
    // a game which fills the buffer piece by piece often locks much more than a piece, so the draw calls only get what they read,
    // but after this many bytes everything follows at once, because the calls read the same pieces again
    uint m_streamedBytes = 0;
};

// vertices or indices, which only differ in their description
template<typename Interface, typename Desc, D3D11_BIND_FLAG Binding>
class Buffer : public Resource<Interface>, public BufferMemory
{
public:
    Buffer(IDirect3DDevice9* device, const Desc& desc) : Resource<Interface>(device), BufferMemory(desc.Size, Binding), m_desc(desc) { }

    D3DRESOURCETYPE __stdcall GetType() override { return m_desc.Type; }
    HRESULT __stdcall Lock(UINT offset, UINT size, void** data, DWORD flags) override { return lock(offset, size, data, flags); }
    HRESULT __stdcall Unlock() override {
        unlock();
        return D3D_OK;
    }
    HRESULT __stdcall GetDesc(Desc* desc) override {
        *desc = m_desc;
        return D3D_OK;
    }

    const Desc& getDesc() const { return m_desc; }

private:
    Desc m_desc;
};

typedef Buffer<IDirect3DVertexBuffer9, D3DVERTEXBUFFER_DESC, D3D11_BIND_VERTEX_BUFFER> VertexBuffer;
typedef Buffer<IDirect3DIndexBuffer9, D3DINDEXBUFFER_DESC, D3D11_BIND_INDEX_BUFFER> IndexBuffer;

#endif
