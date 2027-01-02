/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "pipelinestate.h"
#include <core/texels.hlsl>

// the parts which the shaders of the fixed pipeline and the translated shaders of the games share

cbuffer VertexConstants : register(b0)
{
    VertexCommon vertexcommon;
};

cbuffer PixelConstants : register(b3)
{
    PixelValues pixelvalues;
};

// a shader which is compiled for a single state has it in its code
#ifdef STATE
static const PixelState pixelstate = {STATE};
#else
cbuffer StateConstants : register(b6)
{
    PixelState pixelstate;
};
#endif

Texture2D<float4> planes[16] : register(t0);
TextureCube<float4> cubes[16] : register(t16);
Texture3D<float4> volumes[16] : register(t32);
SamplerState samplers[16] : register(s0);

// x, y and w of the current pixel
static float3 pixelposition;

struct Interpolants
{
    float4 position : SV_Position;
    float4 varyings[VARYING_COUNT] : VARYING;
    nointerpolation float4 flatcolors[2] : FLATCOLOR;
    float3 depthfog : DEPTHFOG; // z, w and the amount of the image which the fog leaves
    float2 corner : CORNER; // position within the square of a point
    float2 move : MOVE; // how many pixels the place which the game expects is behind
    float4 clip0 : SV_ClipDistance0;
    float4 clip1 : SV_ClipDistance1;
};

float4 scaleinput(float4 value, uint index) {
    float4 scale = vertexcommon.inputScales[index];
    return scale.x > 1.0 ? round(value * scale) : value;
}

// completes a vertex, the clip planes belong to the space of the given position
void finishvertex(inout Interpolants o, float4 clipposition, float pointsize, uint id) {
    [unroll]
    for(uint i = 0; i < 3; i++) {
        o.clip0[i] = dot(clipposition, vertexcommon.clipPlanes[i]);
        o.clip1[i] = dot(clipposition, vertexcommon.clipPlanes[i + 3]);
    }

    // the ends of the depth range, the graphics card itself could only cut there after the bias has moved the vertex
    o.clip0.w = vertexcommon.clipsDepth ? o.position.z : 0.0;
    o.clip1.w = vertexcommon.clipsDepth ? o.position.w - o.position.z : 0.0;

    o.flatcolors[0] = o.varyings[VARYING_COLOR];
    o.flatcolors[1] = o.varyings[VARYING_COLOR + 1];
    o.depthfog.xy = o.position.zw;

    o.corner = float2(id & 1, id >> 1 & 1);
    if(vertexcommon.drawsPoints) {
        float size = clamp(pointsize, vertexcommon.pointSizeMin, vertexcommon.pointSizeMax);
        o.position.xy += (o.corner - 0.5) * size * vertexcommon.pixel * o.position.w;
    }

    // Direct3D 9 has the centers of the pixels at whole numbers, a refined image would show the half pixels around a picture there
    o.move = 0.0;
    if(vertexcommon.keepsCorners) {
        float2 p = (o.position.xy / o.position.w - float2(-1.0, 1.0)) / vertexcommon.pixel;
        o.move = abs(p - round(p)) < 0.001 ? 0.5 : 0.0;
    }

    o.position.xy += vertexcommon.pixel * (0.5 - o.move) * o.position.w;
    o.position.z += vertexcommon.depthBias * o.position.w;
}

// returns how much of the image the fog leaves
float fog(uint mode, float distance, float start, float end, float density) {
    float f = distance * density;
    return saturate(mode == FOG_LINEAR ? (end - distance) / (end - start) : exp(mode == FOG_EXP2 ? -f * f : -f));
}

// returns how much light reaches a place, whose depth is compared with those of a texture
float getlight(uint index, float3 uvw) {
    float2 size;
    planes[index].GetDimensions(size.x, size.y);
    float2 f = frac(uvw.xy * size - 0.5);
    if(pixelstate.textures[index].comparison == COMPARISON_NEAREST)
        f = step(0.5, f);

    float4 weights = float4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y));
    return dot(saturate(uvw.z) <= planes[index].Gather(samplers[index], uvw.xy), weights);
}

// completes what the graphics card has read, every access of a shader has a copy of this function, so it has to stay short
float4 complete(uint index, float4 texel, float3 uvw) {
    texel += pixelvalues.missing[index];
#ifdef COMPARES_DEPTH
    if(pixelstate.textures[index].comparison)
        texel = getlight(index, uvw);
#endif
    return texel;
}

// reads a texture whose kind the shader does not tell, only here a picture keeps its texels,
// keeptexels in every access of the other shaders would double the time to compile them
float4 gettexel(uint index, float3 uvw) {
    float4 texel;
    switch(pixelstate.textures[index].type) {
        case TEXTURE_CUBE:
            texel = cubes[index].Sample(samplers[index], uvw);
            break;
        case TEXTURE_VOLUME:
            texel = volumes[index].Sample(samplers[index], uvw);
            break;
        default:
            if(pixelstate.textures[index].keepsTexels)
                uvw.xy = keeptexels(planes[index], uvw.xy, pixelposition.xy, pixelposition.z, pixelvalues.scale);

            texel = planes[index].Sample(samplers[index], uvw.xy);
            break;
    }

    return complete(index, texel, uvw);
}

