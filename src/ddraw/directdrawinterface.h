/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECTDRAWINTERFACE_H
#define DIRECTDRAWINTERFACE_H

#include "palette.h"
#include "surfaceinterface.h"

class DirectDraw;

// types which differ between the versions of the interface
struct DirectDrawTypes1
{
    typedef ::DirectDraw DirectDraw; // the same for all, but the template below needs it before it is defined
    typedef IDirectDraw Interface;
    typedef SurfaceTypes1 Surface;
    typedef DDDEVICEIDENTIFIER Identifier;
    typedef LPDDENUMMODESCALLBACK ModeCallback;
    static constexpr const IID& ID = IID_IDirectDraw;
};

struct DirectDrawTypes2 : DirectDrawTypes1
{
    typedef IDirectDraw2 Interface;
    static constexpr const IID& ID = IID_IDirectDraw2;
};

struct DirectDrawTypes4 : DirectDrawTypes1
{
    typedef IDirectDraw4 Interface;
    typedef SurfaceTypes4 Surface;
    typedef LPDDENUMMODESCALLBACK2 ModeCallback;
    static constexpr const IID& ID = IID_IDirectDraw4;
};

struct DirectDrawTypes7 : DirectDrawTypes4
{
    typedef IDirectDraw7 Interface;
    typedef SurfaceTypes7 Surface;
    typedef DDDEVICEIDENTIFIER2 Identifier;
    static constexpr const IID& ID = IID_IDirectDraw7;
};

// one version of the interface to DirectDraw, it has the methods of the newest version and older ones ignore the rest
template<typename Types>
class DirectDrawInterface : public Types::Interface
{
public:
    typedef typename Types::DirectDraw DirectDraw;
    typedef typename Types::Surface::Desc Desc;
    typedef typename Types::Surface::Caps Caps;
    static constexpr const IID& ID = Types::ID;

    DirectDrawInterface(DirectDraw& directDraw) : m_directDraw(directDraw) { }

    HRESULT __stdcall QueryInterface(REFIID id, void** object) { return m_directDraw->QueryInterface(id, object); }
    ULONG __stdcall AddRef() { return m_directDraw->AddRef(); }
    ULONG __stdcall Release() { return m_directDraw->Release(); }

