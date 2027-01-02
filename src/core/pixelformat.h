/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef PIXELFORMAT_H
#define PIXELFORMAT_H

#include "types.h"

#include <array>
#include <cstring>
#include <span>

// tells which bits of a pixel belong to which channel
struct PixelFormat
{
    // convert a row between this format and DXGI_FORMAT_B8G8R8A8_UNORM,
    // the first cards repeated the bits of a channel to fill the 8 bits, otherwise it becomes the nearest color
    void decode(const void* source, std::span<uint32> destination, bool repeatBits = false) const;
    void encode(std::span<const uint32> source, void* destination) const;
    // returns the bits which matter when two pixels are compared, those of a palette have no channels
    uint32 getMask() const { return red ? red | green | blue | alpha : 0xff; }

    uint bytes;
    uint32 red, green, blue, alpha;
};

namespace pixelformat
{
    // calls a generic lambda with an empty pixel whose type has the given size,
    // so the loops in it exist once for each size and do not have to look at the size for every pixel
    template<typename F>
    void withPixelType(uint size, const F& function) {
        switch(size) {
            case 1:
                return function(uint8());
            case 2:
                return function(uint16());
            case 3:
                return function(std::array<uint8, 3>());
            case 4:
                return function(uint32());
        }
    }

    // compares a pixel with a color key, the mask has the channels of the format
    template<typename T>
    bool isKey(const T& pixel, uint32 key, uint32 mask) {
        uint32 value = 0;
        std::memcpy(&value, &pixel, sizeof(T));
        return ((value ^ key) & mask) == 0;
    }

    // replaces converted pixels of a row with a mark where the game has not changed the original ones, whose size is in bytes
    void markUnchanged(const void* pixels, const void* original, uint size, uint32 mark, std::span<uint32> converted);
}

#endif
