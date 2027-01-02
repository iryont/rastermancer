/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECTDRAW_H
#define DIRECTDRAW_H

#include "device7.h"
#include "directdrawinterface.h"
#include "direct3dinterface.h"
#include <core/screen.h>

#include <set>

// a DirectDraw object with everything which the versions of its interface share
class DirectDraw
{
public:
    // games of the era calculate with signed numbers and get confused by more
    static constexpr uint VIDEO_MEMORY = 256 << 20;

    DirectDraw() : m_interfaces(*this, *this, *this, *this, *this, *this, *this, *this), m_device(createNativeDevice()) { }
    ~DirectDraw() { restoreDisplayMode(); }

    // creates a device of Direct3D 9 without a window, the flags tell who processes its vertices
    static ComPtr<Device> createNativeDevice(DWORD flags = 0);
    // old games know textures and materials by numbers
    static DWORD toHandle(const void* object) { return reinterpret_cast<DWORD>(object); }
    // describes the image for a surface, which can bring its own memory
    static PixelsDesc toPixelsDesc(const DDSURFACEDESC2& desc);
    static std::vector<DDSURFACEDESC2> getModes();

    HRESULT QueryInterface(REFIID id, void** object) { return comobject::queryInterface(m_interfaces, id, object); }
    ULONG AddRef() { return ++m_references; }
    ULONG Release();

    HRESULT createSurface(const DDSURFACEDESC2* request, Surface7** result);
    HRESULT createDevice(Surface7* target, const GUID& id, DWORD version, Device7** device);
    HRESULT setCooperativeLevel(HWND window, DWORD flags);
    HRESULT setDisplayMode(DWORD width, DWORD height, DWORD bits, DWORD refreshRate);
    HRESULT restoreDisplayMode();
    void getCaps(DDCAPS* caps) const;

    // shows an area of the primary surface, a flip stays for the given number of refreshes
    void show(const RECT& area, uint interval);
    // returns the number of refreshes which the setting MaxFPS wants for an area when the game does not wait itself
    uint getInterval(const RECT& area) const;
    void paletteChanged(const Palette& palette);
    // returns the palette for a surface with 8 bits per pixel, one without its own uses that of the primary surface
    const Palette* findPalette(const Surface7& surface) const;
    void addSurface(Surface7* surface);
    void removeSurface(Surface7* surface);
    // both return nothing for a handle whose object the game has released
    Surface7* findSurface(DWORD handle) const;
    const D3DMATERIAL9* findMaterial(DWORD handle) const;
    // a missing value removes the material
    void setMaterial(const Material3* material, const D3DMATERIAL9* value = nullptr);
    void setGammaRamp(const DDGAMMARAMP& ramp);

    // some games create surfaces until the memory is used up
    uint getFreeMemory() const { return VIDEO_MEMORY - std::min(m_usedMemory, VIDEO_MEMORY); }
    const Screen& getScreen() const { return m_screen; }
    const DDGAMMARAMP& getGammaRamp() const { return m_gammaRamp; }
    const DDSURFACEDESC2& getMode() const { return m_mode; }
    Surface7* getPrimary() const { return m_primary; }
    // creates the images of the surfaces, the devices of the game have their own ones
    Device* getDevice() const { return m_device.Get(); }

private:
    static DDSURFACEDESC2 createMode(DWORD width, DWORD height, DWORD bits, DWORD refreshRate);
    static DDSURFACEDESC2 getDesktopMode();
    static DDGAMMARAMP createGammaRamp();
    static void CALLBACK showLater(HWND window, UINT message, UINT_PTR id, DWORD time);

    // returns the window which the game draws in when it has no full screen
    HWND getWindow() const;
    void waitForRefresh(uint interval);
    // shows the primary surface or another one in its place
    void present(uint interval, Surface7* surface = nullptr);
    // counts an area which the game draws in its window and puts the number of frames per second in front of it
    void drawFrameRate(HWND window, HDC target, const RECT& area);

    static DirectDraw* s_fullscreen; // which covers the monitor
    static DirectDraw* s_waiting; // whose last changes are not visible yet

    std::atomic<ULONG> m_references = 1;
    std::tuple<DirectDrawInterface<DirectDrawTypes1>, DirectDrawInterface<DirectDrawTypes2>, DirectDrawInterface<DirectDrawTypes4>, DirectDrawInterface<DirectDrawTypes7>, Direct3DInterface<Direct3DTypes1>, Direct3DInterface<Direct3DTypes2>, Direct3DInterface<Direct3DTypes3>, Direct3DInterface<Direct3DTypes7>> m_interfaces;
    ComPtr<Device> m_device;
    Screen m_screen;
    HWND m_window = nullptr;
    bool m_keepsPrecision = false; // counts for good once a game has asked for it
    // an object beside the one which covers the monitor takes the resolution of the game for that of the desktop
    DDSURFACEDESC2 m_mode = s_fullscreen ? createMode(s_fullscreen->m_mode.dwWidth, s_fullscreen->m_mode.dwHeight, 32, 60) : getDesktopMode();
    std::set<Surface7*> m_surfaces;
    uint m_usedMemory = 0; // by the surfaces
    Surface7* m_primary = nullptr;
    std::map<DWORD, D3DMATERIAL9> m_materials; // by their handles
    DDGAMMARAMP m_gammaRamp = createGammaRamp();
    std::chrono::steady_clock::time_point m_lastPresent;
    FrameRate m_frameRate; // of a window, the screen has its own one
    RECT m_drawnArea = {}; // which the current image in this window covers so far
};

#endif
