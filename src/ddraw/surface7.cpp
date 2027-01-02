/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "surface7.h"
#include "directdraw.h"

#include <algorithm>
#include <cstring>

static bool isInside(const RECT& inner, const RECT& outer)
{
    return inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right && inner.bottom <= outer.bottom;
}

// copies a row without the pixels which have the color key,
// it reads both pixels before it chooses one, because the compiler only compares several at once then
template<typename T>
static void copyRow(const T* source, std::span<T> destination, DWORD key, uint32 mask)
{
    for(size_t x = 0; x < destination.size(); x++) {
        const T pixel = source[x];
        const T before = destination[x];
        destination[x] = pixelformat::isKey(pixel, key, mask) ? before : pixel;
    }
}

// does the same with everything that a copy can ask for, the columns tell where the pixels come from
template<typename T>
static void copyRow(const T* source, const int* columns, std::span<T> destination, std::optional<DWORD> sourceKey, std::optional<DWORD> destinationKey, uint32 mask)
{
    for(size_t x = 0; x < destination.size(); x++) {
        const T pixel = source[columns[x]];
        const bool copies = (!sourceKey || !pixelformat::isKey(pixel, *sourceKey, mask)) && (!destinationKey || pixelformat::isKey(destination[x], *destinationKey, mask));
        destination[x] = copies ? pixel : destination[x];
    }
}

Surface7::Surface7(DirectDraw& directDraw, const DDSURFACEDESC2& desc, const std::shared_ptr<Pixels>& pixels, uint part) : m_directDraw(&directDraw), m_desc(desc), m_interfaces(*this, *this, *this, *this, *this), m_textureInterface(*this), m_gammaInterface(*this)
{
    m_native.attach(new Surface(directDraw.getDevice(), pixels, part));
    m_desc.dwFlags |= DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;

    // a compressed image tells its whole size at the place where the others have the size of a row
    if(pixels->getFormat().isCompressed()) {
        m_desc.dwFlags |= DDSD_LINEARSIZE;
        m_desc.dwLinearSize = pixels->getSlicePitch(part);
    } else {
        m_desc.dwFlags |= DDSD_PITCH;
        m_desc.lPitch = pixels->getPitch(part);
    }

    directDraw.addSurface(this);
}

Surface7::~Surface7()
{
    m_directDraw->removeSurface(this);
    releaseTexture();
    detach(nullptr);

    // the game may keep the last buffer of a flipping chain, which leads back to this one
    for(Surface7* surface = this; surface; surface = surface->findAttached({DDSCAPS_FLIP}))
        std::erase(surface->m_attached, this);
}

HRESULT Surface7::QueryInterface(REFIID id, void** object)
{
    // version 1 of Direct3D has no other way to create a device
    if(Device7::isDevice(id)) {
        ComPtr<Device7> device;
        const HRESULT result = m_directDraw->createDevice(this, id, Direct3DTypes1::VERSION, &device);
        *object = device ? device.Detach()->getInterface<Direct3DTypes1>() : nullptr;
        return result;
    }

    if(id == d3d7::IID_IDirect3DTexture)
        *object = static_cast<d3d7::IDirect3DTexture*>(&m_textureInterface);
    else if(id == d3d7::IID_IDirect3DTexture2)
        *object = static_cast<d3d7::IDirect3DTexture2*>(&m_textureInterface);
    else if(id == IID_IDirectDrawGammaControl && isPrimary())
        *object = &m_gammaInterface;
    else
        return comobject::queryInterface(m_interfaces, id, object);

    AddRef();
    return S_OK;
}

ULONG Surface7::Release()
{
    const ULONG references = --m_references;
    if(!references)
        delete this;

    return references;
}

