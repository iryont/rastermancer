/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "test.h"

#include <array>
#include <ddraw.h>
#include <thread>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

typedef std::vector<uint16> PixelList;

static ComPtr<IDirectDraw7> s_directDraw;

static ComPtr<IDirectDrawSurface7> createSurface(DWORD width, DWORD height, DWORD caps = DDSCAPS_OFFSCREENPLAIN, DWORD bufferCount = 0)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | (bufferCount ? DDSD_BACKBUFFERCOUNT : 0);
    desc.dwWidth = width;
    desc.dwHeight = height;
    desc.dwBackBufferCount = bufferCount;
    desc.ddsCaps.dwCaps = caps | DDSCAPS_SYSTEMMEMORY;

    desc.ddpfPixelFormat = {
        .dwSize = sizeof(DDPIXELFORMAT),
        .dwFlags = DDPF_RGB,
        .dwRGBBitCount = 16,
        .dwRBitMask = 0xf800,
        .dwGBitMask = 0x07e0,
        .dwBBitMask = 0x001f,
    };

    ComPtr<IDirectDrawSurface7> surface;
    check(s_directDraw->CreateSurface(&desc, &surface, nullptr), DD_OK);
    return surface;
}

// reads or writes the first pixels of a row
static PixelList getRow(IDirectDrawSurface7* surface, int y, uint count)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    const auto* row = reinterpret_cast<const uint16*>(static_cast<const uint8*>(desc.lpSurface) + y * desc.lPitch);
    const PixelList pixels(row, row + count);
    check(surface->Unlock(nullptr), DD_OK);
    return pixels;
}

static void setRow(IDirectDrawSurface7* surface, int y, const PixelList& pixels)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    std::ranges::copy(pixels, reinterpret_cast<uint16*>(static_cast<uint8*>(desc.lpSurface) + y * desc.lPitch));
    check(surface->Unlock(nullptr), DD_OK);
}

static void fill(IDirectDrawSurface7* surface, DWORD color, RECT* area = nullptr)
{
    DDBLTFX effects = {sizeof(effects)};
    effects.dwFillColor = color;
    check(surface->Blt(area, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &effects), DD_OK);
}

static void testDescription()
{
    const auto surface = createSurface(5, 3);
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(surface->GetSurfaceDesc(&desc), DD_OK);
    check(desc.dwFlags, DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT);
    check(desc.dwWidth, 5);
    check(desc.dwHeight, 3);
    check(desc.lPitch, 16);
    check(desc.ddsCaps.dwCaps, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY);
    check(desc.ddpfPixelFormat.dwGBitMask, 0x07e0);

    // the older versions know a shorter description, nothing behind it may change
    ComPtr<IDirectDrawSurface> old;
    check(surface->QueryInterface(IID_IDirectDrawSurface, &old), S_OK);

    struct
    {
        DDSURFACEDESC desc;
        DWORD guard;
    } shorter = {{sizeof(DDSURFACEDESC)}, 0x12345678};

    check(old->GetSurfaceDesc(&shorter.desc), DD_OK);
    check(shorter.desc.dwWidth, 5);
    check(shorter.desc.dwSize, sizeof(DDSURFACEDESC));
    check(shorter.guard, 0x12345678);

    struct
    {
        DDSCAPS caps;
        DWORD guard;
    } caps = {{}, 0x12345678};

    check(old->GetCaps(&caps.caps), DD_OK);
    check(caps.caps.dwCaps, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY);
    check(caps.guard, 0x12345678);

    // a texture has levels down to a single pixel, all of them go away with the first one
    const auto texture = createSurface(16, 4, DDSCAPS_TEXTURE | DDSCAPS_MIPMAP | DDSCAPS_COMPLEX);
    auto level = texture;
    for(DWORD count = 5; count > 0; count--) {
        desc = {sizeof(desc)};
        check(level->GetSurfaceDesc(&desc), DD_OK);
        check(desc.dwWidth, 1u << (count - 1));
        check(desc.dwHeight, std::max((1u << (count - 1)) / 4, 1u));
        check(desc.dwMipMapCount, count);
        check(desc.ddsCaps.dwCaps2, count == 5 ? 0 : DDSCAPS2_MIPMAPSUBLEVEL);
        DDSCAPS2 wanted = {DDSCAPS_TEXTURE | DDSCAPS_MIPMAP};
        ComPtr<IDirectDrawSurface7> next;
        check(level->GetAttachedSurface(&wanted, &next), count == 1 ? DDERR_NOTFOUND : DD_OK);
        level = next;
    }
}

