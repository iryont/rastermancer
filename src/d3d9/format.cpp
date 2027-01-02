/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "format.h"

#include <algorithm>
#include <bit>
#include <cstring>

// describes a format whose pixels are converted
static constexpr Format convert(D3DFORMAT name, const PixelFormat& pixels)
{
    // the alpha of a format which has none always is one, but the colors of a palette bring their own
    if(pixels.red && !pixels.alpha)
        return {name, pixels.bytes, DXGI_FORMAT_B8G8R8X8_TYPELESS, DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM_SRGB, 1, pixels, true};

    return {name, pixels.bytes, DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 1, pixels, true};
}

// describes a format which has no gamma corrected variant
static constexpr Format plain(D3DFORMAT name, uint bytes, DXGI_FORMAT format, uint channels = 4)
{
    return {.name = name, .blockBytes = bytes, .resource = format, .view = format, .srgbView = format, .channels = channels};
}

// every depth buffer has the same format on the graphics card
static constexpr Format depth(D3DFORMAT name, uint bytes)
{
    return {
        .name = name,
        .blockBytes = bytes,
        .resource = DXGI_FORMAT_R32G8X24_TYPELESS,
        .view = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,
        .srgbView = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,
        .converted = true,
    };
}

static constexpr Format FORMATS[] = {
    {D3DFMT_A8R8G8B8, 4, DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 1, {4, 0xff0000, 0xff00, 0xff, 0xff000000}},
    {D3DFMT_X8R8G8B8, 4, DXGI_FORMAT_B8G8R8X8_TYPELESS, DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM_SRGB, 1, {4, 0xff0000, 0xff00, 0xff}},
    {D3DFMT_A8B8G8R8, 4, DXGI_FORMAT_R8G8B8A8_TYPELESS, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1, {4, 0xff, 0xff00, 0xff0000, 0xff000000}},
    {D3DFMT_DXT1, 8, DXGI_FORMAT_BC1_TYPELESS, DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM_SRGB, 4},
    {D3DFMT_DXT2, 16, DXGI_FORMAT_BC2_TYPELESS, DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM_SRGB, 4},
    {D3DFMT_DXT3, 16, DXGI_FORMAT_BC2_TYPELESS, DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM_SRGB, 4},
    {D3DFMT_DXT4, 16, DXGI_FORMAT_BC3_TYPELESS, DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM_SRGB, 4},
    {D3DFMT_DXT5, 16, DXGI_FORMAT_BC3_TYPELESS, DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM_SRGB, 4},
    convert(D3DFMT_X8B8G8R8, {4, 0xff, 0xff00, 0xff0000}),
    convert(D3DFMT_A2R10G10B10, {4, 0x3ff00000, 0xffc00, 0x3ff, 0xc0000000}),
    convert(D3DFMT_R8G8B8, {3, 0xff0000, 0xff00, 0xff}),
    convert(D3DFMT_R5G6B5, {2, 0xf800, 0x07e0, 0x001f}),
    convert(D3DFMT_X1R5G5B5, {2, 0x7c00, 0x03e0, 0x001f}),
    convert(D3DFMT_A1R5G5B5, {2, 0x7c00, 0x03e0, 0x001f, 0x8000}),
    convert(D3DFMT_A4R4G4B4, {2, 0x0f00, 0x00f0, 0x000f, 0xf000}),
    convert(D3DFMT_X4R4G4B4, {2, 0x0f00, 0x00f0, 0x000f}),
    convert(D3DFMT_A8R3G3B2, {2, 0xe0, 0x1c, 0x03, 0xff00}),
    convert(D3DFMT_R3G3B2, {1, 0xe0, 0x1c, 0x03}),
    convert(D3DFMT_L8, {1, 0xff, 0xff, 0xff}),
    convert(D3DFMT_A8L8, {2, 0xff, 0xff, 0xff, 0xff00}),
    convert(D3DFMT_L16, {2, 0xffff, 0xffff, 0xffff}),
    convert(D3DFMT_A4L4, {1, 0x0f, 0x0f, 0x0f, 0xf0}),
    convert(D3DFMT_P8, {1}),
    plain(D3DFMT_A8, 1, DXGI_FORMAT_A8_UNORM),
    plain(D3DFMT_A2B10G10R10, 4, DXGI_FORMAT_R10G10B10A2_UNORM),
    plain(D3DFMT_G16R16, 4, DXGI_FORMAT_R16G16_UNORM, 2),
    plain(D3DFMT_A16B16G16R16, 8, DXGI_FORMAT_R16G16B16A16_UNORM),
    plain(D3DFMT_V8U8, 2, DXGI_FORMAT_R8G8_SNORM, 2),
    plain(D3DFMT_Q8W8V8U8, 4, DXGI_FORMAT_R8G8B8A8_SNORM),
    plain(D3DFMT_V16U16, 4, DXGI_FORMAT_R16G16_SNORM, 2),
    plain(D3DFMT_R16F, 2, DXGI_FORMAT_R16_FLOAT, 1),
    plain(D3DFMT_G16R16F, 4, DXGI_FORMAT_R16G16_FLOAT, 2),
    plain(D3DFMT_A16B16G16R16F, 8, DXGI_FORMAT_R16G16B16A16_FLOAT),
    plain(D3DFMT_R32F, 4, DXGI_FORMAT_R32_FLOAT, 1),
    plain(D3DFMT_G32R32F, 8, DXGI_FORMAT_R32G32_FLOAT, 2),
    plain(D3DFMT_A32B32G32R32F, 16, DXGI_FORMAT_R32G32B32A32_FLOAT),
    depth(D3DFMT_D16, 2),
    depth(D3DFMT_D16_LOCKABLE, 2),
    depth(D3DFMT_D15S1, 2),
    depth(D3DFMT_D24S8, 4),
    depth(D3DFMT_D24X8, 4),
    depth(D3DFMT_D24X4S4, 4),
    depth(D3DFMT_D24FS8, 4),
    depth(D3DFMT_D32, 4),
    depth(D3DFMT_INTZ, 4),
};

void Format::decode(const uint8* source, std::span<uint32> destination) const
{
    if(!isDepth()) {
        pixels.decode(source, destination);
        return;
    }

    const uint32 limit = getDepthLimit();

    pixelformat::withPixelType(blockBytes, [&]<typename T>(T) {
        const auto* depths = reinterpret_cast<const T*>(source);
        for(size_t i = 0; i < destination.size(); i++) {
            uint32 depth = 0;
            std::memcpy(&depth, &depths[i], sizeof(T));
            destination[i] = std::bit_cast<uint32>(static_cast<float>(depth & limit) / limit);
        }
    });
}

void Format::encode(std::span<const uint32> source, uint8* destination) const
{
    if(!isDepth()) {
        pixels.encode(source, destination);
        return;
    }

    const double limit = getDepthLimit();

    pixelformat::withPixelType(blockBytes, [&]<typename T>(T) {
        auto* depths = reinterpret_cast<T*>(destination);
        for(size_t i = 0; i < source.size(); i++) {
            const int depth = static_cast<int>(std::bit_cast<float>(source[i]) * limit + 0.5);
            std::memcpy(&depths[i], &depth, sizeof(T));
        }
    });
}

const Format* format::find(D3DFORMAT name)
{
    const Format* format = std::ranges::find(FORMATS, name, &Format::name);
    return format == std::end(FORMATS) ? nullptr : format;
}
