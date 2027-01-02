/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "pixels.h"
#include "devicechild.h"

void PixelsDesc::refine(uint largerScale)
{
    // the levels of a texture have to be half as large as the one before
    if(levels > 1 || std::max(width, height) * largerScale > Renderer::LARGEST_SIZE)
        return;

    scale = largerScale;
    if(type == D3DRTYPE_TEXTURE)
        samples = std::max(samples, g_renderer.getSamples());
}

Pixels::Pixels(const PixelsDesc& desc) : m_desc(desc), m_format(*format::find(desc.format)), m_parts(desc.levels * (desc.type == D3DRTYPE_CUBETEXTURE ? 6 : 1))
{
    m_parts[0].memory = desc.memory;
}

D3DBOX Pixels::getBox(uint part) const
{
    const uint level = part % m_desc.levels;
    return {0, 0, std::max(m_desc.width >> level, 1u), std::max(m_desc.height >> level, 1u), 0, std::max(m_desc.depth >> level, 1u)};
}

uint8* Pixels::getMemory(uint part, bool discard)
{
    Part& p = m_parts[part];
    if(!p.memory) {
        p.ownMemory = std::make_unique<uint8[]>(getSlicePitch(part) * getBox(part).Back + MEMORY_RESERVE);
        p.memory = p.ownMemory.get();
    }

    if(discard)
        p.original.clear();
    else if(p.memoryOutdated)
        download(part);

    p.memoryOutdated = false;
    return p.memory;
}

void Pixels::setChanged(uint part, const D3DBOX& box)
{
    m_changed = true;
    m_mipmapsOutdated = m_desc.usage & D3DUSAGE_AUTOGENMIPMAP;

    auto& changedBox = m_parts[part].changedBox;
    if(!changedBox)
        changedBox = box;
    else {
        changedBox = {
            .Left = std::min(changedBox->Left, box.Left),
            .Top = std::min(changedBox->Top, box.Top),
            .Right = std::max(changedBox->Right, box.Right),
            .Bottom = std::max(changedBox->Bottom, box.Bottom),
            .Front = std::min(changedBox->Front, box.Front),
            .Back = std::max(changedBox->Back, box.Back),
        };
    }
}

void Pixels::setPalette(const ColorTable& palette)
{
    if(palette == m_palette)
        return;

    m_palette = palette;
    for(uint part = 0; part < getPartCount(); part++)
        setChanged(part, getBox(part));
}

void Pixels::setColorKey(const std::optional<uint32>& key)
{
    // a pixel without channels has no color which could be cut
    if(key == m_colorKey || !m_format.pixels.bytes)
        return;

    // the image starts over with another format
    for(uint part = 0; part < getPartCount(); part++) {
        getMemory(part);
        setChanged(part, getBox(part));
        m_parts[part].original.clear();
        m_parts[part].targets[0] = m_parts[part].targets[1] = nullptr;
    }

    m_resource.Reset();
    m_views[0] = m_views[1] = nullptr;
    m_colorKey = key;
}

void Pixels::copyDepth(Pixels& other)
{
    createResource();
    upload(0);
    other.getDepth(m_depths.front().samples, m_depths.front().scale);
    other.setDrawn(0);
    g_renderer.getContext()->CopyResource(other.m_depths.front().image.texture.Get(), m_depths.front().image.texture.Get());
}

Image Pixels::copyPart(uint part)
{
    createResource();
    upload(part);

    const D3DBOX box = getBox(part);
    const Image image = g_renderer.createImage(CD3D11_TEXTURE2D_DESC(getViewFormat(), box.Right * m_desc.scale, box.Bottom * m_desc.scale, 1, 1, D3D11_BIND_SHADER_RESOURCE));
    g_renderer.getContext()->CopySubresourceRegion(image.texture.Get(), 0, 0, 0, 0, resolve(), part, nullptr);
    return image;
}

