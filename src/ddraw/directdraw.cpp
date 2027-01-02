/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "directdraw.h"
#include "ddrawformat.h"
#include <core/config.h>
#include <core/systemhook.h>
#include <d3d9/direct3d.h>

#include <algorithm>

DirectDraw* DirectDraw::s_fullscreen = nullptr;
DirectDraw* DirectDraw::s_waiting = nullptr;

ULONG DirectDraw::Release()
{
    const ULONG references = --m_references;
    if(!references)
        delete this;

    return references;
}

ComPtr<Device> DirectDraw::createNativeDevice(DWORD flags)
{
    ComPtr<Direct3D> direct3D;
    ComPtr<Device> device;
    direct3D.Attach(new Direct3D(false));
    device.Attach(new Device(direct3D.Get(), {.BehaviorFlags = flags}));
    return device;
}

PixelsDesc DirectDraw::toPixelsDesc(const DDSURFACEDESC2& desc)
{
    const DWORD caps = desc.ddsCaps.dwCaps;
    PixelsDesc result = {.format = ddrawformat::findFormatName(desc.ddpfPixelFormat), .width = desc.dwWidth, .height = desc.dwHeight};
    result.levels = caps & DDSCAPS_MIPMAP ? desc.dwMipMapCount : 1;
    result.type = desc.ddsCaps.dwCaps2 & DDSCAPS2_CUBEMAP ? D3DRTYPE_CUBETEXTURE : D3DRTYPE_TEXTURE;
    result.pool = desc.ddsCaps.dwCaps2 & (DDSCAPS2_TEXTUREMANAGE | DDSCAPS2_D3DTEXTUREMANAGE) ? D3DPOOL_MANAGED : D3DPOOL_DEFAULT;

    const Format& format = *format::find(result.format);
    result.drawable = format.isDrawable();
    result.memory = desc.dwFlags & DDSD_LPSURFACE ? static_cast<uint8*>(desc.lpSurface) : nullptr;
    if(result.memory && desc.dwFlags & DDSD_PITCH)
        result.pitch = desc.lPitch;
    else if(result.levels == 1) // a row ends at a multiple of 8 bytes
        result.pitch = roundUp(format.getPitch(desc.dwWidth), 8);

    return result;
}

