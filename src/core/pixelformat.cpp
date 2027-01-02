/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "pixelformat.h"

#include <bit>

// scales a channel between its own bits and 8 bits, both factors have 16 bits behind the point
struct Channel
{
    // a channel which the format does not have is fully on,
    // its share of 24 ones has its bits written over and over and gives the upper 8 of them, its share of 255 is rounded to the nearest color
    Channel(uint32 mask, bool repeatBits = false) : mask(mask), shift(mask ? std::countr_zero(mask) : 0), decodeFactor(mask ? (repeatBits ? 0xffffff : 0xff0000) / (mask >> shift) : 0), decodeOffset(!mask ? 255 << 16 : repeatBits ? 0 : 0x8000), encodeFactor((mask >> shift << 16) / 255) { }

    uint32 decode(uint32 pixel) const { return (((pixel & mask) >> shift) * decodeFactor + decodeOffset) >> 16; }
    uint32 encode(uint32 value) const { return (value * encodeFactor + 0x8000) >> 16 << shift; }

    uint32 mask;
    uint shift;
    uint32 decodeFactor;
    uint32 decodeOffset;
    uint32 encodeFactor;
};

void PixelFormat::decode(const void* source, std::span<uint32> destination, bool repeatBits) const
{
    const Channel r(red, repeatBits), g(green, repeatBits), b(blue, repeatBits), a(alpha, repeatBits);

    pixelformat::withPixelType(bytes, [&]<typename T>(T) {
        const auto* pixels = static_cast<const T*>(source);
        for(size_t i = 0; i < destination.size(); i++) {
            uint32 pixel = 0;
            std::memcpy(&pixel, &pixels[i], sizeof(T));
            destination[i] = a.decode(pixel) << 24 | r.decode(pixel) << 16 | g.decode(pixel) << 8 | b.decode(pixel);
        }
    });
}

void PixelFormat::encode(std::span<const uint32> source, void* destination) const
{
    const Channel r = red, g = green, b = blue, a = alpha;

    pixelformat::withPixelType(bytes, [&]<typename T>(T) {
        auto* pixels = static_cast<T*>(destination);
        for(size_t i = 0; i < source.size(); i++) {
            const uint32 color = source[i];
            const uint32 pixel = a.encode(color >> 24) | r.encode(color >> 16 & 0xff) | g.encode(color >> 8 & 0xff) | b.encode(color & 0xff);
            std::memcpy(&pixels[i], &pixel, sizeof(T));
        }
    });
}

void pixelformat::markUnchanged(const void* pixels, const void* original, uint size, uint32 mark, std::span<uint32> converted)
{
    withPixelType(size, [&]<typename T>(T) {
        const auto* const now = static_cast<const T*>(pixels);
        const auto* const before = static_cast<const T*>(original);
        for(size_t i = 0; i < converted.size(); i++)
            converted[i] = now[i] == before[i] ? mark : converted[i];
    });
}