HRESULT Surface7::blt(const RECT* area, Surface7* source, const RECT* sourceArea, DWORD flags, const DDBLTFX* effects)
{
    const RECT bounds = getArea();
    const RECT to = area ? *area : bounds;
    if(m_locked || (source && source->m_locked))
        return DDERR_SURFACEBUSY;
    if(IsRectEmpty(&to) || (!m_clipper && !isInside(to, bounds)))
        return DDERR_INVALIDRECT;

    std::optional<DWORD> color;
    if(flags & (DDBLT_COLORFILL | DDBLT_DEPTHFILL))
        color = effects->dwFillColor;
    else if(flags & DDBLT_ROP && effects->dwROP != SRCCOPY) {
        if(effects->dwROP != BLACKNESS && effects->dwROP != WHITENESS)
            return DDERR_NORASTEROPHW;

        color = effects->dwROP == BLACKNESS ? 0 : 0xffffffff;
    } else if(!source)
        return DDERR_INVALIDPARAMS;

    RECT visible;
    if(!IntersectRect(&visible, &to, &bounds))
        return DD_OK;

    // the window of a full screen does not hide anything
    const bool clips = m_clipper && !(m_clipper->getWindow() && m_directDraw->getScreen().isOpen());
    const std::vector<RECT> clipped = clips ? m_clipper->clip(&visible) : std::vector<RECT>();
    const std::span<const RECT> parts = clips ? std::span(clipped) : std::span(&visible, 1);
    if(parts.empty())
        return DD_OK;

    if(color)
        fill(parts, *color);
    else {
        const RECT from = sourceArea ? *sourceArea : source->getArea();
        if(IsRectEmpty(&from) || !isInside(from, source->getArea()))
            return DDERR_INVALIDRECT;

        // the key which decides about a pixel comes from the call or from the surface
        if((flags & DDBLT_KEYSRC && !(source->m_desc.dwFlags & DDSD_CKSRCBLT)) || (flags & DDBLT_KEYDEST && !(m_desc.dwFlags & DDSD_CKDESTBLT)))
            return DDERR_INVALIDPARAMS;

        std::optional<DWORD> sourceKey, destinationKey;
        if(flags & DDBLT_KEYSRC)
            sourceKey = source->m_desc.ddckCKSrcBlt.dwColorSpaceLowValue;
        if(flags & DDBLT_KEYSRCOVERRIDE)
            sourceKey = effects->ddckSrcColorkey.dwColorSpaceLowValue;
        if(flags & DDBLT_KEYDEST)
            destinationKey = m_desc.ddckCKDestBlt.dwColorSpaceLowValue;
        if(flags & DDBLT_KEYDESTOVERRIDE)
            destinationKey = effects->ddckDestColorkey.dwColorSpaceLowValue;

        const DWORD mirror = flags & DDBLT_DDFX ? effects->dwDDFX : 0;
        const HRESULT result = copyPixels(parts, to, *source, from, mirror, sourceKey, destinationKey);
        if(FAILED(result))
            return result;
    }

    for(const RECT& part : parts)
        changed(part);

    return DD_OK;
}

HRESULT Surface7::bltFast(LONG x, LONG y, Surface7* source, const RECT* sourceArea, DWORD flags)
{
    if(m_clipper)
        return DDERR_BLTFASTCANTCLIP;
    if(!source)
        return DDERR_INVALIDPARAMS;

    const RECT from = sourceArea ? *sourceArea : source->getArea();
    const RECT to = {x, y, x + from.right - from.left, y + from.bottom - from.top};
    return blt(&to, source, &from, (flags & DDBLTFAST_SRCCOLORKEY ? DDBLT_KEYSRC : 0) | (flags & DDBLTFAST_DESTCOLORKEY ? DDBLT_KEYDEST : 0), nullptr);
}

void Surface7::fill(std::span<const RECT> parts, DWORD color)
{
    const Format& format = getPixels().getFormat();

    // the target of a device stays on the graphics card
    const bool isTarget = getPixels().getDesc().drawable && m_desc.ddsCaps.dwCaps & DDSCAPS_3DDEVICE;
    if((format.isDepth() || isDrawn() || isTarget) && g_renderer.open()) {
        uint32 argb = 0;
        format.pixels.decode(&color, {&argb, 1});
        prepareDrawing();
        for(const RECT& part : parts) {
            if(format.isDepth())
                fillDepth(part, color);
            else
                m_directDraw->getDevice()->ColorFill(m_native.get(), &part, argb);
        }

        return;
    }

    const uint index = m_native->getPart();
    uint8* memory = getPixels().getMemory(index);

    pixelformat::withPixelType(format.blockBytes, [&]<typename T>(T value) {
        std::memcpy(&value, &color, sizeof(T));
        for(const RECT& part : parts) {
            for(int y = part.top; y < part.bottom; y++)
                std::fill_n(reinterpret_cast<T*>(memory + y * m_desc.lPitch) + part.left, part.right - part.left, value);

            getPixels().setChanged(index, m_native->getBox(&part));
        }
    });
}

