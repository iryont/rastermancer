/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECT3D8_H
#define DIRECT3D8_H

#include "wrapper8.h"
#include <d3d9/direct3d.h>

// tells a game what the graphics card can do and creates its device
class Direct3D8 : public Wrapper8<IDirect3D8, Direct3D, IDirect3D9>
{
public:
    using Wrapper8::Wrapper8;

    HRESULT __stdcall RegisterSoftwareDevice(void* function) override { return m_native->RegisterSoftwareDevice(function); }
    UINT __stdcall GetAdapterCount() override { return m_native->GetAdapterCount(); }
    HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER8* identifier) override;
    UINT __stdcall GetAdapterModeCount(UINT adapter) override;
    HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT index, D3DDISPLAYMODE* mode) override;
    HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) override { return m_native->GetAdapterDisplayMode(adapter, mode); }
    HRESULT __stdcall CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT buffer, BOOL windowed) override { return m_native->CheckDeviceType(adapter, type, display, buffer, windowed); }
    HRESULT __stdcall CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format) override { return m_native->CheckDeviceFormat(adapter, type, display, usage, resource, format); }
    HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed, D3DMULTISAMPLE_TYPE samples) override { return m_native->CheckDeviceMultiSampleType(adapter, type, format, windowed, samples, nullptr); }
    HRESULT __stdcall CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT target, D3DFORMAT depth) override { return m_native->CheckDepthStencilMatch(adapter, type, display, target, depth); }
    HRESULT __stdcall GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps) override;
    HMONITOR __stdcall GetAdapterMonitor(UINT adapter) override { return m_native->GetAdapterMonitor(adapter); }
    HRESULT __stdcall CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS8* parameters, IDirect3DDevice8** device) override;
};

#endif
