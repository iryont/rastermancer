/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef EXECUTEBUFFER_H
#define EXECUTEBUFFER_H

#include "direct3d7.h"
#include <core/comobject.h>
#include <core/types.h>

#include <vector>

class Device7;

// vertices together with instructions for the device, which is the only way of version 1 to draw
class ExecuteBuffer1 final : public ComObject<d3d7::IDirect3DExecuteBuffer, d3d7::IID_IDirect3DExecuteBuffer>
{
public:
    ExecuteBuffer1(const d3d7::D3DEXECUTEBUFFERDESC& desc);

    HRESULT __stdcall Initialize(d3d7::IDirect3DDevice*, d3d7::D3DEXECUTEBUFFERDESC*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall Lock(d3d7::D3DEXECUTEBUFFERDESC* desc) override;
    HRESULT __stdcall Unlock() override { return D3D_OK; }
    HRESULT __stdcall SetExecuteData(d3d7::D3DEXECUTEDATA* data) override;
    HRESULT __stdcall GetExecuteData(d3d7::D3DEXECUTEDATA* data) override;
    HRESULT __stdcall Validate(DWORD*, d3d7::LPD3DVALIDATECALLBACK, void*, DWORD) override { return DDERR_UNSUPPORTED; }
    HRESULT __stdcall Optimize(DWORD) override { return DDERR_UNSUPPORTED; }

    HRESULT execute(Device7& device);

private:
    std::vector<uint8> m_ownMemory; // empty when the game brings its own
    uint8* m_memory;
    DWORD m_size;
    d3d7::D3DEXECUTEDATA m_data = {sizeof(m_data)};
};

#endif
