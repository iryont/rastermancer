/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef QUAD_H
#define QUAD_H

#ifdef __cplusplus
#include "shadertypes.h"
#endif

// constants of quad.hlsl, included by the C++ code and by the shader

// a rectangle to draw, an area is the left, top, right and bottom edge of a part where the whole image spans 0 to 1
struct Quad
{
    float4 destination;
    float4 source;
    float4 color;
    float depth;
    float2 resolution; // of the game, only the image for the screen needs it
    float reserved;
};

// brightness of the channels for each of their values
struct Gamma
{
    float4 ramp[256];
};

#endif