HRESULT DirectDraw::createSurface(const DDSURFACEDESC2* request, Surface7** result)
{
    if(!request || (request->dwSize != sizeof(DDSURFACEDESC) && request->dwSize != sizeof(DDSURFACEDESC2)))
        return DDERR_INVALIDPARAMS;

    DDSURFACEDESC2 desc = {};
    std::memcpy(&desc, request, request->dwSize);
    DWORD& caps = desc.ddsCaps.dwCaps;
    if(caps & DDSCAPS_OVERLAY)
        return DDERR_NOOVERLAYHW;

    if(caps & DDSCAPS_FLIP)
        caps |= DDSCAPS_FRONTBUFFER;

    if(caps & DDSCAPS_PRIMARYSURFACE) {
        if(m_primary)
            return DDERR_PRIMARYSURFACEALREADYEXISTS;

        // a flipping chain covers the monitor, also without a display mode of its own
        if(caps & DDSCAPS_FLIP && !m_screen.isOpen())
            setDisplayMode(m_mode.dwWidth, m_mode.dwHeight, m_mode.ddpfPixelFormat.dwRGBBitCount, 0);

        caps |= DDSCAPS_VISIBLE;
        desc.dwWidth = m_mode.dwWidth;
        desc.dwHeight = m_mode.dwHeight;
        desc.dwFlags &= ~DDSD_PIXELFORMAT;
    } else if(!desc.dwWidth || !desc.dwHeight)
        return DDERR_INVALIDPARAMS;

    if(desc.dwFlags & DDSD_ZBUFFERBITDEPTH) {
        // the first versions only tell the bits of a depth buffer, at the place of the number of levels
        desc.ddpfPixelFormat = {sizeof(DDPIXELFORMAT), DDPF_ZBUFFER};
        desc.ddpfPixelFormat.dwZBufferBitDepth = desc.dwMipMapCount;
    } else if(!(desc.dwFlags & DDSD_PIXELFORMAT))
        desc.ddpfPixelFormat = m_mode.ddpfPixelFormat;

    if(ddrawformat::findFormatName(desc.ddpfPixelFormat) == D3DFMT_UNKNOWN)
        return DDERR_INVALIDPIXELFORMAT;

    // a texture has levels down to a single pixel unless the game wants less of them
    if(caps & DDSCAPS_MIPMAP) {
        const uint fullCount = std::bit_width(std::max(desc.dwWidth, desc.dwHeight));
        if(!(desc.dwFlags & DDSD_MIPMAPCOUNT))
            desc.dwMipMapCount = caps & DDSCAPS_COMPLEX ? fullCount : 1;

        if(!desc.dwMipMapCount || desc.dwMipMapCount > fullCount)
            return DDERR_INVALIDPARAMS;

        desc.dwFlags |= DDSD_MIPMAPCOUNT;
    }

    if(desc.ddsCaps.dwCaps2 & DDSCAPS2_CUBEMAP)
        desc.ddsCaps.dwCaps2 = (desc.ddsCaps.dwCaps2 & ~DDSCAPS2_CUBEMAP_ALLFACES) | DDSCAPS2_CUBEMAP_POSITIVEX;

    PixelsDesc pixelsDesc = toPixelsDesc(desc);
    pixelsDesc.drawable &= !(caps & DDSCAPS_PRIMARYSURFACE) || m_screen.isOpen(); // the desktop is no image of the graphics card

    // a device draws a full screen larger than the game knows
    if(m_screen.isOpen() && caps & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_3DDEVICE | DDSCAPS_ZBUFFER) && (pixelsDesc.drawable || caps & DDSCAPS_ZBUFFER))
        pixelsDesc.refine(m_screen.getScale());

    const auto pixels = std::make_shared<Pixels>(pixelsDesc);

    // a surface which does not fit into the video memory goes to the other one, unless the game insists on it
    uint64 size = 0;
    for(uint part = 0; part < pixels->getPartCount(); part++)
        size += pixels->getSlicePitch(part);

    const bool fits = size <= getFreeMemory();
    if(caps & DDSCAPS_VIDEOMEMORY && !fits)
        return DDERR_OUTOFVIDEOMEMORY;

    if(!(caps & (DDSCAPS_SYSTEMMEMORY | DDSCAPS_VIDEOMEMORY)))
        caps |= fits ? DDSCAPS_VIDEOMEMORY : DDSCAPS_SYSTEMMEMORY;
    if(caps & DDSCAPS_VIDEOMEMORY && !(caps & DDSCAPS_NONLOCALVIDMEM))
        caps |= DDSCAPS_LOCALVIDMEM;

    auto* surface = new Surface7(*this, desc, pixels);
    if(caps & DDSCAPS_PRIMARYSURFACE)
        m_primary = surface;

    // every part is attached to the one before, the last buffer of a flipping chain leads back to the first one
    if(caps & DDSCAPS_FLIP && desc.dwFlags & DDSD_BACKBUFFERCOUNT) {
        DDSURFACEDESC2 buffer = desc;
        buffer.dwBackBufferCount = 0;
        buffer.ddsCaps.dwCaps = (caps & ~(DDSCAPS_PRIMARYSURFACE | DDSCAPS_FRONTBUFFER | DDSCAPS_VISIBLE)) | DDSCAPS_BACKBUFFER;

        Surface7* last = surface;
        for(uint i = 0; i < desc.dwBackBufferCount; i++) {
            last = last->createPart(buffer, std::make_shared<Pixels>(pixelsDesc));
            buffer.ddsCaps.dwCaps &= ~DDSCAPS_BACKBUFFER;
        }

        last->link(surface);
    }

    // the other faces of a cube are attached to the first one, each of them has its own levels
    const uint faceCount = pixelsDesc.type == D3DRTYPE_CUBETEXTURE ? 6 : 1;
    for(uint face = 0; face < faceCount; face++) {
        DDSURFACEDESC2 level = desc;
        if(face)
            level.ddsCaps.dwCaps2 = (level.ddsCaps.dwCaps2 & ~DDSCAPS2_CUBEMAP_ALLFACES) | DDSCAPS2_CUBEMAP_POSITIVEX << face;

        Surface7* last = face ? surface->createPart(level, pixels, face * pixelsDesc.levels) : surface;
        for(uint i = 1; i < pixelsDesc.levels; i++) {
            level.dwWidth = std::max(level.dwWidth / 2, 1ul);
            level.dwHeight = std::max(level.dwHeight / 2, 1ul);
            level.dwMipMapCount--;
            level.ddsCaps.dwCaps2 |= DDSCAPS2_MIPMAPSUBLEVEL;
            last = last->createPart(level, pixels, face * pixelsDesc.levels + i);
        }
    }

    *result = surface;
    return DD_OK;
}

