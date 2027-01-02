/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef FORMAT_H
#define FORMAT_H

#include <core/pixelformat.h>

#include <d3d9.h>
#include <dxgiformat.h>

// a depth buffer which a game can read as a texture, drivers have added this format
constexpr D3DFORMAT D3DFMT_INTZ = static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z'));

// tells how a format of the game is stored in memory and by the graphics card
struct Format
{
    // convert a row of a converted format, the graphics card gets colors with 8 bits per channel or depths from 0 to 1
    void decode(const uint8* source, std::span<uint32> destination) const;
    void encode(std::span<const uint32> source, uint8* destination) const;

    // returns the number of blocks for a width or a height, a format which is not compressed has a block for every pixel
    uint getBlockCount(uint size) const { return (size + blockSize - 1) / blockSize; }
    // returns the bytes of a row
    uint getPitch(uint width) const { return roundUp(getBlockCount(width) * blockBytes, 4); }
    bool isCompressed() const { return blockSize > 1; }
    bool isPaletted() const { return name == D3DFMT_P8; }
    bool isDepth() const { return resource == DXGI_FORMAT_R32G8X24_TYPELESS; }
    // tells that a texture returns the result of a comparison with its depth
    bool hasComparison() const { return isDepth() && name != D3DFMT_INTZ; }
    // returns the number of the largest depth, the byte above it belongs to the stencil
    uint32 getDepthLimit() const { return blockBytes == 2 ? 0xffff : 0xffffff; }
    // the drivers of today do not have these formats, a game which finds one of them uses it and loses its transparency or most of its colors
    bool isOffered() const { return name != D3DFMT_R8G8B8 && name != D3DFMT_R3G3B2 && name != D3DFMT_A8R3G3B2 && name != D3DFMT_X4R4G4B4; }
    // colors which come from a palette or from a block cannot be drawn
    bool isDrawable() const { return !isCompressed() && !isDepth() && !isPaletted() && name != D3DFMT_R8G8B8; }

    D3DFORMAT name;
    uint blockBytes; // size of a pixel or of a compressed block
    DXGI_FORMAT resource;
    DXGI_FORMAT view;
    DXGI_FORMAT srgbView; // for textures and targets which store gamma corrected colors
    uint blockSize = 1;
    PixelFormat pixels = {}; // where the channels are, for conversions and color keys
    bool converted = false; // tells that the graphics card has no such format
    uint channels = 4; // a texture is one in those which the format does not have
};

namespace format
{
    // returns nothing for a format which is not supported
    const Format* find(D3DFORMAT name);
}

#endif
