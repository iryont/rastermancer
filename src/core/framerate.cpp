/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "framerate.h"

#include <cmath>
#include <string>

bool FrameRate::count()
{
    // nobody could read a number which changes with every image
    const auto now = std::chrono::steady_clock::now();
    const std::chrono::duration<float> elapsed = now - m_start;
    m_count++;
    if(elapsed.count() < 0.5f)
        return false;

    const std::string number = std::to_string(std::lround(m_count / elapsed.count()));
    m_count = 0;
    m_start = now;

    static constexpr uint32 BLACK = 0xff000000, YELLOW = 0xffffff00;

    // the shapes of the digits as octal numbers, which have the three pixels of a row in each place
    static constexpr uint SHAPES[] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};

    // each digit has 3 x 5 pixels and a black edge around them
    const uint width = static_cast<uint>(number.size()) * 4 + 1;
    m_pixels.assign(width * HEIGHT, BLACK);
    for(uint i = 0; i < number.size(); i++) {
        for(uint pixel = 0; pixel < 15; pixel++) {
            if(SHAPES[number[i] - '0'] >> (14 - pixel) & 1)
                m_pixels[(pixel / 3 + 1) * width + i * 4 + pixel % 3 + 1] = YELLOW;
        }
    }

    return true;
}
