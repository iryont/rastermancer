/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef TEXTUREMEMORY_H
#define TEXTUREMEMORY_H

#include <core/renderer.h>

#include <algorithm>
#include <array>
#include <compare>
#include <map>

enum TextureFormat : uint8
{
    GR_TEXFMT_YIQ_422 = 0x1,
    GR_TEXFMT_P_8 = 0x5,
    GR_TEXFMT_P_8_6666_EXT = 0x6,
    GR_TEXFMT_16BIT = 0x8, // this one and all above have two bytes per texel
    GR_TEXFMT_AYIQ_8422 = 0x9,
    GR_TEXFMT_AP_88 = 0xe,
};

enum TextureTable : uint8
{
    GR_TEXTABLE_NCC0 = 0,
    GR_TEXTABLE_NCC1 = 1,
    GR_TEXTABLE_PALETTE = 2,
    GR_TEXTABLE_PALETTE_6666_EXT = 3,
};

// colors of a texture which belong to its luminance, its in-phase and its quadrature bits
struct GuNccTable
{
    uint8 yRGB[16];
    int16 iRGB[4][3];
    int16 qRGB[4][3];
    // the same once more and all that the card gets: four luminances in a number, then three colors with nine bits, the highest one is the sign
    uint32 packedData[12];
};

// what a game sets for a unit and not for a single texture
struct TextureSettings
{
    auto operator<=>(const TextureSettings&) const = default;

    uint8 nccTable = 0;
    bool multibase = false;
    bool hasChromaRange = false; // makes the texels between two colors transparent
    std::array<uint32, 3> bases = {}; // of the levels 128, 64 and all smaller ones together
    std::array<uint32, 2> chromaRange = {};
};

// place and layout of a texture in the memory of its unit, the sizes and the aspect ratio are logarithms
struct TextureSource
{
    auto operator<=>(const TextureSource&) const = default;

    // takes the numbers of a game, a texture which the card cannot have stays empty
    static TextureSource create(uint32 address, int smallLod, int largeLod, int aspect, int format, uint evenOdd);
    // the levels follow each other from the largest one on, with several bases the largest ones lie at places of their own
    uint getAddress(uint lod) const;
    // the aspect ratio only makes the shorter side smaller
    uint getWidth(int lod) const { return 1 << std::clamp(lod + aspect, 0, lod); }
    uint getHeight(int lod) const { return 1 << std::clamp(lod - aspect, 0, lod); }
    // size of a row and of a level in bytes
    uint getPitch(uint lod) const { return getWidth(lod) * (format < GR_TEXFMT_16BIT ? 1 : 2); }
    uint getSize(uint lod) const { return getPitch(lod) * getHeight(lod); }
    // a texture can leave its even or its odd levels to the other unit
    bool hasLevel(uint lod) const { return evenOdd >> (lod & 1) & 1; }
    // size of all levels as a game passes them
    uint getDataSize() const { return getAddress(smallLod) - address + (hasLevel(smallLod) ? getSize(smallLod) : 0); }
    // size which the card reserves for them: a level has at least two texels in each direction, and the sum is rounded up to eight bytes
    uint getSize() const;

    uint32 address = 0;
    uint8 smallLod = 0;
    uint8 largeLod = 0;
    int8 aspect = 0;
    uint8 format = 0;
    uint8 evenOdd = 0;
    TextureSettings settings;
};

// memory of a texture unit, the game itself decides where in it a texture lies
class TextureMemory
{
public:
    static constexpr uint SIZE = 4 << 20;

    void write(uint address, std::span<const uint8> data);
    void writeTable(uint table, const void* data, int first, int last);
    const Image& getImage(const TextureSource& source);

private:
    typedef std::array<uint32, 256> ColorTable;

    // many games load another table before each texture, so a texture remembers its colors instead of being made again
    struct Texture
    {
        Image image;
        ColorTable colors;
    };

    // returns nothing for a format which has its colors in the texels
    const ColorTable* getTable(const TextureSource& source) const;
    Image createImage(const TextureSource& source, const ColorTable* table) const;

    std::array<uint8, SIZE> m_memory = {};
    std::map<TextureSource, Texture> m_textures;
    ColorTable m_tables[3] = {};
};

#endif
