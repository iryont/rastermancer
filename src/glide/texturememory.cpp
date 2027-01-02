/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "texturememory.h"
#include <core/pixelformat.h>

#include <vector>

// the bits of a color are missing when it comes from a table
static constexpr PixelFormat FORMATS[] = {
    {1, 0xe0, 0x1c, 0x03}, // GR_TEXFMT_RGB_332
    {1}, // GR_TEXFMT_YIQ_422
    {1, 0xff, 0xff, 0xff, 0xff}, // GR_TEXFMT_ALPHA_8
    {1, 0xff, 0xff, 0xff}, // GR_TEXFMT_INTENSITY_8
    {1, 0x0f, 0x0f, 0x0f, 0xf0}, // GR_TEXFMT_ALPHA_INTENSITY_44
    {1}, // GR_TEXFMT_P_8
    {1}, // GR_TEXFMT_P_8_6666_EXT
    {1},
    {2, 0xe0, 0x1c, 0x03, 0xff00}, // GR_TEXFMT_ARGB_8332
    {2, 0, 0, 0, 0xff00}, // GR_TEXFMT_AYIQ_8422
    {2, 0xf800, 0x07e0, 0x001f}, // GR_TEXFMT_RGB_565
    {2, 0x7c00, 0x03e0, 0x001f, 0x8000}, // GR_TEXFMT_ARGB_1555
    {2, 0x0f00, 0x00f0, 0x000f, 0xf000}, // GR_TEXFMT_ARGB_4444
    {2, 0x00ff, 0x00ff, 0x00ff, 0xff00}, // GR_TEXFMT_ALPHA_INTENSITY_88
    {2, 0, 0, 0, 0xff00}, // GR_TEXFMT_AP_88
    {2},
};

TextureSource TextureSource::create(uint32 address, int smallLod, int largeLod, int aspect, int format, uint evenOdd)
{
    if(std::min(smallLod, largeLod) < 0 || std::max(smallLod, largeLod) > 8 || std::abs(aspect) > 3)
        return {address};

    return {
        .address = address,
        .smallLod = static_cast<uint8>(smallLod),
        .largeLod = static_cast<uint8>(largeLod),
        .aspect = static_cast<int8>(aspect),
        .format = static_cast<uint8>(format & 15),
        .evenOdd = static_cast<uint8>(evenOdd),
    };
}

uint TextureSource::getAddress(uint lod) const
{
    uint result = address;
    uint first = largeLod;
    if(settings.multibase && lod < 8) {
        // 256 stays at the address of the texture, 128 and 64 have a base of their own and all smaller ones follow that of 32,
        // also when the largest level is one of them
        first = std::max(lod, 5u);
        result = settings.bases[7 - first];
    }

    // one which lies beyond the memory must not come back to its start
    result = std::min(result, TextureMemory::SIZE);
    for(uint level = first; level > lod; level--)
        result += hasLevel(level) ? getSize(level) : 0;

    return result;
}

uint TextureSource::getSize() const
{
    uint texels = 0;
    for(int lod = largeLod; lod >= smallLod; lod--) {
        if(hasLevel(lod))
            texels += std::max(2u, getWidth(lod)) * std::max(2u, getHeight(lod));
    }

    return roundUp(texels * (format < GR_TEXFMT_16BIT ? 1 : 2), 8);
}

void TextureMemory::write(uint address, std::span<const uint8> data)
{
    if(address >= SIZE || data.size() > SIZE - address)
        return;

    std::ranges::copy(data, &m_memory[address]);

    // the levels of a texture with several bases can be anywhere
    std::erase_if(m_textures, [&](const auto& entry) { return entry.first.settings.multibase || (entry.first.address < address + data.size() && address < entry.first.address + entry.first.getSize()); });
}