HRESULT DirectDraw::createDevice(Surface7* target, const GUID& id, DWORD version, Device7** device)
{
    if(!target || !Device7::isDevice(id))
        return DDERR_INVALIDPARAMS;
    if(!target->getPixels().getDesc().drawable)
        return DDERR_INVALIDPIXELFORMAT;
    if(!g_renderer.open())
        return DDERR_GENERIC;

    *device = new Device7(*this, *target, id, version);

    // the last version changes the calculations of the game unless it forbids that. The library of today's Windows also does so in the older ones
    // when a game tells with DDSCL_FPUSETUP that it keeps single precision itself, but a game of that time can calculate wrong numbers then
    if(version == Direct3DTypes7::VERSION && !m_keepsPrecision)
        Device::setPrecision();

    return D3D_OK;
}

HRESULT DirectDraw::setCooperativeLevel(HWND window, DWORD flags)
{
    // a game for several monitors tells the window which gets its input in a call of its own, the next one names it again
    if(!(flags & (DDSCL_NORMAL | DDSCL_EXCLUSIVE)))
        return flags & DDSCL_SETFOCUSWINDOW ? DD_OK : DDERR_INVALIDPARAMS;

    // a game either leaves the precision of its calculations to Direct3D or keeps its own
    if(flags & DDSCL_FPUSETUP && flags & DDSCL_FPUPRESERVE)
        return DDERR_INVALIDPARAMS;

    if(!(flags & DDSCL_EXCLUSIVE))
        restoreDisplayMode();

    m_window = window;
    m_keepsPrecision |= (flags & DDSCL_FPUPRESERVE) != 0;
    return DD_OK;
}

HRESULT DirectDraw::setDisplayMode(DWORD width, DWORD height, DWORD bits, DWORD refreshRate)
{
    if(!width || !height || (bits != 8 && bits != 16 && bits != 24 && bits != 32))
        return DDERR_INVALIDMODE;

    // an object which the game has forgotten can still cover the monitor
    if(s_fullscreen)
        s_fullscreen->restoreDisplayMode();

    const DDSURFACEDESC2 mode = createMode(width, height, bits, refreshRate ? refreshRate : 60);
    if(!m_screen.open(m_window, width, height, mode.dwRefreshRate, true))
        return DDERR_GENERIC;

    s_fullscreen = this;
    m_mode = mode;
    systemhook::hookPalette(bits == 8);
    return DD_OK;
}

HRESULT DirectDraw::restoreDisplayMode()
{
    if(!m_screen.isOpen())
        return DD_OK;

    s_fullscreen = s_waiting = nullptr;
    m_screen.close();
    m_mode = getDesktopMode();
    systemhook::hookPalette(false);
    return DD_OK;
}

