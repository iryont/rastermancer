/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glidestate.h"
#include <core/texels.hlsl>

// a shader which is compiled for a single state has it in its code
#ifdef STATE
static const PixelState state = {STATE};
#else
cbuffer StateConstants : register(b0)
{
    PixelState state;
};
#endif

cbuffer ValueConstants : register(b1)
{
    PixelValues values;
};

cbuffer FrameConstants : register(b2)
{
    Frame frame;
};

Texture2D<float4> images[2] : register(t0);
SamplerState samplers[2] : register(s0);

// the card interpolates all values linearly on the screen, so the position has no perspective of its own
struct Vertex
{
    float4 position : SV_Position;
    float2 depth : DEPTH; // z and 1 / w
    float4 color : COLOR;
    float3 st0 : TEXCOORD0; // s / w, t / w and 1 / w
    float3 st1 : TEXCOORD1;
    float fog : FOG;
};

Vertex glidevertex(float2 position : POSITION, float2 depth : DEPTH, float4 color : COLOR, float3 st0 : TEXCOORD0, float3 st1 : TEXCOORD1, float fog : FOG) {
    float2 p = float2(position.x, frame.origin.x + position.y * frame.origin.y) / frame.resolution;

    // z is linear between the vertices, w gets its depth from the pixel shader and the other modes only compare the bias,
    // some games leave the depth of a flat picture undefined, so it stays within the 20 bits of the card and no triangle gets lost
    float z = state.depthMode == GR_DEPTHBUFFER_ZBUFFER ? clamp(depth.x, -524288.0, 524288.0) + values.depthBias : (values.depthBias & 0xffff);

    Vertex v;
    v.position = float4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, z / 65535.0, 1.0);
    v.depth = depth;
    v.color = color / 255.0;
    v.st0 = st0;
    v.st1 = st1;
    v.fog = fog;
    return v;
}

float4 unpack(uint color) {
    return float4(color >> 16 & 0xff, color >> 8 & 0xff, color & 0xff, color >> 24) / 255.0;
}

// the bits of a compare function tell which results pass
bool compare(uint function, float value, float reference) {
    return (function & GR_CMP_LESS && value < reference) || (function & GR_CMP_EQUAL && value == reference) || (function & GR_CMP_GREATER && value > reference);
}

// the factors from GR_COMBINE_FACTOR_ONE on are one minus the lower ones,
// a texture unit passes its detail factor and its level fraction instead of the color of the texture
float3 factor(uint mode, float3 local, float localalpha, float otheralpha, float3 texalpha, float3 texrgb) {
    float3 value = 0.0;
    switch(mode & 0x7) {
        case GR_COMBINE_FACTOR_LOCAL:
            value = local;
            break;
        case GR_COMBINE_FACTOR_OTHER_ALPHA:
            value = otheralpha;
            break;
        case GR_COMBINE_FACTOR_LOCAL_ALPHA:
            value = localalpha;
            break;
        case GR_COMBINE_FACTOR_TEXTURE_ALPHA:
            value = texalpha;
            break;
        case GR_COMBINE_FACTOR_TEXTURE_RGB:
            value = texrgb;
            break;
    }

    return mode & GR_COMBINE_FACTOR_ONE ? 1.0 - value : value;
}

float3 combine(uint function, float3 factor, float3 local, float localalpha, float3 other, bool invert) {
    float3 value = 0.0;
    switch(function) {
        case GR_COMBINE_FUNCTION_LOCAL:
            value = local;
            break;
        case GR_COMBINE_FUNCTION_LOCAL_ALPHA:
            value = localalpha;
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER:
            value = factor * other;
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL:
            value = factor * other + local;
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA:
            value = factor * other + localalpha;
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL:
            value = factor * (other - local);
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL:
            value = factor * (other - local) + local;
            break;
        case GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA:
            value = factor * (other - local) + localalpha;
            break;
        case GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL:
            value = local - factor * local;
            break;
        case GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA:
            value = localalpha - factor * local;
            break;
    }

    value = saturate(value);
    return invert ? 1.0 - value : value;
}

