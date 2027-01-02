/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECT3D_H
#define DIRECT3D_H

#include "devicechild.h"
#include <core/comobject.h>

// tells a game what the graphics card can do and creates its device
class Direct3D : public ComObject<IDirect3D9Ex, IID_IDirect3D9>, public Wrappable
{
public:
    Direct3D(bool extended) : m_extended(extended) { }

    static D3DDISPLAYMODE getDesktopMode();
    // returns the number of samples per pixel which a type stands for
    static uint getSamples(D3DMULTISAMPLE_TYPE type) { return type > D3DMULTISAMPLE_NONMASKABLE ? static_cast<uint>(type) : 1; }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override;

    HRESULT __stdcall RegisterSoftwareDevice(void*) override { return D3D_OK; }
    UINT __stdcall GetAdapterCount() override { return 1; }
    HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* identifier) override;
    UINT __stdcall GetAdapterModeCount(UINT adapter, D3DFORMAT format) override;
    HRESULT __stdcall EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT index, D3DDISPLAYMODE* mode) override;
    HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) override;
    HRESULT __stdcall CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT buffer, BOOL windowed) override;
    HRESULT __stdcall CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format) override;
    HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed, D3DMULTISAMPLE_TYPE samples, DWORD* levels) override;
    HRESULT __stdcall CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override { return D3D_OK; }
    HRESULT __stdcall CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) override { return D3D_OK; }
    HRESULT __stdcall GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS9* caps) override;
    HMONITOR __stdcall GetAdapterMonitor(UINT) override { return MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY); }
    HRESULT __stdcall CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** device) override;

    // the methods of the extended interface
    UINT __stdcall GetAdapterModeCountEx(UINT adapter, const D3DDISPLAYMODEFILTER* filter) override { return GetAdapterModeCount(adapter, filter->Format); }
    HRESULT __stdcall EnumAdapterModesEx(UINT adapter, const D3DDISPLAYMODEFILTER* filter, UINT index, D3DDISPLAYMODEEX* mode) override;
    HRESULT __stdcall GetAdapterDisplayModeEx(UINT adapter, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) override;
    HRESULT __stdcall CreateDeviceEx(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX*, IDirect3DDevice9Ex** device) override;
    HRESULT __stdcall GetAdapterLUID(UINT adapter, LUID* id) override;

    bool isExtended() const { return m_extended; }

private:
    bool m_extended;
};

#endif
