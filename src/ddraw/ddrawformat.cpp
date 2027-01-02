/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "ddrawformat.h"

#include <algorithm>

static constexpr DDPIXELFORMAT describe(DWORD flags, DWORD bits, DWORD red = 0, DWORD green = 0, DWORD blue = 0, DWORD alpha = 0)
{
    return {sizeof(DDPIXELFORMAT), flags | (alpha ? DDPF_ALPHAPIXELS : 0), 0, {bits}, {red}, {green}, {blue}, {alpha}};
}

static constexpr DDPIXELFORMAT describe(D3DFORMAT name)
{
    return {sizeof(DDPIXELFORMAT), DDPF_FOURCC, static_cast<DWORD>(name)};
}

static constexpr DrawFormat TEXTURE_FORMATS[] = {
    {D3DFMT_X1R5G5B5, describe(DDPF_RGB, 16, 0x7c00, 0x03e0, 0x001f)},
    {D3DFMT_A1R5G5B5, describe(DDPF_RGB, 16, 0x7c00, 0x03e0, 0x001f, 0x8000)},
    {D3DFMT_A4R4G4B4, describe(DDPF_RGB, 16, 0x0f00, 0x00f0, 0x000f, 0xf000)},
    {D3DFMT_R5G6B5, describe(DDPF_RGB, 16, 0xf800, 0x07e0, 0x001f)},
    {D3DFMT_X8R8G8B8, describe(DDPF_RGB, 32, 0xff0000, 0xff00, 0xff)},
    {D3DFMT_A8R8G8B8, describe(DDPF_RGB, 32, 0xff0000, 0xff00, 0xff, 0xff000000)},
    {D3DFMT_P8, describe(DDPF_RGB | DDPF_PALETTEINDEXED8, 8)},
    {D3DFMT_L8, describe(DDPF_LUMINANCE, 8, 0xff)},
    {D3DFMT_A8L8, describe(DDPF_LUMINANCE, 16, 0xff, 0, 0, 0xff00)},
    {D3DFMT_V8U8, describe(DDPF_BUMPDUDV, 16, 0xff, 0xff00)},
    {D3DFMT_DXT1, describe(D3DFMT_DXT1)},
    {D3DFMT_DXT2, describe(D3DFMT_DXT2)},
    {D3DFMT_DXT3, describe(D3DFMT_DXT3)},
    {D3DFMT_DXT4, describe(D3DFMT_DXT4)},
    {D3DFMT_DXT5, describe(D3DFMT_DXT5)},
};

// formats which a surface can have, but which nobody should choose for a texture
static constexpr DrawFormat OTHER_FORMATS[] = {
    {D3DFMT_R8G8B8, describe(DDPF_RGB, 24, 0xff0000, 0xff00, 0xff)},
    {D3DFMT_A8, describe(DDPF_ALPHA, 8)},
};

static constexpr DrawFormat DEPTH_FORMATS[] = {
    {D3DFMT_D16, describe(DDPF_ZBUFFER, 16, 0, 0xffff)},
    {D3DFMT_D24X8, describe(DDPF_ZBUFFER, 32, 0, 0xffffff)},
    {D3DFMT_D24S8, describe(DDPF_ZBUFFER | DDPF_STENCILBUFFER, 32, 8, 0xffffff, 0xff000000)},
    {D3DFMT_D24X8, describe(DDPF_ZBUFFER, 24, 0, 0xffffff)},
};

std::span<const DrawFormat> ddrawformat::getTextureFormats()
{
    return TEXTURE_FORMATS;
}

std::span<const DrawFormat> ddrawformat::getDepthFormats()
{
    return DEPTH_FORMATS;
}

static bool isEqual(const DDPIXELFORMAT& a, const DDPIXELFORMAT& b)
{
    static constexpr DWORD KINDS =
        DDPF_FOURCC |
        DDPF_PALETTEINDEXED8 |
        DDPF_ALPHA |
        DDPF_ALPHAPIXELS |
        DDPF_LUMINANCE |
        DDPF_BUMPDUDV |
        DDPF_ZBUFFER |
        DDPF_STENCILBUFFER;

    if((a.dwFlags ^ b.dwFlags) & KINDS)
        return false;
    if(a.dwFlags & DDPF_FOURCC)
        return a.dwFourCC == b.dwFourCC;

    // many games leave the masks out where they do not matter
    if(a.dwFlags & (DDPF_PALETTEINDEXED8 | DDPF_ALPHA | DDPF_ZBUFFER))
        return a.dwRGBBitCount == b.dwRGBBitCount;

    return a.dwRGBBitCount == b.dwRGBBitCount && a.dwRBitMask == b.dwRBitMask && a.dwGBitMask == b.dwGBitMask && a.dwBBitMask == b.dwBBitMask;
}

D3DFORMAT ddrawformat::findFormatName(const DDPIXELFORMAT& desc)
{
    for(const std::span<const DrawFormat> formats : {getTextureFormats(), getDepthFormats(), std::span<const DrawFormat>(OTHER_FORMATS)}) {
        const auto format = std::ranges::find_if(formats, [&](const DrawFormat& entry) { return isEqual(entry.desc, desc); });
        if(format != formats.end())
            return format->name;
    }

    return D3DFMT_UNKNOWN;
}