void Surface7::fillDepth(const RECT& area, DWORD depth)
{
    const uint32 limit = getPixels().getFormat().getDepthLimit();
    getPixels().bindDepth();
    g_renderer.drawQuad(QUAD_FILL, {.destination = m_native->getArea(&area), .depth = static_cast<float>(depth & limit) / limit});
    devicechild::invalidateDevices();
}

std::unique_ptr<uint8[]> Surface7::copyArea(const RECT& area, const Format& format) const
{
    const Format& ownFormat = getPixels().getFormat();
    const uint width = area.right - area.left;
    const uint rowSize = width * format.blockBytes;
    const uint8* const memory = getPixels().getMemory(m_native->getPart()) + area.left * ownFormat.blockBytes;
    std::unique_ptr<uint8[]> copy = std::make_unique_for_overwrite<uint8[]>(rowSize * (area.bottom - area.top));
    std::vector<uint32> colors(width);

    for(int y = area.top; y < area.bottom; y++) {
        const uint8* const row = memory + y * m_desc.lPitch;
        uint8* const target = &copy[(y - area.top) * rowSize];
        if(&format == &ownFormat)
            std::memcpy(target, row, rowSize);
        else {
            ownFormat.pixels.decode(row, colors);
            format.pixels.encode(colors, target);
        }
    }

    return copy;
}

HRESULT Surface7::copyPixels(std::span<const RECT> parts, const RECT& to, Surface7& source, const RECT& from, DWORD mirror, std::optional<DWORD> sourceKey, const std::optional<DWORD>& destinationKey)
{
    const Format& format = getPixels().getFormat();
    const Format& sourceFormat = source.getPixels().getFormat();

    // the index of a palette is no color which could be the key of a copy to another format
    if(sourceKey && &format != &sourceFormat && !sourceFormat.pixels.red)
        return DDERR_UNSUPPORTED;

    // the graphics card copies the images which it has drawn, because it takes long to read them back,
    // the compressed ones, because nothing else here can read them, and those whose key could match more pixels in another format
    const bool needsGraphicsCard = isDrawn() || source.isDrawn() || sourceFormat.isCompressed() || (sourceKey && &format != &sourceFormat);
    if(getPixels().getDesc().drawable && !destinationKey && needsGraphicsCard && g_renderer.open()) {
        drawPixels(parts, to, source, from, mirror, sourceKey);
        return DD_OK;
    }

    const int width = from.right - from.left;

    // compressed blocks can only be copied as they are
    if(format.isCompressed() && &format == &sourceFormat && width == to.right - to.left && from.bottom - from.top == to.bottom - to.top && EqualRect(&parts.front(), &to)) {
        const POINT corner = {to.left, to.top};
        return m_directDraw->getDevice()->UpdateSurface(source.m_native.get(), &from, m_native.get(), &corner);
    }

    if(format.isCompressed() || (&format != &sourceFormat && (!format.pixels.red || !sourceFormat.pixels.red)))
        return DDERR_UNSUPPORTED;

    // a surface which is copied to itself is read before it changes, another format is converted
    int pitch = source.m_desc.lPitch;
    const uint8* pixels = source.getPixels().getMemory(source.m_native->getPart()) + from.top * pitch + from.left * static_cast<int>(sourceFormat.blockBytes);
    std::unique_ptr<uint8[]> copy;
    if(&source == this || &format != &sourceFormat) {
        copy = source.copyArea(from, format);
        pixels = copy.get();
        pitch = width * static_cast<int>(format.blockBytes);
    }

    if(sourceKey && &format != &sourceFormat) {
        uint32 color = 0;
        sourceFormat.pixels.decode(&*sourceKey, {&color, 1});
        format.pixels.encode({&color, 1}, &*sourceKey);
    }

    // returns the position in the source whose center is closest to that of a destination pixel
    const auto map = [](int position, int size, int sourceSize, bool mirrored) {
        const int result = (2 * position + 1) * sourceSize / (2 * size);
        return mirrored ? sourceSize - 1 - result : result;
    };

    // most copies keep the width and only have the key of the source, which needs no columns
    const bool simple = width == to.right - to.left && !(mirror & DDBLTFX_MIRRORLEFTRIGHT) && !destinationKey;
    std::vector<int> columns(simple ? 0 : to.right - to.left);
    for(int x = 0; x < static_cast<int>(columns.size()); x++)
        columns[x] = map(x, to.right - to.left, width, mirror & DDBLTFX_MIRRORLEFTRIGHT);

    // the old pixels do not matter when all of them change
    const RECT bounds = getArea();
    const bool complete = !sourceKey && !destinationKey && parts.size() == 1 && EqualRect(&parts[0], &bounds);
    const uint index = m_native->getPart();
    const uint32 mask = format.pixels.getMask();
    uint8* memory = getPixels().getMemory(index, complete);

    pixelformat::withPixelType(format.blockBytes, [&]<typename T>(T) {
        for(const RECT& part : parts) {
            const int start = part.left - to.left;
            const size_t count = part.right - part.left;
            for(int y = part.top; y < part.bottom; y++) {
                const T* in = reinterpret_cast<const T*>(pixels + map(y - to.top, to.bottom - to.top, from.bottom - from.top, mirror & DDBLTFX_MIRRORUPDOWN) * pitch);
                const std::span out(reinterpret_cast<T*>(memory + y * m_desc.lPitch) + part.left, count);
                if(!simple)
                    copyRow(in, &columns[start], out, sourceKey, destinationKey, mask);
                else if(sourceKey)
                    copyRow(in + start, out, *sourceKey, mask);
                else
                    std::copy_n(in + start, count, out.begin());
            }

            getPixels().setChanged(index, m_native->getBox(&part));
        }
    });

    return DD_OK;
}

