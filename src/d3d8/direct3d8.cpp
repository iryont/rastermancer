/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "direct3d8.h"
#include "device8.h"

// the modes for both kinds of desktops follow each other
static constexpr D3DFORMAT DISPLAY_FORMATS[] = {D3DFMT_X8R8G8B8, D3DFMT_R5G6B5};

HRESULT Direct3D8::GetAdapterIdentifier(UINT adapter, DWORD, D3DADAPTER_IDENTIFIER8* identifier)
{
    D3DADAPTER_IDENTIFIER9 native;
    const HRESULT result = m_native->GetAdapterIdentifier(adapter, 0, &native);
    if(FAILED(result))
        return result;

    *identifier = {
        .driverVersion = native.DriverVersion,
        .vendorId = native.VendorId,
        .deviceId = native.DeviceId,
        .subSysId = native.SubSysId,
        .revision = native.Revision,
        .deviceIdentifier = native.DeviceIdentifier,
        .whqlLevel = native.WHQLLevel,
    };

    strcpy_s(identifier->driver, native.Driver);
    strcpy_s(identifier->description, native.Description);
    return D3D_OK;
}

UINT Direct3D8::GetAdapterModeCount(UINT adapter)
{
    UINT count = 0;
    for(const D3DFORMAT format : DISPLAY_FORMATS)
        count += m_native->GetAdapterModeCount(adapter, format);

    return count;
}

HRESULT Direct3D8::EnumAdapterModes(UINT adapter, UINT index, D3DDISPLAYMODE* mode)
{
    for(const D3DFORMAT format : DISPLAY_FORMATS) {
        const UINT count = m_native->GetAdapterModeCount(adapter, format);
        if(index < count)
            return m_native->EnumAdapterModes(adapter, format, index, mode);

        index -= count;
    }

    return D3DERR_INVALIDCALL;
}

HRESULT Direct3D8::GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps)
{
    D3DCAPS9 native;
    const HRESULT result = m_native->GetDeviceCaps(adapter, type, &native);
    if(SUCCEEDED(result))
        *caps = Device8::toCaps8(native);

    return result;
}

HRESULT Direct3D8::CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS8* parameters, IDirect3DDevice8** device)
{
    D3DPRESENT_PARAMETERS native = Device8::toParameters9(*parameters);
    const HRESULT result = m_native->CreateDevice(adapter, type, window, flags, &native, Wrapped<Device8>(device));
    parameters->count = native.BackBufferCount;
    return result;
}
