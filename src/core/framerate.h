/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef FRAMERATE_H
#define FRAMERATE_H

#include "types.h"

#include <algorithm>
#include <chrono>
#include <vector>

// counts the images which a game shows and has a small picture of their number per second
class FrameRate
{
public:
    static constexpr uint HEIGHT = 7;

    // returns how much the picture is enlarged in a window
    static uint getScale(uint windowHeight) { return std::max(windowHeight / 200, 1u); }

    // counts an image and tells whether there is a new picture
    bool count();

    uint getWidth() const { return static_cast<uint>(m_pixels.size()) / HEIGHT; }
    // the pixels have the format DXGI_FORMAT_B8G8R8A8_UNORM
    const uint32* getPixels() const { return m_pixels.data(); }

private:
    std::vector<uint32> m_pixels;
    uint m_count = 0; // images since the start
    std::chrono::steady_clock::time_point m_start;
};

#endif