void Surface7::drawPixels(std::span<const RECT> parts, const RECT& to, Surface7& source, const RECT& from, DWORD mirror, const std::optional<DWORD>& sourceKey)
{
    // a quad cannot read the image which it draws to
    source.prepareTexture(false, &from);
    const uint index = source.m_native->getPart();
    const ComPtr<ID3D11ShaderResourceView> view = &source == this ? getPixels().copyPart(index).view : source.getPixels().getPartView(index);

    float4 area = source.m_native->getArea(&from);
    if(mirror & DDBLTFX_MIRRORLEFTRIGHT)
        std::swap(area.x, area.z);
    if(mirror & DDBLTFX_MIRRORUPDOWN)
        std::swap(area.y, area.w);

    uint32 key = 0;
    if(sourceKey)
        source.getPixels().getFormat().pixels.decode(&*sourceKey, {&key, 1});

    prepareDrawing();
    getPixels().bindTarget(m_native->getPart());

    CD3D11_RASTERIZER_DESC rasterizer(D3D11_DEFAULT);
    rasterizer.ScissorEnable = TRUE;
    g_renderer.setRasterizerState(rasterizer);

    const LONG scale = static_cast<LONG>(getPixels().getDesc().scale);
    for(const RECT& part : parts) {
        const RECT scissor = {part.left * scale, part.top * scale, part.right * scale, part.bottom * scale};
        g_renderer.getContext()->RSSetScissorRects(1, &scissor);
        g_renderer.drawQuad(sourceKey ? QUAD_COPY_CHANGED : QUAD_COPY, {.destination = m_native->getArea(&to), .source = area, .color = toFloat4(key)}, view.Get());
    }

    devicechild::invalidateDevices();
}