void DirectDraw::getCaps(DDCAPS* caps) const
{
    const DWORD size = std::min<DWORD>(caps->dwSize, sizeof(DDCAPS));
    DDCAPS result = {};
    result.dwSize = caps->dwSize;

    result.dwCaps =
        DDCAPS_3D |
        DDCAPS_BLT |
        DDCAPS_BLTCOLORFILL |
        DDCAPS_BLTDEPTHFILL |
        DDCAPS_BLTSTRETCH |
        DDCAPS_CANBLTSYSMEM |
        DDCAPS_CANCLIP |
        DDCAPS_CANCLIPSTRETCHED |
        DDCAPS_COLORKEY |
        DDCAPS_GDI |
        DDCAPS_PALETTE |
        DDCAPS_READSCANLINE;

    result.dwCaps2 =
        DDCAPS2_CANMANAGETEXTURE |
        DDCAPS2_CANRENDERWINDOWED |
        DDCAPS2_FLIPINTERVAL |
        DDCAPS2_FLIPNOVSYNC |
        DDCAPS2_PRIMARYGAMMA |
        DDCAPS2_WIDESURFACES;

    result.dwCKeyCaps = DDCKEYCAPS_SRCBLT | DDCKEYCAPS_DESTBLT;

    result.dwFXCaps =
        DDFXCAPS_BLTMIRRORLEFTRIGHT |
        DDFXCAPS_BLTMIRRORUPDOWN |
        DDFXCAPS_BLTSHRINKX |
        DDFXCAPS_BLTSHRINKY |
        DDFXCAPS_BLTSTRETCHX |
        DDFXCAPS_BLTSTRETCHY;

    result.dwPalCaps = DDPCAPS_8BIT | DDPCAPS_PRIMARYSURFACE | DDPCAPS_ALLOW256;
    result.dwVidMemTotal = VIDEO_MEMORY;
    result.dwVidMemFree = getFreeMemory();
    result.dwZBufferBitDepths = DDBD_16 | DDBD_24 | DDBD_32;

    result.ddsCaps.dwCaps =
        DDSCAPS_3DDEVICE |
        DDSCAPS_ALPHA |
        DDSCAPS_BACKBUFFER |
        DDSCAPS_COMPLEX |
        DDSCAPS_FLIP |
        DDSCAPS_FRONTBUFFER |
        DDSCAPS_LOCALVIDMEM |
        DDSCAPS_MIPMAP |
        DDSCAPS_OFFSCREENPLAIN |
        DDSCAPS_PALETTE |
        DDSCAPS_PRIMARYSURFACE |
        DDSCAPS_TEXTURE |
        DDSCAPS_VIDEOMEMORY |
        DDSCAPS_ZBUFFER;

    result.ddsOldCaps.dwCaps = result.ddsCaps.dwCaps;
    result.dwSVBCaps = result.dwVSBCaps = result.dwSSBCaps = result.dwCaps;
    result.dwSVBCKeyCaps = result.dwVSBCKeyCaps = result.dwSSBCKeyCaps = result.dwCKeyCaps;
    result.dwSVBFXCaps = result.dwVSBFXCaps = result.dwSSBFXCaps = result.dwFXCaps;

    // the third byte of an operation is the number of its bit
    for(DWORD* rops : {result.dwRops, result.dwSVBRops, result.dwVSBRops, result.dwSSBRops}) {
        for(const DWORD rop : {SRCCOPY, BLACKNESS, WHITENESS})
            rops[rop >> 21] |= 1u << (rop >> 16 & 31);
    }

    std::memcpy(caps, &result, size);
}

std::vector<DDSURFACEDESC2> DirectDraw::getModes()
{
    std::set<std::pair<DWORD, DWORD>> sizes = {{320, 200}, {320, 240}, {400, 300}, {512, 384}, {640, 400}, {640, 480}, {800, 600}, {1024, 768}, {1152, 864}, {1280, 960}, {1280, 1024}, {1600, 1200}};
    const DDSURFACEDESC2 desktop = getDesktopMode();
    sizes.emplace(desktop.dwWidth, desktop.dwHeight);

    std::vector<DDSURFACEDESC2> modes;
    for(const DWORD bits : {8, 16, 32}) {
        for(const auto& [width, height] : sizes)
            modes.push_back(createMode(width, height, bits, 60));
    }

    return modes;
}

uint DirectDraw::getInterval(const RECT& area) const
{
    if(!g_config.maxFps)
        return 0;

    // a window which is minimized or missing leaves the image without a size
    RECT image = {};
    if(m_screen.isOpen())
        image = m_primary->getArea();
    else
        GetClientRect(getWindow(), &image);

    // a game which draws a frame in small pieces would wait for each of them, so only more than half of the image counts
    const LONG size = image.right * image.bottom;
    return size && 2 * (area.right - area.left) * (area.bottom - area.top) > size;
}

