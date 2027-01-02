/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "buffer.h"

#include <algorithm>

HRESULT BufferMemory::lock(uint offset, uint size, void** data, DWORD flags)
{
    if(!data || offset > m_size)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    *data = m_memory.get() + offset;
    const bool writes = !(flags & D3DLOCK_READONLY);
    if(writes)
        m_streamedBytes = flags & (D3DLOCK_NOOVERWRITE | D3DLOCK_DISCARD) ? m_size : 0;

    m_lockedStart = writes ? offset : m_size;
    m_lockedEnd = !writes ? 0 : size ? std::min(offset + size, m_size) : m_size;
    unlock();
    return D3D_OK;
}

void BufferMemory::unlock()
{
    // the changes count from the start and once more at the end, because another thread can draw in the meantime
    const std::lock_guard lock(g_renderer);
    m_changedStart = std::min(m_changedStart, m_lockedStart);
    m_changedEnd = std::max(m_changedEnd, m_lockedEnd);
}

ID3D11Buffer* BufferMemory::getBuffer(uint start, uint end)
{
    if(!m_buffer) {
        const CD3D11_BUFFER_DESC desc(m_size, m_binding);
        g_renderer.getDevice()->CreateBuffer(&desc, nullptr, &m_buffer);
    }

    const bool streamed = m_streamedBytes;
    m_streamedBytes -= std::min(m_streamedBytes, end - start);

    start = streamed ? std::max(start, m_changedStart) : m_changedStart;
    end = streamed ? std::min(end, m_changedEnd) : m_changedEnd;
    if(start >= end)
        return m_buffer.Get();

    const CD3D11_BOX box(start, 0, 0, end, 1, 1);
    g_renderer.getContext()->UpdateSubresource(m_buffer.Get(), 0, &box, m_memory.get() + start, 0, 0);
    if(start == m_changedStart && end == m_changedEnd) {
        m_changedStart = m_size;
        m_changedEnd = 0;
    } else if(start == m_changedStart)
        m_changedStart = end;
    else if(end == m_changedEnd)
        m_changedEnd = start;

    return m_buffer.Get();
}
