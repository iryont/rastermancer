/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef QUERY_H
#define QUERY_H

#include "devicechild.h"
#include <core/renderer.h>

#include <chrono>

// asks the graphics card how far it is or how many pixels it has drawn
class Query : public DeviceChild<IDirect3DQuery9>
{
public:
    Query(IDirect3DDevice9* device, D3DQUERYTYPE type);

    static bool isSupported(D3DQUERYTYPE type) { return type == D3DQUERYTYPE_EVENT || type == D3DQUERYTYPE_OCCLUSION || type == D3DQUERYTYPE_TIMESTAMP || type == D3DQUERYTYPE_TIMESTAMPFREQ || type == D3DQUERYTYPE_TIMESTAMPDISJOINT; }

    D3DQUERYTYPE __stdcall GetType() override { return m_type; }
    DWORD __stdcall GetDataSize() override { return m_type == D3DQUERYTYPE_TIMESTAMP || m_type == D3DQUERYTYPE_TIMESTAMPFREQ ? sizeof(UINT64) : sizeof(DWORD); }
    HRESULT __stdcall Issue(DWORD flags) override;
    HRESULT __stdcall GetData(void* data, DWORD size, DWORD flags) override;

private:
    D3DQUERYTYPE m_type;
    ComPtr<ID3D11Query> m_query;
    bool m_counting = false; // the pixels between the begin and the end
    bool m_issued = false;
    std::chrono::steady_clock::time_point m_time; // when the query has ended
    uint m_refinement = 1; // samples of the graphics card which make one of the game
};

#endif