// lets GDI change the colors of a copy like Screen does it with the image of a full screen
static void setBrightness(HDC target)
{
    COLORADJUSTMENT colors = {};
    GetColorAdjustment(target, &colors);

    // the exponent of the curve in ten-thousandths
    colors.caRedGamma = colors.caGreenGamma = colors.caBlueGamma = static_cast<WORD>(1'000'000 / g_config.brightness);
    SetColorAdjustment(target, &colors);
    SetStretchBltMode(target, HALFTONE); // the only mode with this change
}

void DirectDraw::show(const RECT& area, uint interval)
{
    if(m_screen.isOpen()) {
        // many games draw a picture in small pieces, those which follow each other quickly are shown together,
        // which has to wait for the next piece when the game does not get its messages
        static constexpr auto PAUSE = std::chrono::milliseconds(8);
        if(interval || std::chrono::steady_clock::now() - m_lastPresent >= PAUSE)
            present(interval);
        else if(std::exchange(s_waiting, this) != this)
            SetTimer(m_window, reinterpret_cast<UINT_PTR>(this), static_cast<UINT>(PAUSE.count()), showLater);

        return;
    }

    // Windows plays the films of a game with an object of its own, which draws to the full screen of the game
    if(s_fullscreen && s_fullscreen->m_primary) {
        // the game can release its surface while the film waits
        const ComPtr<Surface7> primary = s_fullscreen->m_primary;
        const RECT screen = primary->getArea();
        RECT visible;

        // a palette does not have the colors of the film
        if(IntersectRect(&visible, &area, &screen) && primary->blt(&visible, m_primary, &visible, DDBLT_WAIT, nullptr) == DDERR_UNSUPPORTED)
            s_fullscreen->present(0, m_primary);

        return;
    }

    // the primary surface is the desktop, the changed area belongs to the window which the game draws in
    const HWND window = getWindow();
    POINT origin = {};
    ClientToScreen(window, &origin);

    HDC source = nullptr;
    m_primary->prepare();
    m_primary->getNative().GetDC(&source);

    const HDC target = GetDC(window);
    const int state = SaveDC(target); // some windows would keep that the place of the number is left out
    if(g_config.showFps && window)
        drawFrameRate(window, target, area);
    if(g_config.brightness != 100)
        setBrightness(target);

    const int width = area.right - area.left;
    const int height = area.bottom - area.top;
    StretchBlt(target, area.left - origin.x, area.top - origin.y, width, height, source, area.left, area.top, width, height, SRCCOPY);

    RestoreDC(target, state);
    ReleaseDC(window, target);
    m_primary->getNative().ReleaseDC(source);

    // a window has no refresh rate of the game, only the setting MaxFPS lets it wait
    if(interval)
        waitForRefresh(0);
}

void DirectDraw::drawFrameRate(HWND window, HDC target, const RECT& area)
{
    // a game can draw an image in several pieces, the next one begins with a piece which covers another
    RECT common;
    if(IntersectRect(&common, &m_drawnArea, &area)) {
        m_drawnArea = area;
        m_frameRate.count();
    } else
        UnionRect(&m_drawnArea, &m_drawnArea, &area);

    RECT client = {};
    GetClientRect(window, &client);
    const int scale = FrameRate::getScale(client.bottom);
    const int width = m_frameRate.getWidth();
    const int height = FrameRate::HEIGHT;
    const BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 32}};
    StretchDIBits(target, 0, 0, width * scale, height * scale, 0, 0, width, height, m_frameRate.getPixels(), &info, DIB_RGB_COLORS, SRCCOPY);

    // the number would flicker if the game drew over its place
    ExcludeClipRect(target, 0, 0, width * scale, height * scale);
}

void DirectDraw::paletteChanged(const Palette& palette)
{
    if(m_primary && m_primary->getPalette() == &palette)
        show(m_primary->getArea(), 0);
}

const Palette* DirectDraw::findPalette(const Surface7& surface) const
{
    const Palette* palette = surface.getPalette();
    return palette || !m_primary ? palette : m_primary->getPalette();
}

// returns what a surface takes of the video memory
static uint getVideoMemory(const Surface7& surface)
{
    return surface.getDesc().ddsCaps.dwCaps & DDSCAPS_VIDEOMEMORY ? surface.getPixels().getSlicePitch(surface.getNative().getPart()) : 0;
}

