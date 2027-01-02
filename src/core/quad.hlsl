/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

// draws a rectangle of an image or a color, used for everything which is no geometry of the game

#include "quad.h"

cbuffer QuadConstants : register(b0)
{
    Quad quad;
};

cbuffer GammaConstants : register(b1)
{
    Gamma gamma;
};

Texture2D<float4> image : register(t0);
Texture2DMS<float> samples : register(t1);
SamplerState filter : register(s0); // blends the pixels of the image or takes the nearest one

struct Vertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD;
};

Vertex corner(uint index : SV_VertexID) {
    float2 c = float2(index & 1, index >> 1);
    float2 p = lerp(quad.destination.xy, quad.destination.zw, c);

    Vertex v;
    v.position = float4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, quad.depth, 1.0);
    v.uv = lerp(quad.source.xy, quad.source.zw, c);
    return v;
}

float4 fill() : SV_Target {
    return quad.color;
}

float4 copy(Vertex v) : SV_Target {
    return image.Sample(filter, v.uv);
}

// leaves out the pixels which carry the given color, it marks those which have not changed
float4 copychanged(Vertex v) : SV_Target {
    float4 texel = image.Sample(filter, v.uv);
    if(all(abs(texel - quad.color) < 0.5 / 255.0))
        discard;

    return texel;
}

// leaves out the pixels which have a negative depth, it marks those which have not changed
float copydepth(Vertex v) : SV_Depth {
    float value = image.Sample(filter, v.uv).r;
    if(value < 0.0)
        discard;

    return value;
}

float readdepthsamples(Vertex v) : SV_Target {
    float2 size;
    uint count;
    samples.GetDimensions(size.x, size.y, count);
    return samples.Load(v.uv * size, 0);
}

float4 present(Vertex v) : SV_Target {
    float2 size;
    image.GetDimensions(size.x, size.y);

    float2 p = v.uv * size;
    float2 scale = max(1.0 / fwidth(p), 1.0);

    // a scene can end at the centers of the outermost pixels of the game and leave the half behind them empty in a refined image,
    // so all of such a pixel shows its inner edge
    float2 edge = size / quad.resolution - 0.5;
    p = clamp(p, edge, size - edge);

    // an enlarged pixel keeps its sharp edges, only the line between two of them is blended
    float2 offset = frac(p) - 0.5;
    float2 inside = 0.5 - 0.5 / scale;
    p = floor(p) + 0.5 + (offset - clamp(offset, -inside, inside)) * scale;

    uint3 index = round(image.Sample(filter, p / size).rgb * 255.0);
    return float4(gamma.ramp[index.r].r, gamma.ramp[index.g].g, gamma.ramp[index.b].b, 1.0);
}