ID3D11ShaderResourceView* Pixels::getView(bool srgb)
{
    createResource();
    if(std::exchange(m_changed, false)) {
        for(uint part = 0; part < getPartCount(); part++)
            upload(part);
    }

    // a texture shows the depth buffer which was used last, but no shader of a game can read several samples per pixel
    if(m_format.isDepth())
        return m_depths.front().samples > 1 ? nullptr : g_renderer.getDepthView(m_depths.front().image);

    ID3D11Resource* const resource = resolve();
    auto& view = m_views[srgb];
    if(!view) {
        const D3D11_SRV_DIMENSION dimension = m_desc.type == D3DRTYPE_CUBETEXTURE ? D3D11_SRV_DIMENSION_TEXTURECUBE : m_desc.type == D3DRTYPE_VOLUMETEXTURE ? D3D11_SRV_DIMENSION_TEXTURE3D : D3D11_SRV_DIMENSION_TEXTURE2D;
        const CD3D11_SHADER_RESOURCE_VIEW_DESC desc(dimension, getViewFormat(srgb), 0, m_desc.levels);
        g_renderer.getDevice()->CreateShaderResourceView(resource, &desc, &view);
    }

    if(std::exchange(m_mipmapsOutdated, false))
        g_renderer.getContext()->GenerateMips(view.Get());

    return view.Get();
}

ID3D11RenderTargetView* Pixels::getTarget(uint part, bool srgb)
{
    setDrawn(part);

    auto& target = m_parts[part].targets[srgb];
    if(!target) {
        const uint level = part % m_desc.levels;
        const uint face = part / m_desc.levels;
        const DXGI_FORMAT format = getViewFormat(srgb);
        const CD3D11_RENDER_TARGET_VIEW_DESC desc = m_desc.samples > 1 ? CD3D11_RENDER_TARGET_VIEW_DESC(D3D11_RTV_DIMENSION_TEXTURE2DMS, format) : CD3D11_RENDER_TARGET_VIEW_DESC(D3D11_RTV_DIMENSION_TEXTURE2DARRAY, format, level, face, 1);
        g_renderer.getDevice()->CreateRenderTargetView(m_resource.Get(), &desc, &target);
    }

    return target.Get();
}

void Pixels::setDrawn(uint part)
{
    createResource();
    upload(part);
    m_parts[part].memoryOutdated = true;
    m_resolvedOutdated = true;
    m_mipmapsOutdated = m_desc.usage & D3DUSAGE_AUTOGENMIPMAP;
}

void Pixels::bindTarget(uint part, ID3D11DepthStencilView* depth, bool srgb)
{
    ID3D11RenderTargetView* const target = getTarget(part, srgb);
    const D3DBOX box = getBox(part);
    g_renderer.clearState();
    g_renderer.setTarget(target, depth, box.Right * m_desc.scale, box.Bottom * m_desc.scale);
}