static void testLock()
{
    const auto surface = createSurface(5, 3);
    const auto other = createSurface(5, 3);
    setRow(surface.Get(), 1, {1, 2, 3, 4, 5});
    DDSURFACEDESC2 desc = {sizeof(desc)};
    RECT area = {1, 1, 3, 2};
    check(surface->Lock(&area, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    check(*static_cast<uint16*>(desc.lpSurface), 2);
    check(desc.dwWidth, 5);
    check(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DDERR_SURFACEBUSY);
    check(other->Blt(nullptr, surface.Get(), nullptr, DDBLT_WAIT, nullptr), DDERR_SURFACEBUSY);
    check(surface->Unlock(&area), DD_OK);
    check(surface->Unlock(nullptr), DDERR_NOTLOCKED);
    area = {0, 0, 9, 9};
    check(surface->Lock(&area, &desc, DDLOCK_WAIT, nullptr), DDERR_INVALIDPARAMS);

    HDC context = nullptr;
    check(surface->GetDC(&context), DD_OK);
    check(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DDERR_SURFACEBUSY);
    SetPixel(context, 0, 1, RGB(255, 0, 0));
    check(GetPixel(context, 0, 1), RGB(255, 0, 0));
    check(surface->ReleaseDC(context), DD_OK);
    check(getRow(surface.Get(), 1, 2) == PixelList({0xf800, 2}), true);
}

static void testCopies()
{
    const auto source = createSurface(5, 3);
    const auto target = createSurface(8, 8);
    for(uint16 y = 0; y < 3; y++) {
        setRow(source.Get(), y, {
            static_cast<uint16>(y * 16 + 1),
            static_cast<uint16>(y * 16 + 2),
            static_cast<uint16>(y * 16 + 3),
            static_cast<uint16>(y * 16 + 4),
            static_cast<uint16>(y * 16 + 5),
        });
    }

    RECT area = {0, 0, 8, 6};
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);
    check(getRow(target.Get(), 1, 8) == PixelList({1, 1, 2, 3, 3, 4, 5, 5}), true);
    check(getRow(target.Get(), 2, 8) == PixelList({0x11, 0x11, 0x12, 0x13, 0x13, 0x14, 0x15, 0x15}), true);

    area = {0, 0, 5, 3};
    DDBLTFX effects = {sizeof(effects)};
    effects.dwDDFX = DDBLTFX_MIRRORLEFTRIGHT;
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT | DDBLT_DDFX, &effects), DD_OK);
    check(getRow(target.Get(), 0, 5) == PixelList({5, 4, 3, 2, 1}), true);
    effects.dwDDFX = DDBLTFX_MIRRORUPDOWN;
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT | DDBLT_DDFX, &effects), DD_OK);
    check(getRow(target.Get(), 0, 5) == PixelList({0x21, 0x22, 0x23, 0x24, 0x25}), true);

    DDCOLORKEY key = {};
    check(source->GetColorKey(DDCKEY_SRCBLT, &key), DDERR_NOCOLORKEY);
    key = {3, 3};
    check(source->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    fill(target.Get(), 0xffff);
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT | DDBLT_KEYSRC, nullptr), DD_OK);
    check(getRow(target.Get(), 0, 6) == PixelList({1, 2, 0xffff, 4, 5, 0xffff}), true);
    fill(target.Get(), 0xffff);
    check(target->BltFast(1, 1, source.Get(), nullptr, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT), DD_OK);
    check(getRow(target.Get(), 1, 7) == PixelList({0xffff, 1, 2, 0xffff, 4, 5, 0xffff}), true);
    check(source->SetColorKey(DDCKEY_SRCBLT, nullptr), DD_OK);
    check(target->BltFast(1, 1, source.Get(), nullptr, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT), DDERR_INVALIDPARAMS);
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT | DDBLT_KEYDEST, nullptr), DDERR_INVALIDPARAMS);

    // the color key of the source is compared before the pixels are converted to another format
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc.dwWidth = 4;
    desc.dwHeight = 1;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;

    desc.ddpfPixelFormat = {
        .dwSize = sizeof(DDPIXELFORMAT),
        .dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS,
        .dwRGBBitCount = 32,
        .dwRBitMask = 0xff0000,
        .dwGBitMask = 0xff00,
        .dwBBitMask = 0xff,
        .dwRGBAlphaBitMask = 0xff000000,
    };

    ComPtr<IDirectDrawSurface7> wide, narrow;
    check(s_directDraw->CreateSurface(&desc, &wide, nullptr), DD_OK);

    desc.ddpfPixelFormat = {
        .dwSize = sizeof(DDPIXELFORMAT),
        .dwFlags = DDPF_RGB,
        .dwRGBBitCount = 16,
        .dwRBitMask = 0xf800,
        .dwGBitMask = 0x07e0,
        .dwBBitMask = 0x001f,
    };

    check(s_directDraw->CreateSurface(&desc, &narrow, nullptr), DD_OK);
    check(wide->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    std::ranges::copy(std::array<uint32, 4>{0x00ff00ff, 0x00fc00ff, 0xffff00ff, 0x0000ff00}, static_cast<uint32*>(desc.lpSurface));
    check(wide->Unlock(nullptr), DD_OK);
    key = {0x00ff00ff, 0x00ff00ff};
    check(wide->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    fill(narrow.Get(), 1);
    check(narrow->Blt(nullptr, wide.Get(), nullptr, DDBLT_WAIT | DDBLT_KEYSRC, nullptr), DD_OK);
    check(getRow(narrow.Get(), 0, 4) == PixelList({1, 0xf81f, 0xf81f, 0x07e0}), true);

    check(target->BltFast(5, 0, source.Get(), nullptr, DDBLTFAST_WAIT), DDERR_INVALIDRECT);
    for(RECT invalid : {RECT(-2, 0, 3, 3), RECT(4, 0, 9, 3), RECT(3, 0, 3, 3), RECT(5, 0, 3, 3)})
        check(target->Blt(&invalid, source.Get(), nullptr, DDBLT_WAIT, nullptr), DDERR_INVALIDRECT);

    // a surface can be moved within itself
    setRow(target.Get(), 0, {1, 2, 3, 4, 5, 6, 7, 8});
    area = {1, 0, 6, 1};
    RECT from = {0, 0, 5, 1};
    check(target->Blt(&area, target.Get(), &from, DDBLT_WAIT, nullptr), DD_OK);
    check(getRow(target.Get(), 0, 8) == PixelList({1, 1, 2, 3, 4, 5, 7, 8}), true);

    area = {0, 0, 2, 1};
    effects = {sizeof(effects)};
    effects.dwROP = BLACKNESS;
    check(target->Blt(&area, nullptr, nullptr, DDBLT_WAIT | DDBLT_ROP, &effects), DD_OK);
    check(getRow(target.Get(), 0, 3) == PixelList({0, 0, 2}), true);
    effects.dwROP = SRCPAINT;
    check(target->Blt(&area, source.Get(), nullptr, DDBLT_WAIT | DDBLT_ROP, &effects), DDERR_NORASTEROPHW);
}

static void testAttachments()
{
    // a chain can also be flipped outside of the screen
    const auto front = createSurface(8, 1, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_FLIP | DDSCAPS_COMPLEX, 1);
    DDSCAPS2 caps = {DDSCAPS_BACKBUFFER};
    ComPtr<IDirectDrawSurface7> back, found;
    check(front->GetAttachedSurface(&caps, &back), DD_OK);
    fill(front.Get(), 1);
    fill(back.Get(), 2);
    check(front->Flip(nullptr, DDFLIP_WAIT), DD_OK);
    check(getRow(front.Get(), 0, 1)[0], 2);
    check(getRow(back.Get(), 0, 1)[0], 1);

    // version 4 only looks at the first field, because some games leave the others uninitialized
    DDSCAPS2 dirtyCaps = {DDSCAPS_BACKBUFFER, 0x12345678};
    ComPtr<IDirectDrawSurface4> oldFront, oldBack;
    check(front->QueryInterface(IID_IDirectDrawSurface4, &oldFront), S_OK);
    check(oldFront->GetAttachedSurface(&dirtyCaps, &oldBack), DD_OK);
    check(front->GetAttachedSurface(&dirtyCaps, &found), DDERR_NOTFOUND);

    // only what the game has attached itself can be detached
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc.dwWidth = 8;
    desc.dwHeight = 1;
    desc.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_SYSTEMMEMORY;
    desc.ddpfPixelFormat = {.dwSize = sizeof(DDPIXELFORMAT), .dwFlags = DDPF_ZBUFFER, .dwZBufferBitDepth = 16, .dwZBitMask = 0xffff};
    ComPtr<IDirectDrawSurface7> depth;
    check(s_directDraw->CreateSurface(&desc, &depth, nullptr), DD_OK);
    check(front->AddAttachedSurface(depth.Get()), DD_OK);
    check(front->AddAttachedSurface(depth.Get()), DDERR_SURFACEALREADYATTACHED);
    front->DeleteAttachedSurface(0, nullptr);
    check(front->GetAttachedSurface(&caps, &found), DD_OK);
    check(found == back, true);
    caps = {DDSCAPS_ZBUFFER};
    check(front->GetAttachedSurface(&caps, &found), DDERR_NOTFOUND);

    // the first versions let the game build a chain itself
    auto first = createSurface(8, 1);
    const auto second = createSurface(8, 1);
    ComPtr<IDirectDrawSurface> oldFirst, oldSecond;
    check(first->QueryInterface(IID_IDirectDrawSurface, &oldFirst), S_OK);
    check(second->QueryInterface(IID_IDirectDrawSurface, &oldSecond), S_OK);
    check(oldFirst->Flip(nullptr, DDFLIP_WAIT), DDERR_NOTFLIPPABLE);
    check(oldFirst->AddAttachedSurface(oldSecond.Get()), DD_OK);
    fill(first.Get(), 3);
    fill(second.Get(), 4);
    check(oldFirst->Flip(nullptr, DDFLIP_WAIT), DD_OK);
    check(getRow(first.Get(), 0, 1)[0], 4);
    check(getRow(second.Get(), 0, 1)[0], 3);
    check(oldFirst->DeleteAttachedSurface(0, oldSecond.Get()), DD_OK);
    DDSCAPS oldCaps = {};
    check(oldFirst->GetCaps(&oldCaps), DD_OK);
    check(oldCaps.dwCaps & (DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER), 0);

    // releasing the front buffer also ends the chain
    check(oldFirst->AddAttachedSurface(oldSecond.Get()), DD_OK);
    oldFirst.Reset();
    first.Reset();
    check(oldSecond->GetCaps(&oldCaps), DD_OK);
    check(oldCaps.dwCaps & (DDSCAPS_FLIP | DDSCAPS_BACKBUFFER), 0);

    desc.ddsCaps.dwCaps = DDSCAPS_OVERLAY | DDSCAPS_VIDEOMEMORY;
    desc.dwFlags &= ~DDSD_PIXELFORMAT;
    check(s_directDraw->CreateSurface(&desc, &found, nullptr), DDERR_NOOVERLAYHW);
}

static void testClipper()
{
    ComPtr<IDirectDrawClipper> clipper;
    check(s_directDraw->CreateClipper(0, &clipper, nullptr), DD_OK);

    struct
    {
        RGNDATAHEADER header;
        RECT areas[2];
    } list = {{sizeof(RGNDATAHEADER), RDH_RECTANGLES, 2, 2 * sizeof(RECT), {1, 0, 6, 1}}, {{1, 0, 2, 1}, {4, 0, 6, 1}}};

    check(clipper->SetClipList(reinterpret_cast<RGNDATA*>(&list), 0), DD_OK);
    BOOL changed = FALSE;
    check(clipper->IsClipListChanged(&changed), DD_OK);
    check(changed != FALSE, true);

    // the areas limit a copy, which may also reach over the edge then
    const auto surface = createSurface(8, 1);
    fill(surface.Get(), 0);
    check(surface->SetClipper(clipper.Get()), DD_OK);
    check(surface->BltFast(0, 0, createSurface(8, 1).Get(), nullptr, DDBLTFAST_WAIT), DDERR_BLTFASTCANTCLIP);
    RECT area = {-3, 0, 20, 1};
    fill(surface.Get(), 7, &area);
    check(getRow(surface.Get(), 0, 8) == PixelList({0, 7, 0, 0, 7, 7, 0, 0}), true);
    ComPtr<IDirectDrawClipper> attached;
    check(surface->GetClipper(&attached), DD_OK);
    check(attached == clipper, true);
    check(surface->SetClipper(nullptr), DD_OK);
    check(surface->GetClipper(&attached), DDERR_NOCLIPPERATTACHED);
}

static void testPalette()
{
    std::array<PALETTEENTRY, 256> entries = {};
    entries[9] = {1, 2, 3, 0};
    ComPtr<IDirectDrawPalette> palette;
    check(s_directDraw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, entries.data(), &palette, nullptr), DD_OK);
    PALETTEENTRY entry = {};
    check(palette->GetEntries(0, 9, 1, &entry), DD_OK);
    check(entry.peGreen, 2);
    entry = {4, 5, 6, 0};
    check(palette->SetEntries(0, 9, 1, &entry), DD_OK);
    check(palette->GetEntries(0, 9, 1, &entry), DD_OK);
    check(entry.peBlue, 6);

    // a keyed copy from palette indices to RGB in system memory leaves the destination alone
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc.dwWidth = 8;
    desc.dwHeight = 1;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
    desc.ddpfPixelFormat = {.dwSize = sizeof(DDPIXELFORMAT), .dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8, .dwRGBBitCount = 8};
    ComPtr<IDirectDrawSurface7> source;
    check(s_directDraw->CreateSurface(&desc, &source, nullptr), DD_OK);
    check(source->SetPalette(palette.Get()), DD_OK);
    DDCOLORKEY key = {9, 9};
    check(source->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    fill(source.Get(), 9);
    const auto target = createSurface(8, 1);
    fill(target.Get(), 3);
    check(target->Blt(nullptr, source.Get(), nullptr, DDBLT_KEYSRC | DDBLT_WAIT, nullptr), DDERR_UNSUPPORTED);
    check(getRow(target.Get(), 0, 1)[0], 3);

    // without ALLOW256 the first and last colors stay black and white
    entries[0] = entry;
    check(s_directDraw->CreatePalette(DDPCAPS_8BIT, entries.data(), &palette, nullptr), DD_OK);
    check(palette->SetEntries(0, 255, 1, &entry), DD_OK);
    check(palette->GetEntries(0, 0, 256, entries.data()), DD_OK);
    check(entries[0].peRed, 0);
    check(entries[255].peBlue, 255);
}

static void testWindow(HWND window)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    ComPtr<IDirectDrawSurface7> primary;
    check(s_directDraw->CreateSurface(&desc, &primary, nullptr), DD_OK);
    check(primary->GetSurfaceDesc(&desc), DD_OK);
    check(desc.dwWidth, static_cast<DWORD>(GetSystemMetrics(SM_CXSCREEN)));

    // the primary surface is the desktop, a clipper keeps the game within its window
    ComPtr<IDirectDrawClipper> clipper;
    check(s_directDraw->CreateClipper(0, &clipper, nullptr), DD_OK);
    check(clipper->SetHWnd(0, window), DD_OK);
    check(primary->SetClipper(clipper.Get()), DD_OK);

    RECT area;
    GetWindowRect(window, &area);
    fill(primary.Get(), 0xff0000, &area);
    if(g_usesSystemLibrary)
        return;

    // Windows only draws within the desktop, where this window is too transparent to be seen
    const HWND visible = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, L"Test", L"Test", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
    SetLayeredWindowAttributes(visible, 0, 1, LWA_ALPHA);
    check(clipper->SetHWnd(0, visible), DD_OK);
    area = {0, 0, 640, 480};

    // the test with this setting has the value 150, which makes 0xa1 of 0x80
    checkWindowPixel(visible, 320, 240, getSetting("Brightness") ? 0xffa1a1a1 : 0xff808080, [&] { fill(primary.Get(), 0x808080, &area); });

    // the number of frames per second stays in front of the game, all digits have a dot in their lower right corner
    checkWindowPixel(visible, 7, 11, getSetting("ShowFPS") ? 0xffffff00 : 0xffff0000, [&] { fill(primary.Get(), 0xff0000, &area); });
    checkLimit(true, [&](uint i) { fill(primary.Get(), i, &area); });
    RECT piece = {0, 0, 64, 64};
    checkLimit(false, [&](uint i) { fill(primary.Get(), i, &piece); });

    // a minimized window has no image, so nothing is a part of it
    ShowWindow(visible, SW_SHOWMINNOACTIVE);
    checkLimit(false, [&](uint) { setRow(primary.Get(), 0, {0}); });
    DestroyWindow(visible);
}

