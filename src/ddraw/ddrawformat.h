/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DDRAWFORMAT_H
#define DDRAWFORMAT_H

#include <d3d9.h>
#include <ddraw.h>
#include <span>

// a pixel format in the words of DirectDraw and of Direct3D 9
struct DrawFormat
{
    D3DFORMAT name;
    DDPIXELFORMAT desc;
};

namespace ddrawformat
{
    // return the formats in the order in which the games get to know them
    std::span<const DrawFormat> getTextureFormats();
    std::span<const DrawFormat> getDepthFormats();
    // returns D3DFMT_UNKNOWN for a format which is not supported
    D3DFORMAT findFormatName(const DDPIXELFORMAT& desc);
}

#endif