    HRESULT __stdcall Initialize(GUID*) { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall Compact() { return DD_OK; }
    HRESULT __stdcall CreateClipper(DWORD flags, IDirectDrawClipper** clipper, IUnknown* outer) { return DirectDrawCreateClipper(flags, clipper, outer); }
    HRESULT __stdcall CreatePalette(DWORD caps, PALETTEENTRY* entries, IDirectDrawPalette** palette, IUnknown*) {
        *palette = new Palette(*m_directDraw.get(), caps, entries);
        return DD_OK;
    }
    HRESULT __stdcall CreateSurface(Desc* desc, typename Types::Surface::Interface** result, IUnknown*) {
        typename Types::Surface::Surface* surface = nullptr;
        const HRESULT error = m_directDraw->createSurface(reinterpret_cast<const DDSURFACEDESC2*>(desc), &surface);
        *result = surface ? surface->template getInterface<typename Types::Surface>() : nullptr;
        return error;
    }
    HRESULT __stdcall DuplicateSurface(typename Types::Surface::Interface*, typename Types::Surface::Interface**) { return DDERR_CANTDUPLICATE; }
    HRESULT __stdcall EnumSurfaces(DWORD, Desc*, void*, typename Types::Surface::Callback) { return DD_OK; }
    HRESULT __stdcall GetGDISurface(typename Types::Surface::Interface** result) {
        auto* surface = m_directDraw->getPrimary();
        *result = surface ? surface->template getInterface<typename Types::Surface>() : nullptr;
        if(!surface)
            return DDERR_NOTFOUND;

        surface->AddRef();
        return DD_OK;
    }
    HRESULT __stdcall FlipToGDISurface() { return DD_OK; }
    HRESULT __stdcall GetSurfaceFromDC(HDC, typename Types::Surface::Interface**) { return DDERR_NOTFOUND; }
    HRESULT __stdcall RestoreAllSurfaces() { return DD_OK; }

    HRESULT __stdcall SetCooperativeLevel(HWND window, DWORD flags) { return m_directDraw->setCooperativeLevel(window, flags); }
    HRESULT __stdcall TestCooperativeLevel() { return DD_OK; }
    HRESULT __stdcall SetDisplayMode(DWORD width, DWORD height, DWORD bits) { return m_directDraw->setDisplayMode(width, height, bits, 0); }
    HRESULT __stdcall SetDisplayMode(DWORD width, DWORD height, DWORD bits, DWORD refreshRate, DWORD) { return m_directDraw->setDisplayMode(width, height, bits, refreshRate); }
    HRESULT __stdcall RestoreDisplayMode() { return m_directDraw->restoreDisplayMode(); }
    HRESULT __stdcall GetDisplayMode(Desc* desc) {
        std::memcpy(desc, &m_directDraw->getMode(), sizeof(Desc));
        desc->dwSize = sizeof(Desc);
        return DD_OK;
    }
    HRESULT __stdcall EnumDisplayModes(DWORD, Desc* wanted, void* context, typename Types::ModeCallback callback) {
        for(const DDSURFACEDESC2& mode : DirectDraw::getModes()) {
            if(wanted && ((wanted->dwFlags & DDSD_WIDTH && wanted->dwWidth != mode.dwWidth) || (wanted->dwFlags & DDSD_HEIGHT && wanted->dwHeight != mode.dwHeight) || (wanted->dwFlags & DDSD_PIXELFORMAT && wanted->ddpfPixelFormat.dwRGBBitCount != mode.ddpfPixelFormat.dwRGBBitCount)))
                continue;

            Desc desc;
            std::memcpy(&desc, &mode, sizeof(Desc));
            desc.dwSize = sizeof(Desc);
            if(callback(&desc, context) == DDENUMRET_CANCEL)
                break;
        }

        return DD_OK;
    }
    HRESULT __stdcall StartModeTest(SIZE*, DWORD, DWORD) { return DD_OK; }
    HRESULT __stdcall EvaluateMode(DWORD, DWORD*) { return DD_OK; }

    HRESULT __stdcall GetCaps(DDCAPS* driver, DDCAPS* emulation) {
        for(DDCAPS* caps : {driver, emulation}) {
            if(caps)
                m_directDraw->getCaps(caps);
        }

        return DD_OK;
    }
    HRESULT __stdcall GetAvailableVidMem(Caps*, DWORD* total, DWORD* available) {
        if(total)
            *total = DirectDraw::VIDEO_MEMORY;
        if(available)
            *available = m_directDraw->getFreeMemory();

        return DD_OK;
    }
    HRESULT __stdcall GetFourCCCodes(DWORD* count, DWORD*) {
        *count = 0;
        return DD_OK;
    }
    HRESULT __stdcall GetDeviceIdentifier(typename Types::Identifier* identifier, DWORD) {
        *identifier = {};
        strcpy_s(identifier->szDriver, "ddraw.dll");
        strcpy_s(identifier->szDescription, "Rastermancer");
        return DD_OK;
    }

    HRESULT __stdcall GetMonitorFrequency(DWORD* frequency) {
        *frequency = m_directDraw->getMode().dwRefreshRate;
        return DD_OK;
    }
    HRESULT __stdcall GetScanLine(DWORD* line) {
        // the beam passes some lines below the image before it returns to the top
        *line = static_cast<DWORD>(m_directDraw->getScreen().getBeamPosition() * m_directDraw->getMode().dwHeight);
        return *line >= m_directDraw->getMode().dwHeight ? DDERR_VERTICALBLANKINPROGRESS : DD_OK;
    }
    HRESULT __stdcall GetVerticalBlankStatus(BOOL* blank) {
        *blank = m_directDraw->getScreen().getBeamPosition() >= 1.0f;
        return DD_OK;
    }
    HRESULT __stdcall WaitForVerticalBlank(DWORD, HANDLE) {
        m_directDraw.get()->getScreen().waitForImage(); // the other threads of the game go on in the meantime
        return DD_OK;
    }

private:
    Exclusive<DirectDraw> m_directDraw;
};

#endif