void DirectDraw::addSurface(Surface7* surface)
{
    m_surfaces.insert(surface);
    m_usedMemory += getVideoMemory(*surface);
}

void DirectDraw::removeSurface(Surface7* surface)
{
    m_surfaces.erase(surface);
    m_usedMemory -= getVideoMemory(*surface);
    if(surface == m_primary)
        m_primary = nullptr;
}

Surface7* DirectDraw::findSurface(DWORD handle) const
{
    auto* const surface = reinterpret_cast<Surface7*>(handle);
    return m_surfaces.contains(surface) ? surface : nullptr;
}

const D3DMATERIAL9* DirectDraw::findMaterial(DWORD handle) const
{
    const auto material = m_materials.find(handle);
    return material == m_materials.end() ? nullptr : &material->second;
}

void DirectDraw::setMaterial(const Material3* material, const D3DMATERIAL9* value)
{
    const std::lock_guard lock(g_renderer);
    if(value)
        m_materials[toHandle(material)] = *value;
    else
        m_materials.erase(toHandle(material));
}

void DirectDraw::setGammaRamp(const DDGAMMARAMP& ramp)
{
    m_gammaRamp = ramp;
    const WORD* const channels[] = {ramp.red, ramp.green, ramp.blue};
    m_screen.setGamma([&](uint channel, uint value) { return channels[channel][value] / 65535.0f; });
    show(m_primary->getArea(), 0);
}

DDSURFACEDESC2 DirectDraw::createMode(DWORD width, DWORD height, DWORD bits, DWORD refreshRate)
{
    DDSURFACEDESC2 mode = {sizeof(mode)};
    mode.dwFlags = DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
    mode.dwWidth = width;
    mode.dwHeight = height;
    mode.lPitch = width * bits / 8;
    mode.dwRefreshRate = refreshRate;

    mode.ddpfPixelFormat = {sizeof(DDPIXELFORMAT), DDPF_RGB};
    mode.ddpfPixelFormat.dwRGBBitCount = bits;
    if(bits == 8)
        mode.ddpfPixelFormat.dwFlags |= DDPF_PALETTEINDEXED8;
    else {
        mode.ddpfPixelFormat.dwRBitMask = bits == 16 ? 0xf800 : 0xff0000;
        mode.ddpfPixelFormat.dwGBitMask = bits == 16 ? 0x07e0 : 0x00ff00;
        mode.ddpfPixelFormat.dwBBitMask = bits == 16 ? 0x001f : 0x0000ff;
    }

    return mode;
}

DDSURFACEDESC2 DirectDraw::getDesktopMode()
{
    DEVMODEW mode = {.dmSize = sizeof(mode)};
    EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    return createMode(mode.dmPelsWidth, mode.dmPelsHeight, mode.dmBitsPerPel, 60);
}

DDGAMMARAMP DirectDraw::createGammaRamp()
{
    DDGAMMARAMP ramp;
    for(uint value = 0; value < 256; value++)
        ramp.red[value] = ramp.green[value] = ramp.blue[value] = static_cast<WORD>(value * 257);

    return ramp;
}

void CALLBACK DirectDraw::showLater(HWND window, UINT, UINT_PTR id, DWORD)
{
    const std::lock_guard lock(g_renderer);
    KillTimer(window, id);
    if(DirectDraw* const waiting = std::exchange(s_waiting, nullptr))
        waiting->present(0);
}

HWND DirectDraw::getWindow() const
{
    return m_primary->getWindow() ? m_primary->getWindow() : m_window;
}

void DirectDraw::waitForRefresh(uint interval)
{
    // the other threads of the game go on while this one waits
    g_renderer.unlock();
    m_screen.waitForRefresh(interval);
    g_renderer.lock();
}

void DirectDraw::present(uint interval, Surface7* surface)
{
    s_waiting = nullptr;
    if(interval)
        waitForRefresh(interval);
    if(!surface)
        surface = m_primary;

    if(!surface)
        return;

    m_lastPresent = std::chrono::steady_clock::now();
    surface->prepare();
    m_screen.present(surface->getPixels().getView(), interval != 0);
    devicechild::invalidateDevices();
}