void TextureMemory::writeTable(uint table, const void* data, int first, int last)
{
    if(table >= GR_TEXTABLE_PALETTE) {
        // the colors of an ordinary palette have no alpha, which is the same as one which is fully on
        for(int i = first; i <= last; i++) {
            const uint32 color = static_cast<const uint32*>(data)[i];

            // the extended palette repeats the first two bits of each six-bit component
            m_tables[GR_TEXTABLE_PALETTE][i & 255] = table == GR_TEXTABLE_PALETTE_6666_EXT ? (color & 0xfcfcfcfc) | (color >> 6 & 0x03030303) : color | 0xff000000;
        }
    } else if(data) {
        // the bits of a texel are yyyyiiqq, all combinations of them make a palette
        const uint32* packed = static_cast<const GuNccTable*>(data)->packedData;
        for(uint texel = 0; texel < 256; texel++) {
            const auto channel = [&](uint index) {
                const auto getDifference = [&](uint entry) { return static_cast<int32>(packed[entry] << (5 + 9 * index)) >> 23; };
                const int luminance = packed[texel >> 6] >> (texel >> 4 & 3) * 8 & 0xff;
                return static_cast<uint32>(std::clamp(luminance + getDifference(4 + (texel >> 2 & 3)) + getDifference(8 + (texel & 3)), 0, 255));
            };

            m_tables[table][texel] = 0xff000000 | channel(0) << 16 | channel(1) << 8 | channel(2);
        }
    }
}

const Image& TextureMemory::getImage(const TextureSource& source)
{
    const ColorTable* table = getTable(source);
    Texture& texture = m_textures[source];
    if(!texture.image.view || (table && texture.colors != *table)) {
        texture.image = createImage(source, table);
        if(table)
            texture.colors = *table;
    }

    return texture.image;
}

const TextureMemory::ColorTable* TextureMemory::getTable(const TextureSource& source) const
{
    switch(source.format) {
        case GR_TEXFMT_YIQ_422:
        case GR_TEXFMT_AYIQ_8422:
            return &m_tables[source.settings.nccTable];
        case GR_TEXFMT_P_8:
        case GR_TEXFMT_P_8_6666_EXT:
        case GR_TEXFMT_AP_88:
            return &m_tables[GR_TEXTABLE_PALETTE];
        default:
            return nullptr;
    }
}

// tells whether each channel of a color lies between those of two others, their order does not matter
static bool isBetween(uint32 color, const std::array<uint32, 2>& range)
{
    for(uint shift = 0; shift < 24; shift += 8) {
        const auto getChannel = [&](uint32 value) { return value >> shift & 0xff; };
        const auto [low, high] = std::minmax({getChannel(range[0]), getChannel(range[1])});
        if(getChannel(color) < low || getChannel(color) > high)
            return false;
    }

    return true;
}

Image TextureMemory::createImage(const TextureSource& source, const ColorTable* table) const
{
    std::vector<std::vector<uint32>> levels;
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    for(int lod = source.largeLod; lod >= source.smallLod; lod--) {
        auto& texels = levels.emplace_back(source.getWidth(lod) * source.getHeight(lod));
        data.push_back({texels.data(), source.getWidth(lod) * 4});

        const uint address = source.getAddress(lod);
        if(!source.hasLevel(lod) || address > SIZE - source.getSize(lod))
            continue;

        const PixelFormat& format = FORMATS[source.format];
        if(table && format.bytes == 1)
            std::ranges::transform(std::span(&m_memory[address], texels.size()), texels.begin(), [&](uint8 index) { return (*table)[index]; });
        else {
            // the low byte of a texel selects the color, channels without bits are fully on and let it pass, the alpha is always the one of the texel
            format.decode(&m_memory[address], texels, true);
            for(uint i = 0; table && i < texels.size(); i++)
                texels[i] &= (*table)[m_memory[address + i * format.bytes]] | 0xff000000;
        }

        if(source.settings.hasChromaRange)
            std::ranges::replace_if(texels, [&](uint32 texel) { return isBetween(texel, source.settings.chromaRange); }, 0);
    }

    const CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_B8G8R8A8_UNORM, source.getWidth(source.largeLod), source.getHeight(source.largeLod), 1, static_cast<uint>(levels.size()), D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE);
    return g_renderer.createImage(desc, data.data());
}
