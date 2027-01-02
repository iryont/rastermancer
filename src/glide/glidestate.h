/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef GLIDESTATE_H
#define GLIDESTATE_H

#ifdef __cplusplus
#include <core/shadertypes.h>
#endif

// included by the C++ code and by the shader, the names and values starting with GR_ are those of Glide

#define GR_COMBINE_FUNCTION_LOCAL 0x1
#define GR_COMBINE_FUNCTION_LOCAL_ALPHA 0x2
#define GR_COMBINE_FUNCTION_SCALE_OTHER 0x3
#define GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL 0x4
#define GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA 0x5
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL 0x6
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL 0x7
#define GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA 0x8
#define GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL 0x9
#define GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA 0x10

#define GR_COMBINE_FACTOR_LOCAL 0x1
#define GR_COMBINE_FACTOR_OTHER_ALPHA 0x2
#define GR_COMBINE_FACTOR_LOCAL_ALPHA 0x3
#define GR_COMBINE_FACTOR_TEXTURE_ALPHA 0x4
#define GR_COMBINE_FACTOR_DETAIL_FACTOR 0x4
#define GR_COMBINE_FACTOR_TEXTURE_RGB 0x5
#define GR_COMBINE_FACTOR_LOD_FRACTION 0x5
#define GR_COMBINE_FACTOR_ONE 0x8

#define GR_COMBINE_LOCAL_ITERATED 0x0
#define GR_COMBINE_LOCAL_CONSTANT 0x1
#define GR_COMBINE_LOCAL_DEPTH 0x2
#define GR_COMBINE_OTHER_ITERATED 0x0
#define GR_COMBINE_OTHER_TEXTURE 0x1
#define GR_COMBINE_OTHER_CONSTANT 0x2

#define GR_CMP_LESS 0x1
#define GR_CMP_EQUAL 0x2
#define GR_CMP_GREATER 0x4
#define GR_CMP_ALWAYS 0x7

// bits of the mode, a pixel is left out when it has the color of the key or one between two of them
#define CHROMAKEY_COLOR 0x1
#define CHROMAKEY_RANGE 0x2

#define GR_DEPTHBUFFER_DISABLE 0x0
#define GR_DEPTHBUFFER_ZBUFFER 0x1
#define GR_DEPTHBUFFER_WBUFFER 0x2
#define GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS 0x3
#define GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS 0x4

#define GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT 0x1
#define GR_FOG_WITH_TABLE_ON_W 0x2
#define GR_FOG_WITH_ITERATED_Z 0x3
#define GR_FOG_WITH_ITERATED_ALPHA_EXT 0x4
#define GR_FOG_MULT2 0x100
#define GR_FOG_ADD2 0x200

#define GR_MIPMAPLEVELMASK_EVEN 0x1
#define GR_MIPMAPLEVELMASK_ODD 0x2
#define GR_MIPMAPLEVELMASK_BOTH 0x3

// what a texture unit does
struct TextureUnit
{
    uint rgbFunction;
    uint rgbFactor;
    uint alphaFunction;
    uint alphaFactor;
    uint rgbInvert;
    uint alphaInvert;
    uint evenOdd; // the levels of the texture which this unit has
    uint readsTexture; // 0 when the unit only passes on what the other one has read
};

// everything that decides about the way of a pixel through the card,
// a shader which is compiled for a single state has these numbers in its code and does not have to decide any more
struct PixelState
{
    TextureUnit units[2];
    uint colorFunction;
    uint colorFactor;
    uint colorLocal;
    uint colorOther;
    uint colorInvert;
    uint alphaFunction;
    uint alphaFactor;
    uint alphaLocal;
    uint alphaOther;
    uint alphaInvert;
    uint alphaControlsLighting;
    uint alphaTestFunction;
    uint chromakeyMode;
    uint fogMode;
    uint depthMode;
    uint keepsTexels; // a flat picture stays as it is in an enlarged image
};

// what a texture unit calculates with
struct TextureValues
{
    uint largeLod; // logarithm of the size of the largest level
    float scaleS; // turns the coordinates of the game into those from 0 to 1
    float scaleT;
    float lodBias;
    float detailBias;
    float detailScale;
    float detailMax;
    float maxLod;
};

// what the pixels are calculated with, colors are ARGB with 8 bits per channel
struct PixelValues
{
    TextureValues units[2];
    uint constantColor;
    uint chromakeyValue;
    uint fogColor;
    uint alphaTestReference;
    int depthBias;
    uint stipplePattern; // 4 rows of 8 pixels, the lowest byte is the first row and its highest bit the first pixel
    uint chromakeyRange; // the other end when the key is a range of colors
    float reserved;
};

// values which the game does not save with the state
struct Frame
{
    float4 fogTable[32]; // the density of each of the 64 entries and its increase to the next one
    float2 resolution;
    float2 origin; // height of the first line and the direction of the next ones
    float scale; // size of the image as a multiple of the resolution
    float scaleLod; // levels which the textures of a larger image are finer for that reason
    float2 reserved;
};

#endif