ID3D11DepthStencilView* Pixels::getDepth(uint samples, uint scale)
{
    const auto depth = std::ranges::find_if(m_depths, [&](const Depth& entry) { return entry.samples == samples && entry.scale == scale; });
    if(depth == m_depths.end()) {
        const Image image = g_renderer.createImage(CD3D11_TEXTURE2D_DESC(m_format.resource, m_desc.width * scale, m_desc.height * scale, 1, 1, D3D11_BIND_DEPTH_STENCIL, D3D11_USAGE_DEFAULT, 0, samples));
        g_renderer.getContext()->ClearDepthStencilView(image.depthTarget.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        m_depths.push_front({samples, scale, image});
    } else
        m_depths.splice(m_depths.begin(), m_depths, depth);

    return m_depths.front().image.depthTarget.Get();
}

void Pixels::bindDepth()
{
    setDrawn(0);
    const Image& image = m_depths.front().image;
    CD3D11_DEPTH_STENCIL_DESC desc(D3D11_DEFAULT);
    desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    g_renderer.clearState();
    g_renderer.setTarget(nullptr, image.depthTarget.Get(), image.width, image.height);
    g_renderer.setDepthState(desc);
}

void Pixels::createResource()
{
    if(m_resource || !m_depths.empty())
        return;

    if(m_format.isDepth()) {
        getDepth(m_desc.samples, m_desc.scale);
        return;
    }

    auto* device = g_renderer.getDevice();
    const uint binding = D3D11_BIND_SHADER_RESOURCE | (m_desc.drawable ? D3D11_BIND_RENDER_TARGET : 0);
    if(m_desc.type == D3DRTYPE_VOLUMETEXTURE) {
        const CD3D11_TEXTURE3D_DESC desc(m_format.resource, m_desc.width, m_desc.height, m_desc.depth, m_desc.levels, D3D11_BIND_SHADER_RESOURCE);
        ComPtr<ID3D11Texture3D> texture;
        device->CreateTexture3D(&desc, nullptr, &texture);
        m_resource = texture;
        return;
    }

    CD3D11_TEXTURE2D_DESC desc(m_colorKey ? DXGI_FORMAT_B8G8R8A8_TYPELESS : m_format.resource, m_desc.width * m_desc.scale, m_desc.height * m_desc.scale, 1, m_desc.levels, binding, D3D11_USAGE_DEFAULT, 0, m_desc.samples);
    if(m_desc.type == D3DRTYPE_CUBETEXTURE) {
        desc.ArraySize = 6;
        desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    }

    if(m_desc.usage & D3DUSAGE_AUTOGENMIPMAP)
        desc.MiscFlags |= D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> texture;
    device->CreateTexture2D(&desc, nullptr, &texture);
    m_resource = texture;
    if(m_desc.samples > 1) {
        desc.SampleDesc.Count = 1;
        device->CreateTexture2D(&desc, nullptr, &texture);
        m_resolved = texture;
    }
}

void Pixels::upload(uint part)
{
    Part& p = m_parts[part];
    if(!p.changedBox || !p.memory)
        return;

    // compressed formats only change whole blocks
    D3DBOX box = *p.changedBox;
    const D3DBOX whole = getBox(part);
    const uint blockMask = m_format.blockSize - 1;
    box.Left &= ~blockMask;
    box.Top &= ~blockMask;
    box.Right = roundUp(std::min(box.Right, whole.Right), m_format.blockSize);
    box.Bottom = roundUp(std::min(box.Bottom, whole.Bottom), m_format.blockSize);

    // binding the target in drawPixels calls upload again
    p.changedBox.reset();

    uint pitch = getPitch(part);
    uint slicePitch = getSlicePitch(part);
    if(!p.original.empty()) {
        // most games only change a few rows of an image which the graphics card has drawn
        const auto isEqual = [&](uint row) { return std::memcmp(p.memory + row * pitch, &p.original[row * pitch], pitch) == 0; };
        while(box.Top < box.Bottom && isEqual(box.Top))
            box.Top++;
        while(box.Top < box.Bottom && isEqual(box.Bottom - 1))
            box.Bottom--;

        if(box.Top == box.Bottom)
            return;
    }

    const uint8* pixels = p.memory + getOffset(part, box);
    const uint8* const original = p.original.empty() ? nullptr : p.original.data() + getOffset(part, box);
    const uint32 unchanged = m_format.isDepth() ? std::bit_cast<uint32>(UNCHANGED_DEPTH) : UNCHANGED_COLOR;
    DXGI_FORMAT format = m_format.view;

    // stays as large as it once was, because new memory costs more time than the pixels
    static std::vector<uint32> colors;
    if(m_format.converted || m_colorKey || (original && m_format.pixels.bytes)) {
        const uint width = box.Right - box.Left;
        const uint height = box.Bottom - box.Top;
        colors.resize(std::max(colors.size(), static_cast<size_t>(width) * height * (box.Back - box.Front)));
        for(uint row = 0; row < height * (box.Back - box.Front); row++) {
            const uint8* source = pixels + row / height * slicePitch + row % height * pitch;
            const auto destination = std::span(colors).subspan(row * width, width);
            if(original && std::memcmp(source, original + (source - pixels), width * m_format.blockBytes) == 0) {
                std::ranges::fill(destination, unchanged);
                continue;
            }

            if(m_format.isPaletted())
                std::ranges::transform(std::span(source, width), destination.begin(), [&](uint8 index) { return m_palette[index]; });
            else
                m_format.decode(source, destination);

            if(m_colorKey)
                cutColorKey(source, destination);
            if(original)
                pixelformat::markUnchanged(source, original + (source - pixels), m_format.blockBytes, unchanged, destination);
        }

        pixels = reinterpret_cast<const uint8*>(colors.data());
        pitch = width * 4;
        slicePitch = pitch * height;
        format = m_format.isDepth() ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
    }

    if(m_format.isDepth() || m_desc.isRefined()) {
        drawPixels(part, box, format, pixels, pitch);

        // the memory still has the pixels of the image after such a draw
        p.memoryOutdated = false;
        if(original)
            std::copy(p.memory + box.Top * getPitch(part), p.memory + box.Bottom * getPitch(part), p.original.begin() + box.Top * getPitch(part));

        return;
    }

    const D3D11_BOX destination = {box.Left, box.Top, box.Front, box.Right, box.Bottom, box.Back};
    const bool complete = box.Right >= whole.Right && box.Bottom >= whole.Bottom && !box.Left && !box.Top && !box.Front && box.Back == whole.Back;
    auto* context = g_renderer.getContext();
    context->UpdateSubresource(m_resource.Get(), part, complete ? nullptr : &destination, pixels, pitch, slicePitch);

    // the driver keeps a copy of everything which the graphics card has not begun with,
    // that would use up the memory of a game which loads a whole level before it shows an image
    static uint waitingBytes = 0;
    waitingBytes += m_format.getPitch(box.Right - box.Left) * m_format.getBlockCount(box.Bottom - box.Top) * (box.Back - box.Front);
    if(waitingBytes >= 4 << 20) {
        context->Flush();
        waitingBytes = 0;
    }
}

void Pixels::cutColorKey(const uint8* source, std::span<uint32> colors) const
{
    const uint32 key = *m_colorKey, mask = m_format.pixels.getMask();

    pixelformat::withPixelType(m_format.blockBytes, [&]<typename T>(T) {
        const auto* const pixels = reinterpret_cast<const T*>(source);
        for(size_t x = 0; x < colors.size(); x++)
            colors[x] = pixelformat::isKey(pixels[x], key, mask) ? 0 : colors[x];
    });
}

void Pixels::drawPixels(uint part, const D3DBOX& box, DXGI_FORMAT format, const void* pixels, uint pitch)
{
    const D3D11_SUBRESOURCE_DATA data = {pixels, pitch};
    const Image image = g_renderer.createImage(CD3D11_TEXTURE2D_DESC(format, box.Right - box.Left, box.Bottom - box.Top, 1, 1, D3D11_BIND_SHADER_RESOURCE), &data);

    const D3DBOX whole = getBox(part);
    const float width = static_cast<float>(whole.Right);
    const float height = static_cast<float>(whole.Bottom);

    if(m_format.isDepth())
        bindDepth();
    else
        bindTarget(part);

    g_renderer.drawQuad(m_format.isDepth() ? QUAD_COPY_DEPTH : m_parts[part].original.empty() ? QUAD_COPY : QUAD_COPY_CHANGED, {.destination = {box.Left / width, box.Top / height, box.Right / width, box.Bottom / height}, .source = WHOLE_IMAGE, .color = toFloat4(UNCHANGED_COLOR)}, image.view.Get());
    devicechild::invalidateDevices();
}

void Pixels::download(uint part)
{
    const D3DBOX box = getBox(part);
    auto* context = g_renderer.getContext();
    ID3D11Texture2D* staging = nullptr;
    if(m_format.isDepth()) {
        Depth& depth = m_depths.front();
        staging = g_renderer.readImage(depth.samples > 1 ? QUAD_READ_DEPTH_SAMPLES : QUAD_COPY, g_renderer.getDepthView(depth.image), WHOLE_IMAGE, DXGI_FORMAT_R32_FLOAT, box.Right, box.Bottom);
        devicechild::invalidateDevices();
    } else if(m_desc.scale > 1) {
        // an enlarged image shrinks to the size which the game knows
        staging = g_renderer.readImage(QUAD_COPY_SMOOTH, getPartView(part).Get(), WHOLE_IMAGE, getViewFormat(), box.Right, box.Bottom);
        devicechild::invalidateDevices();
    } else {
        staging = g_renderer.getReadableTexture(getViewFormat(), box.Right, box.Bottom);
        context->CopySubresourceRegion(staging, 0, 0, 0, 0, resolve(), part, nullptr);
    }

    D3D11_MAPPED_SUBRESOURCE mapped;
    if(FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)))
        return;

    uint8* memory = m_parts[part].memory;
    for(uint row = 0; row < m_format.getBlockCount(box.Bottom); row++) {
        const auto* source = static_cast<const uint8*>(mapped.pData) + row * mapped.RowPitch;
        uint8* destination = memory + row * getPitch(part);
        if(m_format.converted)
            m_format.encode({reinterpret_cast<const uint32*>(source), box.Right}, destination);
        else
            std::memcpy(destination, source, m_format.getBlockCount(box.Right) * m_format.blockBytes);
    }

    context->Unmap(staging, 0);
    if(m_format.isDepth() || m_desc.isRefined())
        m_parts[part].original.assign(memory, memory + getSlicePitch(part));
}

ID3D11Resource* Pixels::resolve()
{
    if(!m_resolved)
        return m_resource.Get();

    if(m_resolvedOutdated)
        g_renderer.getContext()->ResolveSubresource(m_resolved.Get(), 0, m_resource.Get(), 0, getViewFormat());

    m_resolvedOutdated = false;
    return m_resolved.Get();
}