// this part changes the display mode, so it does not run with the library of Windows
static void testFullscreen(HWND window)
{
    uint modes = 0;

    const auto countMode = [](DDSURFACEDESC2* desc, void* context) -> HRESULT {
        *static_cast<uint*>(context) += desc->dwWidth == 640 && desc->dwHeight == 480 && desc->ddpfPixelFormat.dwRGBBitCount == 16;
        return DDENUMRET_OK;
    };

    check(s_directDraw->EnumDisplayModes(0, nullptr, &modes, static_cast<LPDDENUMMODESCALLBACK2>(countMode)), DD_OK);
    check(modes, 1);

    check(s_directDraw->SetCooperativeLevel(window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN), DD_OK);
    check(s_directDraw->SetDisplayMode(640, 480, 16, 0, 0), DD_OK);
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(s_directDraw->GetDisplayMode(&desc), DD_OK);
    check(desc.dwWidth, 640);
    desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    desc.dwBackBufferCount = 2;
    ComPtr<IDirectDrawSurface7> front, first, second, last;
    check(s_directDraw->CreateSurface(&desc, &front, nullptr), DD_OK);
    DDSCAPS2 caps = {DDSCAPS_BACKBUFFER};
    check(front->GetAttachedSurface(&caps, &first), DD_OK);
    caps = {DDSCAPS_FLIP};
    check(first->GetAttachedSurface(&caps, &second), DD_OK);
    check(second->GetAttachedSurface(&caps, &last), DD_OK);
    check(last == front, true);
    check(second->GetSurfaceDesc(&desc), DD_OK);
    check(desc.ddsCaps.dwCaps & (DDSCAPS_FLIP | DDSCAPS_BACKBUFFER), DDSCAPS_FLIP);

    // every flip moves the images of the buffers one place to the front
    fill(front.Get(), 1);
    fill(first.Get(), 2);
    fill(second.Get(), 3);
    check(front->Flip(nullptr, DDFLIP_WAIT), DD_OK);
    check(getRow(front.Get(), 0, 1)[0], 2);
    check(getRow(first.Get(), 0, 1)[0], 3);
    check(getRow(second.Get(), 0, 1)[0], 1);
    check(first->Flip(nullptr, DDFLIP_WAIT), DDERR_NOTFLIPPABLE);
    check(second->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    check(front->Flip(nullptr, DDFLIP_WAIT), DDERR_SURFACEBUSY);
    check(second->Unlock(nullptr), DD_OK);
    checkWindowPixel(window, 320, 240, 0xffff0000, [&] { fill(front.Get(), 0xf800); });

    // a limit counts for a game which copies its frames to the screen, but not for every small piece of one,
    // for text which it adds with GDI or for a change of the colors
    RECT area = {0, 0, 64, 64};
    ComPtr<IDirectDrawGammaControl> gamma;
    check(front->QueryInterface(IID_IDirectDrawGammaControl, &gamma), S_OK);
    DDGAMMARAMP ramp;
    check(gamma->GetGammaRamp(0, &ramp), DD_OK);
    checkLimit(true, [&](uint i) { fill(front.Get(), i); });
    checkLimit(true, [&](uint) { check(front->Flip(nullptr, DDFLIP_NOVSYNC), DD_OK); });

    checkLimit(false, [&](uint i) {
        fill(front.Get(), i, &area);
        HDC context = nullptr;
        check(front->GetDC(&context), DD_OK);
        check(front->ReleaseDC(context), DD_OK);
        check(gamma->SetGammaRamp(0, &ramp), DD_OK);
        front->SetPalette(nullptr);
    });

    // some games draw with two threads, the last piece arrives when the one of the window gets its messages
    std::thread painter([&] {
        for(uint i = 0; i < 200; i++)
            fill(front.Get(), i, &area);
    });

    for(uint i = 0; i < 200; i++)
        fill(front.Get(), i);

    painter.join();

    checkWindowPixel(window, 320, 240, 0xff00ff00, [&] {
        std::thread pieces([&] {
            fill(front.Get(), 0xf800);
            fill(front.Get(), 0x07e0);
        });

        pieces.join();
        Sleep(20);
        MSG message;
        while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
    });

    // the monitor belongs to all objects, Windows plays the films of a game with one of its own
    ComPtr<IDirectDraw7> other;
    ComPtr<IDirectDrawSurface7> film;
    check(DirectDrawCreateEx(nullptr, &other, IID_IDirectDraw7, nullptr), DD_OK);
    check(other->SetCooperativeLevel(window, DDSCL_NORMAL), DD_OK);
    desc = {sizeof(desc)};
    check(other->GetDisplayMode(&desc), DD_OK);
    check(desc.dwHeight, 480);
    desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    check(other->CreateSurface(&desc, &film, nullptr), DD_OK);
    fill(film.Get(), 0xff0000, &area);
    check(getRow(front.Get(), 0, 1)[0], 0xf800);
    check(getRow(front.Get(), 100, 1)[0], 0x07e0);
    check(s_directDraw->RestoreDisplayMode(), DD_OK);
}

// a sample of Microsoft has shown the games how to ask a monitor with 256 colors for its palette, it does that with a context which it has already released
static void testSystemPalette()
{
    check(s_directDraw->SetDisplayMode(640, 480, 8, 0, 0), DD_OK);

    struct
    {
        WORD version = 0x300, count = 256;
        PALETTEENTRY entries[256] = {};
    } colors;

    for(uint i = 0; i < 256; i++)
        colors.entries[i] = {static_cast<BYTE>(i / 2), static_cast<BYTE>(i), 1};

    // an equal color shares the place of the first one unless it is marked, and an entry which names a place gets none
    colors.entries[1] = colors.entries[3] = colors.entries[0];
    colors.entries[2].peFlags = PC_EXPLICIT;
    colors.entries[3].peFlags = PC_NOCOLLAPSE;
    const HDC context = GetDC(nullptr);
    const HPALETTE palette = CreatePalette(reinterpret_cast<const LOGPALETTE*>(&colors));
    const HPALETTE last = SelectPalette(context, palette, FALSE);
    RealizePalette(context);
    check(RealizePalette(context), 0); // nothing has changed
    SelectPalette(context, last, FALSE);
    DeleteObject(palette);
    ReleaseDC(nullptr, context);
    PALETTEENTRY entries[256] = {};
    check(GetSystemPaletteEntries(context, 0, 256, entries), 256);
    check(entries[0].peGreen, 0);
    check(entries[10].peBlue, 1);
    check(entries[11].peBlue, 1);
    check(entries[12].peGreen, 4);
    check(entries[245].peGreen, 237);
    check(entries[255].peGreen, 0xff);
    check(GetSystemPaletteEntries(context, 250, 256, entries), 6);
    check(s_directDraw->RestoreDisplayMode(), DD_OK);
}

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    check(DirectDrawCreateEx(nullptr, &s_directDraw, IID_IDirectDraw7, nullptr), DD_OK);

    // a game for several monitors tells the window which gets its input in a call of its own
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_SETFOCUSWINDOW), DD_OK);
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL), DD_OK);

    testDescription();
    testLock();
    testCopies();
    testAttachments();
    testClipper();
    testPalette();
    testWindow(window);

    if(!g_usesSystemLibrary) {
        testFullscreen(window);
        testSystemPalette();
    }

    s_directDraw.Reset();
    return g_failures;
}
