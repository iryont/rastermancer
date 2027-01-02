/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "texturefile.h"
#include "glidestate.h"

#include <bit>
#include <fstream>
#include <string>

// reads numbers which have their high byte first
template<typename T>
static void readNumbers(std::istream& stream, T&& numbers)
{
    stream.read(reinterpret_cast<char*>(std::data(numbers)), std::span(numbers).size_bytes());
    for(auto& number : numbers)
        number = std::byteswap(number);
}

bool texturefile::read(const char* path, Gu3dfInfo* info, bool readLevels)
{
    // the names are in the order of the formats, the empty ones do not occur in files
    static constexpr const char* NAMES[] = {"RGB332", "YIQ", "A8", "I8", "AI44", "P8", "", "", "ARGB8332", "AYIQ8422", "RGB565", "ARGB1555", "ARGB4444", "AI88", "AP88"};

    // a file starts with "3df v1.1 argb1555 lod range: 1 256 aspect ratio: 1 1"
    std::ifstream stream(path, std::ios::binary);
    std::string word, format;
    uint smallSize = 0, largeSize = 0, aspectWidth = 0, aspectHeight = 0;
    if(!(stream >> word) || word != "3df" || !(stream >> word) || !word.starts_with('v') || word.size() == 1)
        return false;
    if(!(stream >> format >> word) || word != "lod" || !(stream >> word) || word != "range:")
        return false;
    if(!(stream >> smallSize >> largeSize >> word) || word != "aspect" || !(stream >> word) || word != "ratio:")
        return false;

    stream >> aspectWidth >> aspectHeight;
    stream.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    const auto entry = std::ranges::find_if(NAMES, [&](const char* name) { return !_stricmp(name, format.c_str()); });

    const bool valid =
        std::has_single_bit(smallSize) &&
        std::has_single_bit(largeSize) &&
        std::has_single_bit(aspectWidth) &&
        std::has_single_bit(aspectHeight) &&
        smallSize <= largeSize &&
        largeSize <= 256;

    if(!stream || !valid || entry == std::end(NAMES))
        return false;

    TextureSource texture;
    texture.smallLod = std::countr_zero(smallSize);
    texture.largeLod = std::countr_zero(largeSize);

    texture.aspect = std::countr_zero(aspectWidth) - std::countr_zero(aspectHeight);
    if(texture.aspect < -3 || texture.aspect > 3)
        return false;

    texture.format = static_cast<uint8>(entry - NAMES);
    texture.evenOdd = GR_MIPMAPLEVELMASK_BOTH;

    info->width = texture.getWidth(texture.largeLod);
    info->height = texture.getHeight(texture.largeLod);
    info->smallLod = texture.smallLod;
    info->largeLod = texture.largeLod;
    info->aspectRatio = texture.aspect;
    info->format = texture.format;
    info->size = texture.getDataSize();

    if(!readLevels)
        return true;

    if(texture.format == GR_TEXFMT_YIQ_422 || texture.format == GR_TEXFMT_AYIQ_8422) {
        uint16 luminances[16] = {};
        readNumbers(stream, luminances);
        std::ranges::copy(luminances, info->nccTable.yRGB);

        const auto readColor = [&](int16 (&color)[3]) {
            readNumbers(stream, color);

            // the original keeps nine bits of each difference and gives them to the game without a sign
            for(auto& channel : color)
                channel &= 0x1ff;

            return color[0] << 18 | color[1] << 9 | color[2];
        };

        std::memcpy(info->nccTable.packedData, info->nccTable.yRGB, sizeof(info->nccTable.yRGB));
        uint32* next = info->nccTable.packedData + 4;
        for(auto& color : info->nccTable.iRGB)
            *next++ = readColor(color);
        for(auto& color : info->nccTable.qRGB)
            *next++ = readColor(color);
    } else if(texture.format == GR_TEXFMT_P_8 || texture.format == GR_TEXFMT_AP_88)
        readNumbers(stream, info->palette);

    const uint size = info->size;
    if(texture.format >= GR_TEXFMT_16BIT)
        readNumbers(stream, std::span(static_cast<uint16*>(info->data), size / 2));
    else
        stream.read(static_cast<char*>(info->data), size);

    return !stream.fail();
}