HRESULT Surface7::flip(Surface7* target, DWORD flags)
{
    Surface7* next = findAttached({DDSCAPS_FLIP});
    if(!(m_desc.ddsCaps.dwCaps & DDSCAPS_FRONTBUFFER) || !next)
        return DDERR_NOTFLIPPABLE;

    std::vector<Surface7*> chain = {this};
    if(target)
        chain.push_back(target);
    else {
        for(; next && next != this; next = next->findAttached({DDSCAPS_FLIP}))
            chain.push_back(next);
    }

    if(std::ranges::any_of(chain, &Surface7::m_locked))
        return DDERR_SURFACEBUSY;

    // the surfaces stay in their place and pass their images on
    for(Surface7* surface : chain)
        surface->releaseTexture();
    for(size_t i = 1; i < chain.size(); i++)
        chain[i - 1]->m_native->swapPixels(chain[i]->getNative());

    devicechild::invalidateDevices();

    // the highest byte of the flags is the number of refreshes
    if(isPrimary())
        m_directDraw->show(getArea(), flags & DDFLIP_NOVSYNC ? m_directDraw->getInterval(getArea()) : std::max<uint>(flags >> 24, 1));

    return DD_OK;
}

HRESULT Surface7::lock(const RECT* area, DDSURFACEDESC2* desc, DWORD flags)
{
    if(m_locked)
        return DDERR_SURFACEBUSY;
    if(area && (IsRectEmpty(area) || !isInside(*area, getArea())))
        return DDERR_INVALIDPARAMS;

    const HRESULT result = getDesc(desc);
    if(FAILED(result))
        return result;

    // these flags have the same numbers in Direct3D 9
    D3DLOCKED_RECT locked;
    m_native->LockRect(&locked, area, flags & (DDLOCK_READONLY | DDLOCK_DISCARDCONTENTS));
    desc->lpSurface = locked.pBits;

    m_locked = true;
    m_writtenArea = flags & DDLOCK_READONLY ? RECT() : area ? *area : getArea();
    return DD_OK;
}

HRESULT Surface7::unlock()
{
    if(!m_locked || FAILED(m_native->UnlockRect()))
        return DDERR_NOTLOCKED;

    m_locked = false;
    if(!IsRectEmpty(&m_writtenArea))
        changed(m_writtenArea);

    return DD_OK;
}

HRESULT Surface7::getContext(HDC* context)
{
    if(m_locked)
        return DDERR_SURFACEBUSY;

    prepare();
    if(FAILED(m_native->GetDC(context)))
        return DDERR_CANTCREATEDC;

    m_locked = true;
    return DD_OK;
}

HRESULT Surface7::releaseContext(HDC context)
{
    if(FAILED(m_native->ReleaseDC(context)))
        return DDERR_NODC;

    m_locked = false;

    // games add text with GDI to a frame which is already there
    refresh();
    return DD_OK;
}

Surface7* Surface7::createPart(const DDSURFACEDESC2& desc, const std::shared_ptr<Pixels>& pixels, uint part)
{
    auto* surface = new Surface7(getDirectDraw(), desc, pixels, part);
    link(surface);
    m_parts.emplace_back().Attach(surface);
    return surface;
}

HRESULT Surface7::attach(Surface7* surface)
{
    if(!surface)
        return DDERR_CANNOTATTACHSURFACE;
    if(std::ranges::contains(m_attached, surface))
        return DDERR_SURFACEALREADYATTACHED;

    DWORD& caps = m_desc.ddsCaps.dwCaps;
    DWORD& otherCaps = surface->m_desc.ddsCaps.dwCaps;
    if(!(otherCaps & DDSCAPS_ZBUFFER) && surface->m_desc.dwWidth == m_desc.dwWidth && surface->m_desc.dwHeight == m_desc.dwHeight) {
        if(findAttached({DDSCAPS_FLIP}) || surface->findAttached({DDSCAPS_FLIP}))
            return DDERR_CANNOTATTACHSURFACE;

        caps |= DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER;
        otherCaps |= DDSCAPS_FLIP | DDSCAPS_BACKBUFFER;
        surface->link(this);
    }

    link(surface);
    m_guests.push_back(surface);
    return DD_OK;
}

HRESULT Surface7::detach(Surface7* surface)
{
    const size_t count = std::erase_if(m_guests, [&](const ComPtr<Surface7>& guest) {
        if(surface && guest.Get() != surface)
            return false;

        std::erase(m_attached, guest.Get());

        // a chain of two ends, both surfaces are again what they were
        if(std::erase(guest->m_attached, this)) {
            m_desc.ddsCaps.dwCaps &= ~(DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER);
            guest->m_desc.ddsCaps.dwCaps &= ~(DDSCAPS_FLIP | DDSCAPS_BACKBUFFER);
        }

        return true;
    });

    return count || !surface ? DD_OK : DDERR_SURFACENOTATTACHED;
}