// reads the texture of a unit and combines it with the output of the unit before
float4 texel(uint index, float3 st, float2 position, float4 other) {
    TextureUnit unit = state.units[index];
    TextureValues numbers = values.units[index];
    float4 local = 0.0;
    float detail = 0.0;
    float fraction = 0.0;

    [branch]
    if(unit.readsTexture) {
        // projected textures use their corner behind the projector
        float2 uv = st.z < 0.0 ? 0.0 : st.xy / st.z * float2(numbers.scaleS, numbers.scaleT);
        float lod = images[index].CalculateLevelOfDetailUnclamped(samplers[index], uv);
        float level = clamp(lod + numbers.lodBias, 0.0, numbers.maxLod);
        fraction = frac(level);

        // counts the levels of the card from the one with 256 texels, the bias of the mipmaps does not matter for it
        detail = clamp((numbers.detailBias - (lod + frame.scaleLod + 8.0 - numbers.largeLod)) * numbers.detailScale, 0.0, numbers.detailMax);
        if(state.keepsTexels)
            uv = keeptexels(images[index], uv, position, st.z, frame.scale);

        // a game which splits the levels between both units blends them itself,
        // a missing level is replaced by the next smaller one
        if(unit.evenOdd == GR_MIPMAPLEVELMASK_BOTH)
            local = images[index].SampleBias(samplers[index], uv, numbers.lodBias);
        else {
            uint odd = (numbers.largeLod - (uint)level) & 1;
            local = images[index].SampleLevel(samplers[index], uv, floor(level) + (unit.evenOdd == GR_MIPMAPLEVELMASK_EVEN ? odd : 1 - odd));
            fraction = odd ? 1.0 - fraction : fraction;
        }
    }

    float3 rgbfactor = factor(unit.rgbFactor, local.rgb, local.a, other.a, detail, fraction);
    float3 alphafactor = factor(unit.alphaFactor, local.a, local.a, other.a, detail, fraction);

    float4 result;
    result.rgb = combine(unit.rgbFunction, rgbfactor, local.rgb, local.a, other.rgb, unit.rgbInvert);
    result.a = combine(unit.alphaFunction, alphafactor, local.a, local.a, other.a, unit.alphaInvert).r;
    return result;
}

// the card keeps w as a floating point number of 16 bits, 4 of them are the exponent
float encodew(float oow) {
    oow = clamp(oow, 1.0 / 65536.0, 1.0);
    float exponent = floor(-log2(oow));
    return (exponent + 2.0 - oow * exp2(exponent + 1.0)) * 4096.0;
}

float fog(Vertex v) {
    uint source = state.fogMode & 0xff;
    if(source == GR_FOG_WITH_ITERATED_ALPHA_EXT)
        return saturate(v.color.a);
    if(source == GR_FOG_WITH_ITERATED_Z)
        return saturate(v.depth.x / 65535.0);

    float position = min(encodew(source == GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT ? v.fog : v.depth.y) / 1024.0, 63.0);
    uint index = (uint)position;
    float4 entries = frame.fogTable[index >> 1];
    float2 entry = index & 1 ? entries.zw : entries.xy;
    return entry.x + entry.y * frac(position);
}

// tells whether the color key of the game leaves a pixel out
bool iskey(float3 color) {
    float3 first = unpack(values.chromakeyValue).rgb;
    float3 last = unpack(values.chromakeyRange).rgb;
    if(state.chromakeyMode & CHROMAKEY_RANGE)
        return all(color > min(first, last) - 0.5 / 255.0 && color < max(first, last) + 0.5 / 255.0);

    return state.chromakeyMode && all(abs(color - first) < 0.5 / 255.0);
}

// tells whether the pattern of the game leaves a pixel out
bool isstippled(float2 position) {
    uint2 p = position / frame.scale;
    return !(values.stipplePattern >> ((p.y & 3) * 8 + 7 - (p.x & 7)) & 1);
}

// a game can blend with the second color, which is the one before the fog
struct Pixel
{
    float4 color : SV_Target0;
    float4 unfogged : SV_Target1;
};

