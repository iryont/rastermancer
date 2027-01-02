/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "query.h"
#include "device.h"

#include <algorithm>

Query::Query(IDirect3DDevice9* device, D3DQUERYTYPE type) : DeviceChild(device), m_type(type)
{
    // the values about the time come from the processor
    const CD3D11_QUERY_DESC desc(type == D3DQUERYTYPE_OCCLUSION ? D3D11_QUERY_OCCLUSION : D3D11_QUERY_EVENT);
    g_renderer.getDevice()->CreateQuery(&desc, &m_query);
}

HRESULT Query::Issue(DWORD flags)
{
    const std::lock_guard lock(g_renderer);
    if(flags & D3DISSUE_BEGIN && m_type == D3DQUERYTYPE_OCCLUSION) {
        m_refinement = static_cast<Device*>(m_device)->getRefinement();
        g_renderer.getContext()->Begin(m_query.Get());
        m_counting = true;
    }

    // only a query which counts pixels has to begin before it can end
    if(flags & D3DISSUE_END && (m_counting || m_type != D3DQUERYTYPE_OCCLUSION)) {
        g_renderer.getContext()->End(m_query.Get());
        m_time = std::chrono::steady_clock::now();
        m_counting = false;
        m_issued = true;
    }

    return D3D_OK;
}

HRESULT Query::GetData(void* data, DWORD size, DWORD flags)
{
    if(m_counting)
        return S_FALSE;

    UINT64 result = 0;
    if(m_issued) {
        const std::lock_guard lock(g_renderer);
        const HRESULT status = g_renderer.getContext()->GetData(m_query.Get(), &result, m_type == D3DQUERYTYPE_OCCLUSION ? sizeof(UINT64) : sizeof(BOOL), flags & D3DGETDATA_FLUSH ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(FAILED(status))
            return D3DERR_DEVICELOST;

        if(status == S_FALSE) {
            // one driver of AMD often stays silent about the visible pixels, and a game which waits for their number would hang,
            // so everything counts as visible as soon as an answer has not come in time
            static bool isDriverMute = false;
            isDriverMute |= m_type == D3DQUERYTYPE_OCCLUSION && std::chrono::steady_clock::now() - m_time > std::chrono::seconds(1);
            if(!isDriverMute || m_type != D3DQUERYTYPE_OCCLUSION)
                return S_FALSE;

            result = 1;
        }
    }

    if(m_type == D3DQUERYTYPE_OCCLUSION)
        result = (result + m_refinement - 1) / m_refinement;
    else if(m_type == D3DQUERYTYPE_TIMESTAMP)
        result = m_time.time_since_epoch().count();
    else if(m_type == D3DQUERYTYPE_TIMESTAMPFREQ)
        result = std::chrono::steady_clock::period::den;
    else if(m_type == D3DQUERYTYPE_TIMESTAMPDISJOINT)
        result = FALSE;
    else if(m_type == D3DQUERYTYPE_EVENT)
        result = TRUE;

    // a game can take a smaller number for one with 64 bits
    if(data)
        std::memcpy(data, &result, std::min<DWORD>(size, sizeof(result)));

    return S_OK;
}