Surface7* Surface7::findAttached(const DDSCAPS2& caps) const
{
    const auto surface = std::ranges::find_if(m_attached, [&](const Surface7* attached) { return (attached->m_desc.ddsCaps.dwCaps & caps.dwCaps) == caps.dwCaps && (attached->m_desc.ddsCaps.dwCaps2 & caps.dwCaps2) == caps.dwCaps2; });
    return surface == m_attached.end() ? nullptr : *surface;
}

HRESULT Surface7::getDesc(DDSURFACEDESC2* desc) const
{
    const DWORD size = desc ? desc->dwSize : 0;
    if(size != sizeof(DDSURFACEDESC) && size != sizeof(DDSURFACEDESC2))
        return DDERR_INVALIDPARAMS;

    std::memcpy(desc, &m_desc, size);
    desc->dwSize = size;
    return DD_OK;
}

HRESULT Surface7::setMemory(const DDSURFACEDESC2* desc)
{
    if(!(m_desc.ddsCaps.dwCaps & DDSCAPS_SYSTEMMEMORY))
        return DDERR_INVALIDSURFACETYPE;
    if(!(desc->dwFlags & DDSD_LPSURFACE))
        return DDERR_INVALIDPARAMS;
    if(desc->dwFlags & DDSD_PIXELFORMAT && ddrawformat::findFormatName(desc->ddpfPixelFormat) == D3DFMT_UNKNOWN)
        return DDERR_INVALIDPIXELFORMAT;

    if(desc->dwFlags & DDSD_PITCH)
        m_desc.lPitch = desc->lPitch;
    if(desc->dwFlags & DDSD_WIDTH)
        m_desc.dwWidth = desc->dwWidth;
    if(desc->dwFlags & DDSD_HEIGHT)
        m_desc.dwHeight = desc->dwHeight;
    if(desc->dwFlags & DDSD_PIXELFORMAT)
        m_desc.ddpfPixelFormat = desc->ddpfPixelFormat;

    m_desc.dwFlags |= DDSD_LPSURFACE;
    m_desc.lpSurface = desc->lpSurface;

    releaseTexture();
    m_native.attach(new Surface(m_directDraw->getDevice(), std::make_shared<Pixels>(DirectDraw::toPixelsDesc(m_desc)), 0));
    return DD_OK;
}

HRESULT Surface7::getColorKey(DWORD flags, DDCOLORKEY* key) const
{
    if(!(m_desc.dwFlags & (flags & DDCKEY_SRCBLT ? DDSD_CKSRCBLT : DDSD_CKDESTBLT)))
        return DDERR_NOCOLORKEY;

    *key = flags & DDCKEY_SRCBLT ? m_desc.ddckCKSrcBlt : m_desc.ddckCKDestBlt;
    return DD_OK;
}

HRESULT Surface7::setColorKey(DWORD flags, const DDCOLORKEY* key)
{
    const DWORD flag = flags & DDCKEY_SRCBLT ? DDSD_CKSRCBLT : DDSD_CKDESTBLT;
    m_desc.dwFlags &= ~flag;
    if(key) {
        m_desc.dwFlags |= flag;
        (flags & DDCKEY_SRCBLT ? m_desc.ddckCKSrcBlt : m_desc.ddckCKDestBlt) = *key;
    }

    return DD_OK;
}

HRESULT Surface7::getClipper(IDirectDrawClipper** clipper) const
{
    *clipper = m_clipper.Get();
    if(!m_clipper)
        return DDERR_NOCLIPPERATTACHED;

    m_clipper->AddRef();
    return DD_OK;
}

HRESULT Surface7::setClipper(IDirectDrawClipper* clipper)
{
    m_clipper = static_cast<Clipper*>(clipper);
    return DD_OK;
}

HRESULT Surface7::getPalette(IDirectDrawPalette** palette) const
{
    *palette = m_palette.Get();
    if(!m_palette)
        return DDERR_NOPALETTEATTACHED;

    m_palette->AddRef();
    return DD_OK;
}

