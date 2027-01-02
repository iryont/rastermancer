/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SURFACE7_H
#define SURFACE7_H

#include "clipper.h"
#include "palette.h"
#include "surfaceinterface.h"
#include <d3d9/devicestate.h>

#include <memory>
#include <optional>
#include <span>
#include <tuple>

// an image with everything which the versions of its interface share
class Surface7
{
public:
    // the description tells the size and the abilities, the surface can be a level or a face of a texture
    Surface7(DirectDraw& directDraw, const DDSURFACEDESC2& desc, const std::shared_ptr<Pixels>& pixels, uint part = 0);
    ~Surface7();

    HRESULT QueryInterface(REFIID id, void** object);
    ULONG AddRef() { return ++m_references; }
    ULONG Release();

    HRESULT blt(const RECT* area, Surface7* source, const RECT* sourceArea, DWORD flags, const DDBLTFX* effects);
    HRESULT bltFast(LONG x, LONG y, Surface7* source, const RECT* sourceArea, DWORD flags);
    HRESULT flip(Surface7* target, DWORD flags);
    HRESULT lock(const RECT* area, DDSURFACEDESC2* desc, DWORD flags);
    HRESULT unlock();
    HRESULT getContext(HDC* context);
    HRESULT releaseContext(HDC context);

    // creates and attaches a surface which lives as long as this one
    Surface7* createPart(const DDSURFACEDESC2& desc, const std::shared_ptr<Pixels>& pixels, uint part = 0);
    // leads to a surface which is alive as long as this one
    void link(Surface7* surface) { m_attached.push_back(surface); }
    // two images of the same size become a flipping chain
    HRESULT attach(Surface7* surface);
    // detaches everything which the game has attached when it passes no surface
    HRESULT detach(Surface7* surface);
    Surface7* findAttached(const DDSCAPS2& caps) const;

    // the size field of a description tells whether the game knows the short or the long one
    HRESULT getDesc(DDSURFACEDESC2* desc) const;
    // lets the surface use memory of the game
    HRESULT setMemory(const DDSURFACEDESC2* desc);
    HRESULT getColorKey(DWORD flags, DDCOLORKEY* key) const;
    HRESULT setColorKey(DWORD flags, const DDCOLORKEY* key);
    HRESULT getClipper(IDirectDrawClipper** clipper) const;
    HRESULT setClipper(IDirectDrawClipper* clipper);
    HRESULT getPalette(IDirectDrawPalette** palette) const;
    HRESULT setPalette(IDirectDrawPalette* palette);

    // copies the image of another texture, also to the smaller levels
    HRESULT load(Surface7& source, const POINT* position = nullptr, const RECT* area = nullptr);
    // hands the changes of the game and the colors of the palette over, which the graphics card needs before it reads the area
    void prepare(const RECT* area = nullptr);
    void prepareTexture(bool usesColorKey, const RECT* area = nullptr);
    // has to be called before the graphics card draws to the surface, its color key is cut out again when it becomes a texture
    void prepareDrawing() { getPixels().setColorKey(std::nullopt); }
    // returns the texture whose first level this surface is
    IDirect3DBaseTexture9* getTexture();

    template<typename Types>
    typename Types::Interface* getInterface() { return &std::get<SurfaceInterface<Types>>(m_interfaces); }
    DirectDraw& getDirectDraw() const { return *m_directDraw.Get(); }
    std::vector<ComPtr<Surface7>> getAttached() const { return {m_attached.begin(), m_attached.end()}; }
    const DDSURFACEDESC2& getDesc() const { return m_desc; }
    RECT getArea() const { return {0, 0, static_cast<LONG>(m_desc.dwWidth), static_cast<LONG>(m_desc.dwHeight)}; }
    Palette* getPalette() const { return m_palette.Get(); }
    HWND getWindow() const { return m_clipper ? m_clipper->getWindow() : nullptr; }
    bool hasAlpha() const { return m_desc.ddpfPixelFormat.dwFlags & (DDPF_ALPHAPIXELS | DDPF_FOURCC); }
    Surface& getNative() const { return *m_native.get(); }
    Pixels& getPixels() const { return m_native->getPixels(); }

private:
    void fill(std::span<const RECT> parts, DWORD color);
    void fillDepth(const RECT& area, DWORD depth);
    // returns the pixels of an area in the given format, without gaps between the rows
    std::unique_ptr<uint8[]> copyArea(const RECT& area, const Format& format) const;
    // copy the parts of the area `to`, which the whole area `from` of the source is stretched to,
    // the first one with the processor, unless the graphics card has the newer images or is needed for a format
    HRESULT copyPixels(std::span<const RECT> parts, const RECT& to, Surface7& source, const RECT& from, DWORD mirror, std::optional<DWORD> sourceKey, const std::optional<DWORD>& destinationKey);
    void drawPixels(std::span<const RECT> parts, const RECT& to, Surface7& source, const RECT& from, DWORD mirror, const std::optional<DWORD>& sourceKey);
    // the next texture gets the image which the surface has then
    void releaseTexture();
    // shows the area when it belongs to the visible surface
    void changed(const RECT& area);
    // shows the visible surface once more, which the setting MaxFPS does not count as a frame
    void refresh();
    bool isPrimary() const { return m_desc.ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE; }
    // tells that the newest image is on the graphics card
    bool isDrawn() const { return getPixels().isDrawn(m_native->getPart()); }

    std::atomic<ULONG> m_references = 1;
    ComPtr<DirectDraw> m_directDraw;
    DDSURFACEDESC2 m_desc;
    Use<Surface> m_native;
    TextureSlot m_texture; // which a device has asked for
    std::tuple<SurfaceInterface<SurfaceTypes1>, SurfaceInterface<SurfaceTypes2>, SurfaceInterface<SurfaceTypes3>, SurfaceInterface<SurfaceTypes4>, SurfaceInterface<SurfaceTypes7>> m_interfaces;
    TextureInterface m_textureInterface;
    GammaInterface m_gammaInterface;
    std::vector<Surface7*> m_attached; // parts of this surface and what the game has attached
    std::vector<ComPtr<Surface7>> m_parts;
    std::vector<ComPtr<Surface7>> m_guests;
    ComPtr<Clipper> m_clipper;
    ComPtr<Palette> m_palette;
    bool m_locked = false;
    RECT m_writtenArea = {}; // while it is locked, empty when the game only reads
};

#endif