// the graphics card draws slower when a shader also reads w from SV_Position
float3 getposition(Interpolants v) {
    return float3(v.position.xy, v.depthfog.y);
}

float4 getcolor(Interpolants v, uint index) {
    return pixelstate.flatShading ? v.flatcolors[index] : v.varyings[VARYING_COLOR + index];
}

// returns the coordinates which the game expects, a corner which was kept is half a pixel of the game ahead
float4 getcoordinates(Interpolants v, uint index) {
    float4 uvw = pixelstate.pointSprites ? float4(v.corner, 0.0, 1.0) : v.varyings[index];
    [branch]
    if(pixelstate.keepsCorners)
        uvw -= (ddx(uvw) * v.move.x + ddy(uvw) * v.move.y) * pixelvalues.scale;

    return uvw;
}

// divides the coordinates of a stage when the game wants it
float4 project(float4 coordinates, uint stage) {
    uint divisor = pixelstate.stages[stage].divisor;
    if(divisor)
        coordinates /= coordinates[divisor - 1];

    return coordinates;
}

float2 bump(uint stage, float2 value) {
    return value.x * pixelvalues.stages[stage].bumpMatrix.xy + value.y * pixelvalues.stages[stage].bumpMatrix.zw;
}

float luminance(uint stage, float value) {
    return saturate(value * pixelvalues.stages[stage].luminanceScale + pixelvalues.stages[stage].luminanceOffset);
}

// instructions of the translated shaders which are more than an expression,
// a zero gives them the largest number, because infinity would not become zero again when it is multiplied with zero

float4 rcp4(float value) {
    return clamp(1.0 / value, -3.4e38, 3.4e38);
}

float4 rsq4(float value) {
    return min(rsqrt(abs(value)), 3.4e38);
}

float4 log4(float value) {
    return max(log2(abs(value)), -3.4e38);
}

// the first version tells the exponent and the mantissa as well
float4 logp4(float value) {
    float4 result = float4(floor(log4(value).x), 1.0, log4(value).x, 1.0);
    if(value)
        result.y = abs(value) * exp2(-result.x);

    return result;
}

float4 lit4(float4 value) {
    float specular = value.x > 0.0 && value.y > 0.0 ? pow(abs(value.y), clamp(value.w, -127.9961, 127.9961)) : 0.0;
    return float4(1.0, max(value.x, 0.0), specular, 1.0);
}

float4 mirror(float3 eye, float3 normal) {
    return float4(2.0 * dot(normal, eye) / dot(normal, normal) * normal - eye, 0.0);
}

// applies the tests and effects which follow every pixel shader, the bits of a compare function tell which results pass
float4 finishpixel(Interpolants v, float4 color) {
    float alpha = round(saturate(color.a) * 255.0);
    uint test = pixelstate.alphaTestFunction;
    float reference = pixelvalues.alphaTestReference;
    if(test != ALPHA_TEST_NONE && !((test & 1 && alpha < reference) || (test & 2 && alpha == reference) || (test & 4 && alpha > reference)))
        discard;

    if(pixelstate.fogMode) {
        float distance = pixelstate.fogUsesW ? v.depthfog.y : v.depthfog.x / v.depthfog.y;
        float f = pixelstate.fogMode == FOG_VERTEX ? saturate(v.depthfog.z) : fog(pixelstate.fogMode, distance, pixelvalues.fogStart, pixelvalues.fogEnd, pixelvalues.fogDensity);
        color.rgb = lerp(pixelvalues.fogColor.rgb, color.rgb, f);
    }

    return color;
}

// the registers of the translated shaders have their names in the assembly language
static float4 r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14, r15, r16, r17, r18, r19, r20, r21, r22, r23, r24, r25, r26, r27, r28, r29, r30, r31;
static float4 v[16];
static int aL;
static bool4 p0;

// those of a vertex shader, version 3.0 gives its outputs their meaning with declarations
static int4 a0;
static float4 oPos;
static float4 oFog;
static float4 oPts;
static float4 outputs[16];
static Interpolants o;

// those of a pixel shader, a texture takes the place of its coordinates in the first versions
static float4 t[8];
static float4 coordinates[8];
static float4 oC[4];
static float4 oDepth;
static float4 vPos;
static float4 vFace;
static float3 rows; // product with a matrix

void startvertex() {
    o.varyings[VARYING_COLOR] = 1.0;
    oPts = vertexcommon.pointSize;
}

// the colors of the versions before 3.0 are limited before the pixels get their share of them
Interpolants endvertex(uint id, bool limited) {
    if(limited) {
        o.varyings[VARYING_COLOR] = saturate(o.varyings[VARYING_COLOR]);
        o.varyings[VARYING_COLOR + 1] = saturate(o.varyings[VARYING_COLOR + 1]);
    }

    o.position = oPos;
    o.varyings[VARYING_FOG] = oFog; // only a pixel shader of version 3.0 reads it, the others get their fog below
    o.depthfog.z = saturate(oFog.x);
    finishvertex(o, oPos, oPts.x, id);
    return o;
}

void startpixel(Interpolants input, bool front) {
    v[0] = getcolor(input, 0);
    v[1] = getcolor(input, 1);
    pixelposition = getposition(input);
    vPos = float4(input.position.xy / pixelvalues.scale - 0.5, 0.0, 0.0);
    vFace = front ? 1.0 : -1.0;
}
