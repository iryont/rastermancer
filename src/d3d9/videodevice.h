/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VIDEODEVICE_H
#define VIDEODEVICE_H

#include <d3d9.h>

// tells the renderers of Windows for films that the graphics card has no functions for them,
// they refuse a device without this interface, which is missing in the headers of Windows
class VideoDevice : public IUnknown
{
public:
    static constexpr GUID ID = {0x694036ac, 0x542a, 0x4a3a, {0x9a, 0x32, 0x53, 0xbc, 0x20, 0x00, 0x2c, 0x1b}};

    VideoDevice(IUnknown& device) : m_device(device) { }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override { return m_device.QueryInterface(id, object); }
    ULONG __stdcall AddRef() override { return m_device.AddRef(); }
    ULONG __stdcall Release() override { return m_device.Release(); }

    virtual HRESULT __stdcall CreateSurface(UINT, UINT, UINT, D3DFORMAT, D3DPOOL, DWORD, IDirect3DSurface9**, HANDLE*) { return D3DERR_NOTAVAILABLE; }
    virtual HRESULT __stdcall GetCompressedBufferInfo(const GUID*, const void*, DWORD*, void*) { return D3DERR_NOTAVAILABLE; }
    virtual HRESULT __stdcall GetFunctions(DWORD* count, GUID*) {
        *count = 0;
        return D3D_OK;
    }
    virtual HRESULT __stdcall GetInternalInfo(const GUID*, const void*, DWORD*) { return D3DERR_NOTAVAILABLE; }
    virtual HRESULT __stdcall GetUncompressedFormats(const GUID*, DWORD*, D3DFORMAT*) { return D3DERR_NOTAVAILABLE; }
    virtual HRESULT __stdcall CreateFunction(const GUID*, const void*, void*, DWORD, IUnknown**) { return D3DERR_NOTAVAILABLE; }

private:
    IUnknown& m_device;
};

#endif
