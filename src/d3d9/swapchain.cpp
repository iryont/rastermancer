/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "swapchain.h"
#include "direct3d.h"

#include <algorithm>

SwapChain::SwapChain(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS& parameters, HWND focusWindow, uint scale) : DeviceChild(device)
{
    if(!parameters.hDeviceWindow)
        parameters.hDeviceWindow = focusWindow;

    RECT client = {};
    GetClientRect(parameters.hDeviceWindow, &client);
    if(!parameters.BackBufferWidth)
        parameters.BackBufferWidth = std::max(client.right, 1L);
    if(!parameters.BackBufferHeight)
        parameters.BackBufferHeight = std::max(client.bottom, 1L);
    if(parameters.BackBufferFormat == D3DFMT_UNKNOWN)
        parameters.BackBufferFormat = D3DFMT_X8R8G8B8;

    parameters.BackBufferCount = std::max(parameters.BackBufferCount, 1u);
    m_parameters = parameters;
    m_screen.open(parameters.hDeviceWindow, parameters.BackBufferWidth, parameters.BackBufferHeight, parameters.FullScreen_RefreshRateInHz ? parameters.FullScreen_RefreshRateInHz : 60, !parameters.Windowed);

    for(uint value = 0; value < 256; value++)
        m_ramp.red[value] = m_ramp.green[value] = m_ramp.blue[value] = static_cast<WORD>(value * 257);

    const PixelsDesc desc = {
        .format = parameters.BackBufferFormat,
        .width = parameters.BackBufferWidth,
        .height = parameters.BackBufferHeight,
        .usage = D3DUSAGE_RENDERTARGET,
        .multisampling = parameters.MultiSampleType,
        .samples = std::max(Direct3D::getSamples(parameters.MultiSampleType), g_renderer.getSamples()),
        .scale = scale ? scale : m_screen.getScale(),
        .drawable = true,
    };

    for(uint i = 0; i < parameters.BackBufferCount; i++) {
        m_buffers.emplace_back().attach(new Surface(device, std::make_shared<Pixels>(desc), 0));
        m_buffers.back()->setOwner(this);
    }
}

SwapChain::~SwapChain()
{
    for(const auto& buffer : m_buffers)
        buffer->setOwner(m_device);

    m_screen.close();
}

HRESULT SwapChain::Present(const RECT* source, const RECT*, HWND, const RGNDATA*, DWORD)
{
    // the default interval also waits for the next refresh
    const UINT presentation = m_parameters.PresentationInterval;
    const uint interval = presentation == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : std::max(std::bit_width(presentation), 1);
    m_screen.waitForRefresh(interval);

    // some games have an empty window in front of the one with the image, which a real full screen covers
    if(!m_parameters.Windowed)
        m_screen.uncover();

    const std::lock_guard lock(g_renderer);
    m_screen.present(getBuffer()->getPixels().getView(), interval != 0, getBuffer()->getArea(source));
    devicechild::invalidateDevices();
    return D3D_OK;
}

HRESULT SwapChain::GetFrontBufferData(IDirect3DSurface9* destination)
{
    // the game gets this format whatever the one of the buffer is
    ComPtr<IDirect3DSurface9> colors;
    m_device->CreateRenderTarget(m_parameters.BackBufferWidth, m_parameters.BackBufferHeight, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &colors, nullptr);
    m_device->StretchRect(getBuffer(), nullptr, colors.Get(), nullptr, D3DTEXF_NONE);
    return m_device->GetRenderTargetData(colors.Get(), destination);
}

HRESULT SwapChain::GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE, IDirect3DSurface9** surface)
{
    if(index >= m_buffers.size())
        return D3DERR_INVALIDCALL;

    m_buffers[index].copyTo(surface);
    return D3D_OK;
}

HRESULT SwapChain::GetRasterStatus(D3DRASTER_STATUS* status)
{
    const float position = m_screen.getBeamPosition();
    status->InVBlank = position >= 1.0f;
    status->ScanLine = status->InVBlank ? 0 : static_cast<UINT>(position * m_parameters.BackBufferHeight);
    return D3D_OK;
}

HRESULT SwapChain::GetDisplayMode(D3DDISPLAYMODE* mode)
{
    if(m_parameters.Windowed)
        *mode = Direct3D::getDesktopMode();
    else {
        *mode = {
            .Width = m_parameters.BackBufferWidth,
            .Height = m_parameters.BackBufferHeight,
            .RefreshRate = m_parameters.FullScreen_RefreshRateInHz ? m_parameters.FullScreen_RefreshRateInHz : 60,
            .Format = m_parameters.BackBufferFormat,
        };
    }

    return D3D_OK;
}

HRESULT SwapChain::GetPresentParameters(D3DPRESENT_PARAMETERS* parameters)
{
    *parameters = m_parameters;
    return D3D_OK;
}

void SwapChain::setGammaRamp(const D3DGAMMARAMP& ramp)
{
    m_ramp = ramp;
    const WORD* const channels[] = {ramp.red, ramp.green, ramp.blue};
    m_screen.setGamma([&](uint channel, uint value) { return channels[channel][value] / 65535.0f; });
}
