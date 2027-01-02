/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SWAPCHAIN_H
#define SWAPCHAIN_H

#include "texture.h"
#include <core/screen.h>

// the images which a device shows in a window
class SwapChain : public DeviceChild<IDirect3DSwapChain9>
{
public:
    // completes the parameters with what the game leaves open, the screen picks the scale when it is 0
    SwapChain(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS& parameters, HWND focusWindow, uint scale = 0);
    ~SwapChain();

    HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* region, DWORD flags) override;
    HRESULT __stdcall GetFrontBufferData(IDirect3DSurface9* destination) override;
    HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** surface) override;
    HRESULT __stdcall GetRasterStatus(D3DRASTER_STATUS* status) override;
    HRESULT __stdcall GetDisplayMode(D3DDISPLAYMODE* mode) override;
    HRESULT __stdcall GetPresentParameters(D3DPRESENT_PARAMETERS* parameters) override;

    void setGammaRamp(const D3DGAMMARAMP& ramp);
    const D3DGAMMARAMP& getGammaRamp() const { return m_ramp; }
    Surface* getBuffer() const { return m_buffers.front().get(); }
    // tells whether the window could be opened
    bool isOpen() const { return m_screen.isOpen(); }

private:
    D3DPRESENT_PARAMETERS m_parameters;
    Screen m_screen;
    D3DGAMMARAMP m_ramp = {};
    std::vector<Use<Surface>> m_buffers;
};

#endif