HRESULT Surface7::setPalette(IDirectDrawPalette* palette)
{
    m_palette = static_cast<Palette*>(palette);
    refresh();
    return DD_OK;
}

void Surface7::prepare(const RECT* area)
{
    // some games write to the visible surface or to their own memory without telling
    if((isPrimary() || getPixels().getDesc().memory) && !isDrawn())
        getPixels().setChanged(m_native->getPart(), m_native->getBox(area));

    const Palette* palette = m_directDraw->findPalette(*this);
    if(palette && getPixels().getFormat().isPaletted())
        getPixels().setPalette(palette->getColors());
}

void Surface7::prepareTexture(bool usesColorKey, const RECT* area)
{
    prepare(area);

    std::optional<uint32> key;
    if(usesColorKey && m_desc.dwFlags & DDSD_CKSRCBLT)
        key = m_desc.ddckCKSrcBlt.dwColorSpaceLowValue;

    const bool hadKey = getPixels().hasColorKey();
    getPixels().setColorKey(key);
    if(hadKey != getPixels().hasColorKey())
        devicechild::invalidateDevices();
}

IDirect3DBaseTexture9* Surface7::getTexture()
{
    if(!m_texture.texture) {
        IDirect3DDevice9* const device = m_directDraw->getDevice();
        const std::shared_ptr<Pixels>& pixels = m_native->getSharedPixels();
        m_texture = m_desc.ddsCaps.dwCaps2 & DDSCAPS2_CUBEMAP ? static_cast<IDirect3DBaseTexture9*>(new CubeTexture(device, pixels)) : new Texture(device, pixels);
        m_texture.texture->Release();

        // the way back from the texture to the surface, which does not keep the surface alive
        m_texture.use->wrapper = std::shared_ptr<void>(std::shared_ptr<void>(), this);
    }

    return m_texture.texture;
}

void Surface7::releaseTexture()
{
    // a device can still draw with it, but does not find the way back any more
    if(m_texture.use)
        m_texture.use->wrapper = nullptr;

    m_texture = {};
}

HRESULT Surface7::load(Surface7& source, const POINT* position, const RECT* area)
{
    // the image brings its color key and the colors of its palette along
    if(source.m_desc.dwFlags & DDSD_CKSRCBLT)
        setColorKey(DDCKEY_SRCBLT, &source.m_desc.ddckCKSrcBlt);
    if(m_palette && source.m_palette && m_palette != source.m_palette)
        m_palette->copyColors(*source.m_palette.Get());

    IDirect3DDevice9* const device = m_directDraw->getDevice();
    if(!position && !area && SUCCEEDED(device->UpdateTexture(source.getTexture(), getTexture())))
        return DD_OK;

    // both areas shrink from level to level, the source can start with larger ones than this texture
    RECT from = area ? *area : source.getArea();
    const POINT corner = position ? *position : POINT(from.left, from.top);
    RECT to = {corner.x, corner.y, corner.x + from.right - from.left, corner.y + from.bottom - from.top};

    Surface7* target = this;
    for(Surface7* level = &source; level && target; level = level->findAttached({DDSCAPS_MIPMAP})) {
        if(level->m_desc.dwWidth == target->m_desc.dwWidth && level->m_desc.dwHeight == target->m_desc.dwHeight) {
            const HRESULT result = target->blt(&to, level, &from, 0, nullptr);
            if(FAILED(result))
                return result;

            target = target->findAttached({DDSCAPS_MIPMAP});
        }

        for(RECT* rectangle : {&from, &to})
            *rectangle = {rectangle->left / 2, rectangle->top / 2, (rectangle->right + 1) / 2, (rectangle->bottom + 1) / 2};
    }

    // an image without a level of the right size is stretched
    return target == this ? blt(nullptr, &source, nullptr, 0, nullptr) : DD_OK;
}

void Surface7::changed(const RECT& area)
{
    if(isPrimary())
        m_directDraw->show(area, m_directDraw->getInterval(area));
}

void Surface7::refresh()
{
    if(isPrimary())
        m_directDraw->show(getArea(), 0);
}