// what follows the combine units: the alpha test and the fog
Pixel finish(float4 color, Vertex v) {
    if(state.alphaTestFunction != GR_CMP_ALWAYS && !compare(state.alphaTestFunction, round(color.a * 255.0), values.alphaTestReference))
        discard;

    // games which need several passes for a surface leave one part of the equation out in each of them
    Pixel pixel = {color, color};
    if(state.fogMode & 0xff) {
        float f = fog(v);
        float3 fogged = state.fogMode & GR_FOG_MULT2 ? 0.0 : color.rgb * (1.0 - f);
        pixel.color.rgb = fogged + (state.fogMode & GR_FOG_ADD2 ? 0.0 : unpack(values.fogColor).rgb * f);
    }

    return pixel;
}

Pixel glidepixel(Vertex v) {
    float4 texture1 = texel(1, v.st1, v.position.xy, 0.0);
    float4 texture0 = texel(0, v.st0, v.position.xy, texture1);
    float4 iterated = saturate(v.color);
    float4 constant = unpack(values.constantColor);

    float4 local = state.colorLocal == GR_COMBINE_LOCAL_CONSTANT ? constant : iterated;
    if(state.alphaControlsLighting)
        local = texture0.a >= 0.5 ? constant : iterated;

    local.a = state.alphaLocal == GR_COMBINE_LOCAL_CONSTANT ? constant.a : state.alphaLocal == GR_COMBINE_LOCAL_DEPTH ? saturate(v.depth.x / 65535.0) : iterated.a;

    float4 other = state.colorOther == GR_COMBINE_OTHER_TEXTURE ? texture0 : state.colorOther == GR_COMBINE_OTHER_CONSTANT ? constant : iterated;
    other.a = state.alphaOther == GR_COMBINE_OTHER_TEXTURE ? texture0.a : state.alphaOther == GR_COMBINE_OTHER_CONSTANT ? constant.a : iterated.a;
    if(iskey(other.rgb))
        discard;

    float3 colorfactor = factor(state.colorFactor, local.rgb, local.a, other.a, texture0.a, texture0.rgb);
    float3 alphafactor = factor(state.alphaFactor, local.a, local.a, other.a, texture0.a, texture0.a);

    float4 color;
    color.rgb = combine(state.colorFunction, colorfactor, local.rgb, local.a, other.rgb, state.colorInvert);
    color.a = combine(state.alphaFunction, alphafactor, local.a, local.a, other.a, state.alphaInvert).r;
    return finish(color, v);
}

// the same for a depth buffer with w, which is not linear between the vertices
Pixel glidedepthpixel(Vertex v, out float depth : SV_Depth) {
    depth = saturate((encodew(v.depth.y) + values.depthBias) / 65535.0);
    return glidepixel(v);
}

// the same for a game which leaves some of the pixels out in a pattern
Pixel glidestipplepixel(Vertex v, out float depth : SV_Depth) {
    if(isstippled(v.position.xy))
        discard;
    if(state.depthMode == GR_DEPTHBUFFER_WBUFFER)
        return glidedepthpixel(v, depth);

    depth = v.position.z;
    return glidepixel(v);
}

// the same for a pixel which the game has written itself, only the combine units do not take part in it:
// the first image has the colors and the second one the depths, without it all pixels have the depth of the corners
Pixel glidewrittenpixel(Vertex v, out float depth : SV_Depth) {
    int3 p = int3(v.st0.xy, 0);
    float4 color = images[0].Load(p);

    // the constant color marks the pixels which have not changed
    if(all(abs(color - unpack(values.constantColor)) < 0.5 / 255.0) || isstippled(v.position.xy) || iskey(color.rgb))
        discard;

    // the card also takes the 16 bits of the depth for the fraction of 1 / w, which the fog and a depth buffer with w need
    v.color = color;
    v.depth.x += images[1].Load(p).r;
    v.depth.y = v.fog = v.depth.x / 65536.0;

    depth = v.position.z;
    if(state.depthMode == GR_DEPTHBUFFER_ZBUFFER)
        depth = v.depth.x / 65535.0;
    else if(state.depthMode == GR_DEPTHBUFFER_WBUFFER)
        depth = saturate(encodew(v.depth.y) / 65535.0);

    return finish(color, v);
}
