/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef PIXELS_H
#define PIXELS_H

#include "format.h"
#include <core/renderer.h>

#include <algorithm>
#include <array>
#include <bit>
#include <list>
#include <memory>
#include <optional>
#include <vector>

struct PixelsDesc
{
    // lets the graphics card draw the image larger and with smoother edges than the game knows
    void refine(uint largerScale);

    uint getMaxLevels() const { return std::bit_width(std::max({width, height, depth})); }
    // tells that the image on the graphics card has more details than the game knows
    bool isRefined() const { return samples > 1 || scale > 1; }

    D3DRESOURCETYPE type = D3DRTYPE_TEXTURE; // or a cube texture or a volume texture
    D3DFORMAT format = D3DFMT_UNKNOWN;
    uint width = 0, height = 0, depth = 1;
    uint levels = 1;
    DWORD usage = 0;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    D3DMULTISAMPLE_TYPE multisampling = D3DMULTISAMPLE_NONE; // which the game has asked for
    uint samples = 1;
    uint scale = 1; // size of the image on the graphics card as a multiple of the one which the game knows
    bool drawable = false; // tells that the graphics card also writes to it
    // which the game brings itself
    uint8* memory = nullptr;
    uint pitch = 0;
};

// the pixels of a texture or a surface, the processor and the graphics card each have a copy which is updated when it is needed
class Pixels
{
public:
    typedef std::array<uint32, 256> ColorTable;

    Pixels(const PixelsDesc& desc);

    // a part counts the levels of all faces of a cube one after another
    D3DBOX getBox(uint part) const;
    // returns the memory of a part, its old pixels are read back unless the game discards them
    uint8* getMemory(uint part, bool discard = false);
    // tells that the game has changed the memory within the box
    void setChanged(uint part, const D3DBOX& box);
    // returns the box with all changes since the last call, for an image which the graphics card does not read itself
    std::optional<D3DBOX> takeChanges(uint part) { return std::exchange(m_parts[part].changedBox, std::nullopt); }
    // changes the colors of a format with 8 bits per pixel
    void setPalette(const ColorTable& palette);
    // lets the graphics card see the pixels with a value as transparent black
    void setColorKey(const std::optional<uint32>& key);
    // copies a depth buffer to another one of the same size and format
    void copyDepth(Pixels& other);
    // copies a part to an image of its own
    Image copyPart(uint part);

    // the views have the newest pixels, a target gets new ones
    ID3D11ShaderResourceView* getView(bool srgb = false);
    ID3D11RenderTargetView* getTarget(uint part, bool srgb = false);
    // prepares a part for something that the graphics card draws, the copies of the part are outdated then
    void setDrawn(uint part);
    // makes a part the only target
    void bindTarget(uint part, ID3D11DepthStencilView* depth = nullptr, bool srgb = false);
    // returns a depth buffer which fits to an image with the given number of samples and scale, each combination has its own one
    ID3D11DepthStencilView* getDepth(uint samples, uint scale);
    // lets a quad write its depth to the depth buffer which was used last
    void bindDepth();

    // returns a view which only has the given part
    ComPtr<ID3D11ShaderResourceView> getPartView(uint part) { return getPartCount() > 1 ? copyPart(part).view : getView(); }
    uint getPitch(uint part) const { return m_desc.pitch ? m_desc.pitch : m_format.getPitch(getBox(part).Right); }
    uint getSlicePitch(uint part) const { return getPitch(part) * m_format.getBlockCount(getBox(part).Bottom); }
    uint getPartCount() const { return static_cast<uint>(m_parts.size()); }
    // returns the place where a box starts in the memory of its part
    uint getOffset(uint part, const D3DBOX& box) const { return box.Front * getSlicePitch(part) + box.Top / m_format.blockSize * getPitch(part) + box.Left / m_format.blockSize * m_format.blockBytes; }
    // tells that the graphics card has newer pixels than the memory
    bool isDrawn(uint part) const { return m_parts[part].memoryOutdated; }
    const ColorTable& getPalette() const { return m_palette; }
    bool hasColorKey() const { return m_colorKey.has_value(); }
    const PixelsDesc& getDesc() const { return m_desc; }
    const Format& getFormat() const { return m_format; }

private:
    struct Part
    {
        std::unique_ptr<uint8[]> ownMemory;
        uint8* memory = nullptr;
        std::optional<D3DBOX> changedBox; // the part of the memory which the image does not have yet
        bool memoryOutdated = false;
        std::vector<uint8> original; // what the memory had when a refined image was read back
        ComPtr<ID3D11RenderTargetView> targets[2]; // without and with gamma correction
    };

    // the depth buffer for images with a number of samples and a scale
    struct Depth
    {
        uint samples, scale;
        Image image;
    };

    void createResource();
    // hands the changes of the memory over
    void upload(uint part);
    // clears the colors of a row which have the color key
    void cutColorKey(const uint8* source, std::span<uint32> colors) const;
    // draws pixels of the memory into a depth buffer or a refined image, which keeps its details where nothing has changed
    void drawPixels(uint part, const D3DBOX& box, DXGI_FORMAT format, const void* pixels, uint pitch);
    void download(uint part);
    // returns a texture with one sample per pixel which has the pixels of the resource
    ID3D11Resource* resolve();
    // the color key needs an alpha channel
    DXGI_FORMAT getViewFormat(bool srgb = false) const { return m_colorKey ? DXGI_FORMAT_B8G8R8A8_UNORM : srgb ? m_format.srgbView : m_format.view; }

    PixelsDesc m_desc;
    const Format& m_format;
    std::vector<Part> m_parts;
    ColorTable m_palette = {};
    std::optional<uint32> m_colorKey;
    ComPtr<ID3D11Resource> m_resource;
    ComPtr<ID3D11Resource> m_resolved;
    ComPtr<ID3D11ShaderResourceView> m_views[2]; // without and with gamma correction
    std::list<Depth> m_depths; // starts with the one which was used last
    bool m_changed = false; // tells that the memory of any part has changes
    bool m_resolvedOutdated = true;
    bool m_mipmapsOutdated = false; // when the graphics card makes the smaller levels out of the largest one
};

#endif
