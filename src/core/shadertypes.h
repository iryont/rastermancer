/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SHADERTYPES_H
#define SHADERTYPES_H

#include "types.h"

// the types of HLSL for headers which C++ code and shaders share

struct uint2
{
    uint x, y;
};

struct uint4
{
    uint x, y, z, w;
};

struct int4
{
    int x, y, z, w;
};

struct float2
{
    float x, y;
};

struct float3
{
    float x, y, z;
};

struct float4
{
    float x, y, z, w;
};

struct float4x4
{
    float m[4][4];
};

#define row_major

// returns the channels of an ARGB color, which has 8 bits for each of them, from 0 to 1
inline float4 toFloat4(uint32 color) { return {(color >> 16 & 0xff) / 255.0f, (color >> 8 & 0xff) / 255.0f, (color & 0xff) / 255.0f, (color >> 24) / 255.0f}; }

#endif
