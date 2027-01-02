/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef PIPELINESTATE_H
#define PIPELINESTATE_H

#ifdef __cplusplus
#include <core/shadertypes.h>
#endif

// constants of the shaders, included by the C++ code and by the shaders,
// numbers which are not explained here are those of Direct3D 9

// values which go from the vertex shader to the pixel shader, the first ones are texture coordinates and two are colors
#define VARYING_COUNT 24
#define VARYING_COLOR 16
#define VARYING_FOG 22

#define FOG_EXP 1
#define FOG_EXP2 2
#define FOG_LINEAR 3
#define FOG_VERTEX 4 // the vertices bring the amount of fog

#define TEXTURE_PLANE 1
#define TEXTURE_CUBE 2
#define TEXTURE_VOLUME 3

// every pixel passes, without this special case each shader for a single state would still have a test
#define ALPHA_TEST_NONE 7

// how a texture compares a place with its depth, which games use for shadows
#define COMPARISON_NONE 0
#define COMPARISON_NEAREST 1
#define COMPARISON_SMOOTH 2 // mixes the results of the four closest depths

// how a texture treats the pixels with its color key, which are transparent black
#define KEY_NONE 0
#define KEY_ALONE 1 // the format has no alpha of its own
#define KEY_WITH_ALPHA 2

// added to the type of a light whose strength decreases like in the versions before 7
#define LIGHT_FADING 4

// integers and booleans of a shader, a boolean only uses the first component
struct ShaderNumbers
{
    int4 integers[16];
    int4 booleans[16];
};

// what every vertex shader needs
struct VertexCommon
{
    float4 inputScales[16]; // turn values between 0 and 1 back into the integers of the vertex
    float4 clipPlanes[6];
    float2 pixel; // size of a pixel in the space between -1 and 1
    float depthBias;
    uint drawsPoints; // four vertices make a square around a point
    float pointSize;
    float pointSizeMin;
    float pointSizeMax;
    uint keepsCorners; // corners at whole numbers of pixels stay at the edges of the pixels
    uint clipsDepth; // cuts off what lies outside of the depth range
    float3 reserved;
};

// how a shader reads a texture, the numbers are defined above
struct TextureState
{
    uint type; // 0 for a missing texture
    uint comparison;
    uint key;
    uint keepsTexels; // a picture stays as it is in a refined image
};

// what a stage of the pipeline without a shader does
struct StageState
{
    uint colorOperation;
    uint colorArgument0;
    uint colorArgument1;
    uint colorArgument2;
    uint alphaOperation;
    uint alphaArgument0;
    uint alphaArgument1;
    uint alphaArgument2;
    uint resultArgument;
    uint divisor; // number of the component which the coordinates are divided by, 0 for none
    uint2 reserved;
};

// everything that decides about the way of a pixel through the shaders,
// one which is compiled for a single state has these numbers in its code and does not have to decide any more
struct PixelState
{
    TextureState textures[16];
    StageState stages[8];
    uint stageCount; // those which are on
    uint specularEnabled; // only without a shader
    uint flatShading;
    uint pointSprites; // the coordinates of all textures span the square of a point
    uint keepsCorners; // the vertices have kept corners at whole numbers of pixels
    uint alphaTestFunction;
    uint fogMode; // 0 for none
    uint fogUsesW;
};

// what a stage calculates with
struct StageValues
{
    float4 constantColor;
    float4 bumpMatrix;
    float luminanceScale;
    float luminanceOffset;
    float2 reserved;
};

// what the pixels are calculated with
struct PixelValues
{
    StageValues stages[8];
    float4 missing[20]; // one for the channels which the format of a texture does not have, they are 0 on the graphics card, the last four belong to the vertex shader
    float4 textureFactor;
    float4 fogColor;
    float fogStart;
    float fogEnd;
    float fogDensity;
    float alphaTestReference;
    float scale; // size of the target as a multiple of the one which the game knows
    float3 reserved;
};

struct LightState
{
    float4 diffuse;
    float4 specular;
    float4 ambient;
    float3 position; // in the space of the camera
    float range;
    float3 direction;
    float falloff;
    float3 attenuation;
    uint type;
    float cosTheta; // of the halves of both angles of a spot light
    float cosPhi;
    float2 reserved;
};

// state of the vertex pipeline without a shader
struct VertexState
{
    row_major float4x4 worldViews[4];
    row_major float4x4 normals[4]; // inverse and transposed
    row_major float4x4 projection;
    row_major float4x4 textures[8];
    uint4 coordinates[8]; // set of the vertex, its origin, its count and the count after the transformation
    LightState lights[8];
    float4 materialDiffuse;
    float4 materialAmbient;
    float4 materialSpecular;
    float4 materialEmissive;
    float4 ambient;
    float materialPower;
    uint diffuseSource;
    uint ambientSource;
    uint specularSource;
    uint emissiveSource;
    uint lighting;
    uint lightCount;
    uint specularEnabled;
    uint localViewer;
    uint normalize;
    uint transformed; // the game has done the work of the vertex pipeline
    uint blendCount; // number of the weights of a vertex
    uint fogMode;
    uint rangeFog;
    float fogStart;
    float fogEnd;
    float fogDensity;
    float3 pointScale; // zero for sizes in pixels
};

#endif
